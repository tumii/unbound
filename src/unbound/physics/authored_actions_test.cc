/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <limits>
#include <numbers>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include "src/unbound/physics/action_gate.hpp"
#include "src/unbound/physics/deployable_step.hpp"
#include "src/unbound/physics/flag.hpp"
#include "src/unbound/physics/physics_world.hpp"
#include "src/unbound/physics/solid_set.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/sync/serialization.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/angle.hpp"
#include "unbound/common/extension.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/shockwave.hpp"
#include "unbound/common/weapon/weapon_table.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/arm.hpp"
#include "unbound/game/flag.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/kinematics/suit.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/kinematics/wrist_laser.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/events.hpp"
#include "unbound/state/rubber_patch.hpp"
#include "unbound/state/rules.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

// The decide path and the apply path of stepWorld agree (the
// equivalence property world_state.hpp's stepWorld promises), the apply path gates in-time
// actions and back-dates late ones, and checkAuthoredActions/spawnFromBasis judge and spawn
// the way the headers document.
namespace unbound {
namespace {

using weapon::WeaponType;

constexpr std::uint64_t k_author = 7;
constexpr std::uint64_t k_bystander = 8;
constexpr SnapshotSections k_everything = SnapshotSections::k_full | SnapshotSections::k_loadouts;

TickPoint nextTick(TickPoint t) { return t + k_physics_tick_ns * ns; }

Vec3Point<ExactLength> pointAt(std::int64_t x_mm, std::int64_t y_mm, std::int64_t z_mm) {
    return Vec3Point<ExactLength>{x_mm * mm, y_mm * mm, z_mm * mm};
}

PlayerState agentAt(std::uint64_t id, suit::SuitType suit, std::int64_t x_mm) {
    PlayerState p;
    p.spawn.agent_id = id;
    p.spawn.suit_type = suit;
    p.live.vitals.energy = suit::describe(suit).energy;
    p.live.vitals.armor = suit::describe(suit).armor;
    p.live.body.position = pointAt(x_mm, 0, 0);
    p.live.body.prev_position = p.live.body.position;
    p.live.body.grounded = true;
    p.live.arm.items_ready = armCapacity(suit, p.live.arm.item);
    return p;
}

void putInSlot(PlayerState& p, InventorySlot slot, WeaponType w) {
    auto const i = static_cast<std::size_t>(slot);
    p.spawn.loadout.weapons[i] = w;
    p.live.slots.magazine_rounds[i] = magazineRounds(w);
}

// A body that has held fire on its current slot for that weapon's whole spin-up (none for a weapon
// without one).
void spunUp(PlayerState& p) {
    p.live.slots.spin_ns = weaponSpinup(p.spawn.loadout.weapons[p.live.slots.current]);
}

void giveArm(PlayerState& p, WeaponType w) {
    p.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_arm)] = w;
    p.spawn.arm_weapon = w;
    p.live.arm.item = armItemForWeapon(w);
    p.live.arm.items_ready = armCapacity(p.spawn.suit_type, p.live.arm.item);
}

bool isFireable(WeaponType w) {
    return weapon::describe(w).firing.pellets > 0 &&
           weapon::projectile(w) != weapon::ProjectileType::k_none;
}

std::vector<WeaponType> handWeapons() {
    std::vector<WeaponType> out;
    for (auto i = 1U; i < toUnderlying(WeaponType::k_count); ++i) {
        auto const w = static_cast<WeaponType>(i);
        if (isFireable(w) && !weapon::isArmItemWeapon(w)) out.push_back(w);
    }
    return out;
}

std::vector<WeaponType> armWeapons() {
    std::vector<WeaponType> out;
    for (auto i = 1U; i < toUnderlying(WeaponType::k_count); ++i) {
        auto const w = static_cast<WeaponType>(i);
        if (fitsArmSlot(w)) out.push_back(w);
    }
    return out;
}

std::vector<suit::SuitType> allSuits() {
    std::vector<suit::SuitType> out;
    for (auto i = 0U; i < toUnderlying(suit::SuitType::k_count); ++i) {
        out.push_back(static_cast<suit::SuitType>(i));
    }
    return out;
}

PlayerState const* findAgent(WorldState const& w, std::uint64_t id) {
    for (PlayerState const& a : w.agents) {
        if (a.spawn.agent_id == id) return &a;
    }
    return nullptr;
}

// A busy deterministic script: it switches slots, fires (pressed and held), reloads, swings,
// charges and releases the arm, dashes and jumps on staggered cycles, aiming ahead of the author.
PlayerInputState busyInput(int t, PlayerState const& author, std::vector<std::uint8_t> const& slots,
                           std::optional<Vec3Point<ExactLength>> aim_override, bool arm_only) {
    PlayerInputState in;
    bool const right = (t / 60) % 2 == 0;
    in.controls.move_right = right;
    in.controls.move_left = !right;
    bool const dash_tick = t % 90 == 45;
    bool const jump_tick = t % 70 == 10;
    in.controls.jet_held = dash_tick || (t % 90 > 46 && t % 90 < 52);
    in.intents.dash_pressed = dash_tick;
    in.intents.jump_pressed = jump_tick;
    if (jump_tick) in.controls.jet_held = false;
    in.intents.fire_pressed = t % 9 == 0;
    in.controls.fire_held = t % 100 < 85;
    in.intents.melee_pressed = t % 77 == 30;
    in.intents.reload_pressed = t % 33 == 20;
    in.intents.throw_held = t % 120 < 70 || (t % 120 >= 90 && t % 120 < 95);
    if (t % 50 == 25 && !slots.empty()) {
        in.intents.select_slot = slots[static_cast<std::size_t>(t / 50) % slots.size()];
    }
    in.controls.view_pitch = static_cast<std::int16_t>((t % 13) * 100);
    in.controls.aim_target =
        aim_override.value_or(pointAt(toMillimeters(author.live.body.position.x) + 8000, 0, 1500));
    if (arm_only) {
        PlayerInputState quiet;
        quiet.controls = in.controls;
        quiet.controls.jet_held = false;
        quiet.intents.throw_held = in.intents.throw_held;
        quiet.controls.aim_target = *in.controls.aim_target;
        return quiet;
    }
    return in;
}

struct Scenario {
    std::string name;
    WorldState world;
    std::vector<std::uint8_t> slots;
    std::optional<Vec3Point<ExactLength>> aim;
    int ticks = 400;
    bool arm_only = false;
};

struct Observed {
    std::set<ActionKind> kinds;
    bool attached = false;
    bool mine_body = false;
    bool placed = false;
    bool grapple_on_flag = false;
    bool flag_flew = false;
};

bool samePoint(Vec3Point<ExactLength> const& a, Vec3Point<ExactLength> const& b) {
    return a.x == b.x && a.y == b.y && a.z == b.z;
}
bool sameVelocity(Vec3<ExactSpeed> const& a, Vec3<ExactSpeed> const& b) {
    return a.x == b.x && a.y == b.y && a.z == b.z;
}

bool sameFire(FireEvent const& a, FireEvent const& b) {
    return a.tick == b.tick && a.owner == b.owner && a.projectile_id == b.projectile_id &&
           a.weapon == b.weapon && samePoint(a.position, b.position) &&
           sameVelocity(a.velocity, b.velocity);
}

// Steps `sc` with the decide path; at every tick also runs the apply path from the same prev
// with the decided actions (seqs set) and the same controls, and compares the results.
void expectDecideEqualsApply(Scenario const& sc, GameMap const& map, Observed* seen) {
    WorldState world = sc.world;
    std::uint64_t next_seq = 1;
    for (int t = 0; t < sc.ticks; ++t) {
        PlayerState const* author = findAgent(world, k_author);
        if (author == nullptr) {
            return;
        }
        PlayerInputState in = busyInput(t, *author, sc.slots, sc.aim, sc.arm_only);
        in.controls.tick = nextTick(world.tick);

        WorldInput decide_in;
        decide_in.agent_inputs.resize(world.agents.size());
        std::size_t author_index = 0;
        for (std::size_t i = 0; i < world.agents.size(); ++i) {
            if (world.agents[i].spawn.agent_id == k_author) {
                decide_in.agent_inputs[i] = AgentInput(in);
                author_index = i;
            }
        }
        WorldStepEvents decided_events;
        WorldState const decided = stepWorld(world, decide_in, map, nullptr, &decided_events);

        std::vector<AgentAction> actions;
        for (AgentActionRecord const& r : decided_events.actions) {
            if (r.agent_id != k_author) continue;
            AgentAction a = r.action;
            a.seq = next_seq++;
            actions.push_back(a);
            seen->kinds.insert(a.kind);
        }
        WorldInput apply_in = decide_in;
        apply_in.agent_inputs[author_index] = AgentInput(in.controls, actions);
        WorldStepEvents applied_events;
        WorldState const applied = stepWorld(world, apply_in, map, nullptr, &applied_events);

        ASSERT_EQ(serializeWorldState(decided, k_everything),
                  serializeWorldState(applied, k_everything))
            << sc.name << ": decide and apply diverge at script tick " << t;
        ASSERT_EQ(decided_events.fires.size(), applied_events.fires.size()) << sc.name << " t" << t;
        for (std::size_t i = 0; i < decided_events.fires.size(); ++i) {
            EXPECT_TRUE(sameFire(decided_events.fires[i], applied_events.fires[i]))
                << sc.name << " fire " << i << " at script tick " << t;
        }
        EXPECT_TRUE(applied_events.rejected_actions.empty()) << sc.name << " t" << t;

        seen->attached = seen->attached || !decided_events.attaches.empty();
        for (ProjectileState const& p : decided.projectiles) {
            if (weapon::projectile(p.spawn.weapon) == weapon::ProjectileType::k_mine)
                seen->mine_body = true;
        }
        seen->placed = seen->placed || decided.deployables.size() > world.deployables.size();
        if (PlayerState const* a = findAgent(decided, k_author)) {
            if (a->live.grapple.target == GrappleTargetKind::k_flag) seen->grapple_on_flag = true;
        }
        for (FlagState const& f : decided.flags) {
            if (f.live.phase == FlagPhase::k_flying) seen->flag_flew = true;
        }
        world = decided;
    }
}

WorldState duelWorld(PlayerState const& author) {
    WorldState w;
    w.agents.push_back(author);
    w.agents.push_back(agentAt(k_bystander, suit::SuitType::k_heavy, 3000));
    return w;
}

constexpr auto k_melee_slot = static_cast<std::uint8_t>(InventorySlot::k_melee);
constexpr auto k_w1 = static_cast<std::uint8_t>(InventorySlot::k_weapon_1);
constexpr auto k_w2 = static_cast<std::uint8_t>(InventorySlot::k_weapon_2);
constexpr auto k_arm_slot = static_cast<std::uint8_t>(InventorySlot::k_arm);

TEST(ActionEquivalenceTest, EveryHandWeaponOfEverySuitAppliesExactlyAsDecided) {
    GameMap const map = flatFloor();
    Observed seen;
    for (suit::SuitType const suit : allSuits()) {
        for (WeaponType const w : handWeapons()) {
            PlayerState author = agentAt(k_author, suit, -3000);
            putInSlot(author, InventorySlot::k_weapon_1, w);
            author.live.slots.current = k_w1;
            Scenario sc{std::string(suit::describe(suit).name) + "/" + std::string(weapon::name(w)),
                        duelWorld(author),
                        {k_melee_slot, k_w1},
                        std::nullopt};
            expectDecideEqualsApply(sc, map, &seen);
            if (HasFatalFailure()) return;
        }
    }
    for (ActionKind const k :
         {ActionKind::k_slot_switch, ActionKind::k_reload, ActionKind::k_fire,
          ActionKind::k_melee_swing, ActionKind::k_dash, ActionKind::k_jump,
          ActionKind::k_arm_commit, ActionKind::k_arm_release, ActionKind::k_arm_throw}) {
        EXPECT_TRUE(seen.kinds.contains(k))
            << "the script never performed kind " << static_cast<int>(k);
    }
}

TEST(ActionEquivalenceTest, EveryArmWeaponOfEverySuitAppliesExactlyAsDecided) {
    GameMap const map = flatFloor();
    Observed seen;
    bool any_ground_mine = false;
    for (suit::SuitType const suit : allSuits()) {
        for (WeaponType const w : armWeapons()) {
            PlayerState author = agentAt(k_author, suit, -3000);
            putInSlot(author, InventorySlot::k_weapon_2, WeaponType::k_chaingun_s);
            giveArm(author, w);
            author.live.slots.current = k_w2;
            std::vector<std::uint8_t> slots{k_w2, k_melee_slot};
            if (author.live.arm.item == ArmItem::k_weapon) {
                putInSlot(author, InventorySlot::k_arm, w);
                slots.push_back(k_arm_slot);
            }
            if (weapon::projectile(w) == weapon::ProjectileType::k_none &&
                weapon::isArmThrowable(w)) {
                any_ground_mine = true;
            }
            Scenario sc{
                std::string(suit::describe(suit).name) + "/arm " + std::string(weapon::name(w)),
                duelWorld(author), slots, std::nullopt};
            expectDecideEqualsApply(sc, map, &seen);
            if (HasFatalFailure()) return;
            // The arm alone, aimed at the bystander: a cast hooks it, a sticky round sticks.
            Scenario aimed = sc;
            aimed.name += " at the bystander";
            aimed.aim = pointAt(3000, 0, 900);
            aimed.arm_only = true;
            aimed.ticks = 200;
            expectDecideEqualsApply(aimed, map, &seen);
            if (HasFatalFailure()) return;
        }
    }
    EXPECT_TRUE(seen.kinds.contains(ActionKind::k_grapple_cast));
    EXPECT_TRUE(seen.kinds.contains(ActionKind::k_grapple_cut));
    EXPECT_TRUE(seen.kinds.contains(ActionKind::k_arm_throw));
    EXPECT_TRUE(seen.attached) << "no sticky round attached through stepWorld";
    EXPECT_TRUE(seen.mine_body) << "no hover mine flew as a k_mine body";
    EXPECT_TRUE(seen.placed) << "no placement (protector or ground mine) happened";
    EXPECT_TRUE(any_ground_mine || seen.placed);
}

TEST(ActionEquivalenceTest, AFlagThrowAppliesExactlyAsDecided) {
    GameMap const map = flatFloor();
    Observed seen;
    for (suit::SuitType const suit : allSuits()) {
        PlayerState author = agentAt(k_author, suit, -3000);
        author.spawn.team_id = 1;
        author.live.arm.item = ArmItem::k_flag;
        author.live.arm.items_ready = 1;
        WorldState w = duelWorld(author);
        FlagState carried;
        carried.spawn.team_id = 2;
        carried.spawn.stand = pointAt(6000, 0, 0);
        carried.live.position = author.live.body.position;
        carried.live.phase = FlagPhase::k_carried;
        carried.live.holder = k_author;
        w.flags = {carried};
        Scenario sc{
            std::string(suit::describe(suit).name) + "/flag throw", w, {}, std::nullopt, 200};
        expectDecideEqualsApply(sc, map, &seen);
        if (HasFatalFailure()) return;
    }
    EXPECT_TRUE(seen.flag_flew) << "the carried flag was never thrown";
}

TEST(ActionEquivalenceTest, AGrappleCastOnAFlagAppliesExactlyAsDecided) {
    GameMap const map = flatFloor();
    Observed seen;
    for (suit::SuitType const suit : allSuits()) {
        PlayerState author = agentAt(k_author, suit, -3000);
        author.spawn.team_id = 1;
        giveArm(author, WeaponType::k_grapple);
        WorldState w;
        w.agents.push_back(author);
        FlagState dropped;
        dropped.spawn.team_id = 2;
        dropped.spawn.stand = pointAt(6000, 0, 0);
        dropped.live.position = pointAt(1000, 0, 0);
        dropped.live.phase = FlagPhase::k_dropped;
        dropped.live.return_remaining_ns = w.rules.flag_return_ns;
        w.flags = {dropped};
        Scenario sc{std::string(suit::describe(suit).name) + "/grapple on flag",
                    w,
                    {},
                    pointAt(1000, 0, 700),
                    150,
                    true};
        expectDecideEqualsApply(sc, map, &seen);
        if (HasFatalFailure()) return;
    }
    EXPECT_TRUE(seen.grapple_on_flag) << "the grapple never hooked the flag";
}

// --- The apply path: in time and late ---

struct Decided {
    WorldState world;
    WorldStepEvents events;
    std::vector<AgentAction> actions;  // the author's, seqs set from `first_seq`
};

Decided decide(WorldState const& prev, PlayerInputState in, GameMap const& map,
               std::uint64_t first_seq = 1) {
    in.controls.tick = nextTick(prev.tick);
    WorldInput wi;
    wi.agent_inputs.push_back(AgentInput(in));
    Decided d;
    d.world = stepWorld(prev, wi, map, nullptr, &d.events);
    for (AgentActionRecord const& r : d.events.actions) {
        if (r.agent_id != k_author) continue;
        d.actions.push_back(r.action);
        d.actions.back().seq = first_seq++;
    }
    return d;
}

WorldState idle(WorldState w, GameMap const& map, int ticks, PlayerInputState in = {}) {
    for (int i = 0; i < ticks; ++i) {
        in.controls.tick = nextTick(w.tick);
        WorldInput wi;
        wi.agent_inputs.push_back(AgentInput(in));
        w = stepWorld(w, wi, map);
    }
    return w;
}

WorldState applyActions(WorldState const& prev, std::vector<AgentAction> actions,
                        GameMap const& map, WorldStepEvents* events, bool fire_held = false) {
    PlayerControls controls;
    controls.fire_held = fire_held;
    controls.tick = nextTick(prev.tick);
    WorldInput wi;
    wi.agent_inputs.push_back(AgentInput(controls, std::move(actions)));
    return stepWorld(prev, wi, map, nullptr, events);
}

// Whether the author's presentation sample in `events` reports a dash this tick.
bool authorDashed(WorldStepEvents const& events) {
    for (PresentationSample const& sample : events.presentation) {
        if (sample.agent_id == k_author) return sample.dashed;
    }
    return false;
}

PlayerState const& author(WorldState const& w) {
    PlayerState const* a = findAgent(w, k_author);
    EXPECT_NE(a, nullptr);
    return *a;
}

std::optional<AgentAction> onlyOfKind(std::vector<AgentAction> const& actions, ActionKind kind) {
    for (AgentAction const& a : actions) {
        if (a.kind == kind) return a;
    }
    return std::nullopt;
}

ProjectileState const* findRound(WorldState const& w, std::uint64_t id) {
    for (ProjectileState const& p : w.projectiles) {
        if (p.spawn.id == id) return &p;
    }
    return nullptr;
}

// A lone author standing on the flat floor with a single-pellet projectile weapon in k_weapon_1
// (equipped) and a chaingun in k_weapon_2.
WorldState loneAuthor(suit::SuitType suit = suit::SuitType::k_medium) {
    PlayerState a = agentAt(k_author, suit, 0);
    putInSlot(a, InventorySlot::k_weapon_1, WeaponType::k_disc_launcher_s);
    putInSlot(a, InventorySlot::k_weapon_2, WeaponType::k_chaingun_s);
    a.live.slots.current = k_w1;
    WorldState w;
    w.agents.push_back(a);
    return w;
}

WeaponType firstMagazineWeapon() {
    for (WeaponType const w : handWeapons()) {
        if (magazineRounds(w) > 1) return w;
    }
    return WeaponType::k_none;
}

PlayerInputState aimUp() {
    PlayerInputState in;
    in.controls.aim_target = pointAt(500, 0, 8000);  // steeply up: nothing to hit for a while
    return in;
}

constexpr std::array<int, 2> k_lags{1, k_action_late_window_ticks};

TEST(LateApplyTest, ALateShotsRoundMatchesTheInTimeRoundAtTheProducedTick) {
    GameMap const map = flatFloor();
    for (suit::SuitType const suit : allSuits())
        for (int lag = 1; lag <= k_action_late_window_ticks; ++lag) {
            WorldState const w0 = loneAuthor(suit);
            PlayerInputState fire = aimUp();
            fire.intents.fire_pressed = true;
            Decided const d = decide(w0, fire, map);
            std::optional<AgentAction> const shot = onlyOfKind(d.actions, ActionKind::k_fire);
            ASSERT_TRUE(shot.has_value());
            WorldState const in_time = idle(d.world, map, lag);

            WorldState const before = idle(w0, map, lag);
            WorldStepEvents events;
            WorldState const late = applyActions(before, {*shot}, map, &events);
            ASSERT_EQ(late.tick, in_time.tick);
            EXPECT_TRUE(events.rejected_actions.empty())
                << "lag " << lag << " suit " << static_cast<int>(suit);

            ProjectileState const* late_round = findRound(late, shot->first_projectile_id);
            ProjectileState const* ref_round = findRound(in_time, shot->first_projectile_id);
            ASSERT_NE(late_round, nullptr) << "lag " << lag << " suit " << static_cast<int>(suit);
            ASSERT_NE(ref_round, nullptr) << "lag " << lag << " suit " << static_cast<int>(suit);
            EXPECT_TRUE(samePoint(late_round->live.position, ref_round->live.position))
                << "lag " << lag << " suit " << static_cast<int>(suit);
            EXPECT_TRUE(sameVelocity(late_round->live.velocity, ref_round->live.velocity))
                << "lag " << lag << " suit " << static_cast<int>(suit);

            ASSERT_EQ(events.fires.size(), 1U)
                << "lag " << lag << " suit " << static_cast<int>(suit);
            EXPECT_EQ(events.fires[0].tick, shot->tick);
            EXPECT_TRUE(sameFire(events.fires[0], d.events.fires[0]))
                << "lag " << lag << " suit " << static_cast<int>(suit);
            EXPECT_EQ(author(late).live.slots.cooldown_remaining[k_w1],
                      author(in_time).live.slots.cooldown_remaining[k_w1])
                << "lag " << lag << " suit " << static_cast<int>(suit);
        }
}

TEST(LateApplyTest, ALateSwitchStampsTheActionTickAndMatchesTheInTimeSlots) {
    GameMap const map = flatFloor();
    for (suit::SuitType const suit : allSuits())
        for (int const lag : k_lags) {
            WorldState const w0 = loneAuthor(suit);
            PlayerInputState in;
            in.intents.select_slot = k_w2;
            Decided const d = decide(w0, in, map);
            std::optional<AgentAction> const sw = onlyOfKind(d.actions, ActionKind::k_slot_switch);
            ASSERT_TRUE(sw.has_value());
            WorldState const in_time = idle(d.world, map, lag);
            WorldStepEvents events;
            WorldState const late = applyActions(idle(w0, map, lag), {*sw}, map, &events);
            EXPECT_TRUE(events.rejected_actions.empty());
            PlayerState const& got = author(late);
            PlayerState const& want = author(in_time);
            EXPECT_EQ(got.live.slots.current, want.live.slots.current)
                << "lag " << lag << " suit " << static_cast<int>(suit);
            ASSERT_TRUE(got.live.slots.switched_at.has_value());
            EXPECT_EQ(*got.live.slots.switched_at, sw->tick)
                << "lag " << lag << " suit " << static_cast<int>(suit);
            EXPECT_EQ(got.live.slots.switched_at, want.live.slots.switched_at)
                << "lag " << lag << " suit " << static_cast<int>(suit);
        }
}

TEST(LateApplyTest, ALateReloadIsBackDatedToTheInTimeReload) {
    GameMap const map = flatFloor();
    WeaponType const mag = firstMagazineWeapon();
    ASSERT_NE(mag, WeaponType::k_none) << "no magazine weapon in the table";
    constexpr auto k_w3 = static_cast<std::size_t>(InventorySlot::k_weapon_3);
    for (suit::SuitType const suit : allSuits())
        for (int const lag : k_lags) {
            WorldState w0 = loneAuthor(suit);
            putInSlot(w0.agents[0], InventorySlot::k_weapon_3, mag);
            w0.agents[0].live.slots.current = static_cast<std::uint8_t>(k_w3);
            w0.agents[0].live.slots.magazine_rounds[k_w3] =
                static_cast<std::uint8_t>(magazineRounds(mag) - 1);
            PlayerInputState in;
            in.intents.reload_pressed = true;
            Decided const d = decide(w0, in, map);
            std::optional<AgentAction> const reload = onlyOfKind(d.actions, ActionKind::k_reload);
            ASSERT_TRUE(reload.has_value());
            WorldState const in_time = idle(d.world, map, lag);
            WorldStepEvents events;
            WorldState const late = applyActions(idle(w0, map, lag), {*reload}, map, &events);
            EXPECT_TRUE(events.rejected_actions.empty());
            EXPECT_EQ(author(late).live.slots.magazine_reload_remaining[k_w3],
                      author(in_time).live.slots.magazine_reload_remaining[k_w3])
                << "lag " << lag << " suit " << static_cast<int>(suit);
            EXPECT_EQ(author(late).live.slots.magazine_rounds[k_w3],
                      author(in_time).live.slots.magazine_rounds[k_w3])
                << "lag " << lag << " suit " << static_cast<int>(suit);
        }
}

TEST(LateApplyTest, ALateMeleeSwingIsBackDatedToTheInTimeSwing) {
    GameMap const map = flatFloor();
    for (suit::SuitType const suit : allSuits())
        for (int const lag : k_lags) {
            WorldState const w0 = loneAuthor(suit);
            PlayerInputState in;
            in.intents.melee_pressed = true;
            Decided const d = decide(w0, in, map);
            std::optional<AgentAction> const swing =
                onlyOfKind(d.actions, ActionKind::k_melee_swing);
            ASSERT_TRUE(swing.has_value());
            WorldState const in_time = idle(d.world, map, lag);
            WorldStepEvents events;
            WorldState const late = applyActions(idle(w0, map, lag), {*swing}, map, &events);
            EXPECT_TRUE(events.rejected_actions.empty());
            EXPECT_EQ(author(late).live.melee.swing_remaining_ns,
                      author(in_time).live.melee.swing_remaining_ns)
                << "lag " << lag << " suit " << static_cast<int>(suit);
            EXPECT_EQ(author(late).live.melee.cooldown_remaining,
                      author(in_time).live.melee.cooldown_remaining)
                << "lag " << lag << " suit " << static_cast<int>(suit);
        }
}

TEST(LateApplyTest, ALateArmCommitChargesAsTheInTimeCommitWithTheKeyHeld) {
    GameMap const map = flatFloor();
    for (suit::SuitType const suit : allSuits())
        for (int const lag : k_lags) {
            WorldState const w0 = loneAuthor(suit);
            PlayerInputState hold = aimUp();
            hold.intents.throw_held = true;
            Decided const d = decide(w0, hold, map);
            std::optional<AgentAction> const commit =
                onlyOfKind(d.actions, ActionKind::k_arm_commit);
            ASSERT_TRUE(commit.has_value());
            WorldState const in_time = idle(d.world, map, lag, hold);
            WorldStepEvents events;
            WorldState const late = applyActions(idle(w0, map, lag), {*commit}, map, &events);
            EXPECT_TRUE(events.rejected_actions.empty());
            EXPECT_EQ(author(late).live.arm.charge_ns, author(in_time).live.arm.charge_ns)
                << "lag " << lag << " suit " << static_cast<int>(suit);
            EXPECT_EQ(author(late).live.arm.items_ready, author(in_time).live.arm.items_ready)
                << "lag " << lag << " suit " << static_cast<int>(suit);
        }
}

PlayerInputState dashRight() {
    PlayerInputState in;
    in.controls.jet_held = true;
    in.controls.move_right = true;
    in.intents.dash_pressed = true;
    return in;
}

TEST(LateApplyTest, ALateDashImpulsesAtTheProducedTickAndReportsTheDash) {
    GameMap const map = flatFloor();
    for (suit::SuitType const suit : allSuits())
        for (int const lag : k_lags) {
            WorldState const w0 = loneAuthor(suit);
            Decided const d = decide(w0, dashRight(), map);
            std::optional<AgentAction> const dash = onlyOfKind(d.actions, ActionKind::k_dash);
            ASSERT_TRUE(dash.has_value());
            WorldState const in_time = idle(d.world, map, lag);
            WorldState const before = idle(w0, map, lag);
            WorldStepEvents events;
            WorldState const late = applyActions(before, {*dash}, map, &events);
            WorldState const without = applyActions(before, {}, map, nullptr);
            EXPECT_TRUE(events.rejected_actions.empty());
            EXPECT_TRUE(authorDashed(events))
                << "lag " << lag << " suit " << static_cast<int>(suit);
            EXPECT_GT(author(late).live.body.velocity.x, author(without).live.body.velocity.x)
                << "lag " << lag << " suit " << static_cast<int>(suit);
            EXPECT_EQ(author(late).live.vitals.overcharge_remaining_ns,
                      author(in_time).live.vitals.overcharge_remaining_ns)
                << "lag " << lag << " suit " << static_cast<int>(suit);
        }
}

// --- an upward dash adds dashImpulse(suit, up) along its direction ---

// The author high above the floor, at rest and airborne with full energy.
WorldState airborneAuthor(suit::SuitType suit) {
    WorldState w = loneAuthor(suit);
    w.agents[0].live.body.position = pointAt(0, 0, 500'000);
    w.agents[0].live.body.prev_position = w.agents[0].live.body.position;
    w.agents[0].live.body.grounded = false;
    return w;
}

PlayerInputState jetUp() {
    PlayerInputState in;
    in.controls.jet_held = true;
    in.controls.thrust_z = 1;
    return in;
}

// The one-tick dash tolerance: a hundredth of the suit's level dash (the tick's own drag on a
// dash-sized speed stays well inside it).
Speed dashTolerance(suit::SuitType suit) { return dashImpulse(suit, 0.0) * 0.01; }

TEST(DashGravityLossTest, AStraightUpDashAddsTheUpwardImpulseOnTopOfTheJetTickForEverySuit) {
    GameMap const map = flatFloor();
    for (suit::SuitType const suit : allSuits()) {
        WorldState const w0 = airborneAuthor(suit);
        PlayerInputState dash = jetUp();
        dash.intents.dash_pressed = true;
        Decided const d = decide(w0, dash, map);
        ASSERT_TRUE(onlyOfKind(d.actions, ActionKind::k_dash).has_value())
            << "test setup: the dash must fire for " << suit::displayName(suit);
        WorldState const jet_only = idle(w0, map, 1, jetUp());
        Speed const gained =
            author(d.world).live.body.velocity.z - author(jet_only).live.body.velocity.z;
        EXPECT_QUANTITY_NEAR(dashImpulse(suit, 1.0), gained, dashTolerance(suit))
            << suit::displayName(suit);
    }
}

// The dash tick's energy: the dash's cost on top of what the jet tick alone leaves, give or take
// one tick of regeneration, rounded up to whole energy (a dash may block or the full-pool clamp may
// swallow it).
TEST(DashGravityLossTest, AStraightUpDashCostsTheSuitDashCostForEverySuit) {
    GameMap const map = flatFloor();
    for (suit::SuitType const suit : allSuits()) {
        WorldState const w0 = airborneAuthor(suit);
        PlayerInputState dash = jetUp();
        dash.intents.dash_pressed = true;
        Decided const d = decide(w0, dash, map);
        ASSERT_TRUE(onlyOfKind(d.actions, ActionKind::k_dash).has_value())
            << "test setup: the dash must fire for " << suit::displayName(suit);
        WorldState const jet_only = idle(w0, map, 1, jetUp());
        constexpr std::int64_t k_ns_per_s = 1'000'000'000;
        std::int64_t const regen_tick =
            (static_cast<std::int64_t>(suit::describe(suit).energy_regen_per_second) *
                 k_physics_tick_ns +
             k_ns_per_s - 1) /
            k_ns_per_s;
        std::int64_t const drop = static_cast<std::int64_t>(author(jet_only).live.vitals.energy) -
                                  author(d.world).live.vitals.energy;
        std::int64_t const cost = suit::describe(suit).dash_energy_cost;
        EXPECT_GE(drop, cost - regen_tick) << suit::displayName(suit);
        EXPECT_LE(drop, cost + regen_tick) << suit::displayName(suit);
    }
}

TEST(DashGravityLossTest, AFortyFiveDegreeDashAddsTheImpulseForItsUpComponentAlongItsDirection) {
    GameMap const map = flatFloor();
    double const k_sin45 = std::sqrt(0.5);
    for (suit::SuitType const suit : allSuits()) {
        WorldState const w0 = airborneAuthor(suit);
        PlayerInputState jet = jetUp();
        jet.controls.move_right = true;
        PlayerInputState dash = jet;
        dash.intents.dash_pressed = true;
        Decided const d = decide(w0, dash, map);
        ASSERT_TRUE(onlyOfKind(d.actions, ActionKind::k_dash).has_value())
            << "test setup: the dash must fire for " << suit::displayName(suit);
        WorldState const jet_only = idle(w0, map, 1, jet);
        PlayerState const& a = author(d.world);
        PlayerState const& b = author(jet_only);
        Speed const along = (Speed(a.live.body.velocity.x - b.live.body.velocity.x) +
                             Speed(a.live.body.velocity.z - b.live.body.velocity.z)) *
                            k_sin45;
        EXPECT_QUANTITY_NEAR(dashImpulse(suit, k_sin45), along, dashTolerance(suit))
            << suit::displayName(suit);
    }
}

TEST(DashGravityLossTest, ALateUpwardDashGetsTheSameUpwardImpulseAsTheDecidedOne) {
    GameMap const map = flatFloor();
    for (suit::SuitType const suit : allSuits())
        for (int const lag : k_lags) {
            WorldState const w0 = airborneAuthor(suit);
            AgentAction dash;
            dash.kind = ActionKind::k_dash;
            dash.tick = nextTick(w0.tick);
            dash.seq = 1;
            dash.thrust = {0, 0, 1};
            WorldState const before = idle(w0, map, lag);
            WorldStepEvents events;
            WorldState const late = applyActions(before, {dash}, map, &events);
            WorldState const without = applyActions(before, {}, map, nullptr);
            EXPECT_TRUE(events.rejected_actions.empty())
                << "lag " << lag << " " << suit::displayName(suit);
            ASSERT_TRUE(authorDashed(events)) << "lag " << lag << " " << suit::displayName(suit);
            Speed const gained =
                author(late).live.body.velocity.z - author(without).live.body.velocity.z;
            EXPECT_QUANTITY_NEAR(dashImpulse(suit, 1.0), gained, dashTolerance(suit))
                << "lag " << lag << " " << suit::displayName(suit);
        }
}

TEST(LateApplyTest, ALateJumpImpulsesAtTheProducedTickWithABackDatedCooldown) {
    GameMap const map = flatFloor();
    for (suit::SuitType const suit : allSuits())
        for (int const lag : k_lags) {
            WorldState const w0 = loneAuthor(suit);
            PlayerInputState in;
            in.intents.jump_pressed = true;
            Decided const d = decide(w0, in, map);
            std::optional<AgentAction> const jump = onlyOfKind(d.actions, ActionKind::k_jump);
            ASSERT_TRUE(jump.has_value());
            WorldState const in_time = idle(d.world, map, lag);
            WorldState const before = idle(w0, map, lag);
            WorldStepEvents events;
            WorldState const late = applyActions(before, {*jump}, map, &events);
            WorldState const without = applyActions(before, {}, map, nullptr);
            EXPECT_TRUE(events.rejected_actions.empty());
            EXPECT_GT(author(late).live.body.velocity.z, author(without).live.body.velocity.z)
                << "lag " << lag << " suit " << static_cast<int>(suit);
            EXPECT_EQ(author(late).live.body.jump_cooldown_remaining,
                      author(in_time).live.body.jump_cooldown_remaining)
                << "lag " << lag << " suit " << static_cast<int>(suit);
        }
}

TEST(LateApplyTest, ALateDashWhoseEnergyRanOutIsRejectedGateClosed) {
    GameMap const map = flatFloor();
    WorldState const w0 = loneAuthor();
    Decided const d = decide(w0, dashRight(), map);
    std::optional<AgentAction> const dash = onlyOfKind(d.actions, ActionKind::k_dash);
    ASSERT_TRUE(dash.has_value());
    WorldState before = idle(w0, map, 3);
    before.agents[0].live.vitals.energy = 0;
    WorldStepEvents events;
    WorldState const late = applyActions(before, {*dash}, map, &events);
    ASSERT_EQ(events.rejected_actions.size(), 1U);
    EXPECT_EQ(events.rejected_actions[0].agent_id, k_author);
    EXPECT_EQ(events.rejected_actions[0].seq, dash->seq);
    EXPECT_EQ(events.rejected_actions[0].reason, ActionRejectReason::k_gate_closed);
    EXPECT_FALSE(authorDashed(events));
}

TEST(InTimeApplyTest, AGateClosedActionIsRejectedAndALaterOneOfTheListStillApplies) {
    GameMap const map = flatFloor();
    WorldState const w0 = loneAuthor();
    PlayerInputState fire = aimUp();
    fire.intents.fire_pressed = true;
    Decided const first = decide(w0, fire, map);
    std::optional<AgentAction> const shot = onlyOfKind(first.actions, ActionKind::k_fire);
    ASSERT_TRUE(shot.has_value());
    ASSERT_GT(author(first.world).live.slots.cooldown_remaining[k_w1], 0 * ns);

    // The same shot again next tick, with a fresh id: the disc launcher's cooldown is running.
    AgentAction again = *shot;
    again.tick = nextTick(first.world.tick);
    again.seq = 10;
    again.first_projectile_id = (k_author << 32) | author(first.world).live.projectiles_spawned;
    AgentAction dash;
    dash.kind = ActionKind::k_dash;
    dash.tick = again.tick;
    dash.seq = 11;
    dash.thrust = {1, 0, 0};

    WorldStepEvents events;
    WorldState const next = applyActions(first.world, {again, dash}, map, &events);
    ASSERT_EQ(events.rejected_actions.size(), 1U);
    EXPECT_EQ(events.rejected_actions[0].seq, 10U);
    EXPECT_EQ(events.rejected_actions[0].reason, ActionRejectReason::k_gate_closed);
    bool fire_applied = false;
    bool dash_applied = false;
    for (AgentActionRecord const& r : events.actions) {
        fire_applied = fire_applied || r.action.seq == 10;
        dash_applied = dash_applied || r.action.seq == 11;
    }
    EXPECT_FALSE(fire_applied);
    EXPECT_TRUE(dash_applied);
    EXPECT_TRUE(events.fires.empty());
    EXPECT_EQ(findRound(next, again.first_projectile_id), nullptr);
    EXPECT_TRUE(authorDashed(events));
}

// --- checkAuthoredActions ---

struct Judged {
    PlayerState before;
    std::vector<AgentAction> actions;
    PlayerControls controls;
};

// The author's decided actions of one tick from `w`, its state before them and the controls.
Judged judgedFrom(WorldState const& w, PlayerInputState in, GameMap const& map) {
    Decided const d = decide(w, in, map);
    in.controls.tick = nextTick(w.tick);
    return Judged{author(w), d.actions, in.controls};
}

std::vector<AuthoredJudgement> judgeFull(PlayerState const& before, Judged const& j,
                                         std::vector<AgentAction> const& actions,
                                         GameMap const& map) {
    return checkAuthoredActions(before, j.controls, actions, map, MovementConstraint(Slice{}), {},
                                {});
}

std::vector<std::optional<ActionRejectReason>> judge(PlayerState const& before, Judged const& j,
                                                     std::vector<AgentAction> const& actions,
                                                     GameMap const& map) {
    std::vector<std::optional<ActionRejectReason>> reasons;
    for (AuthoredJudgement const& judged : judgeFull(before, j, actions, map)) {
        reasons.push_back(judged.reason);
    }
    return reasons;
}

AuthoredJudgement judgeOneFull(PlayerState const& before, Judged const& j,
                               AgentAction const& action, GameMap const& map) {
    std::vector<AuthoredJudgement> const r = judgeFull(before, j, {action}, map);
    EXPECT_EQ(r.size(), 1U);
    return r.empty() ? AuthoredJudgement{} : r[0];
}

std::optional<ActionRejectReason> judgeOne(PlayerState const& before, Judged const& j,
                                           AgentAction const& action, GameMap const& map) {
    return judgeOneFull(before, j, action, map).reason;
}

struct GateCase {
    std::string name;
    PlayerInputState input;
    ActionKind kind;
    std::function<void(PlayerState&)> close;
};

TEST(CheckAuthoredActionsTest, EachKindPassesWhereTheDecidePathActsAndFailsBehindAClosedGate) {
    GameMap const map = flatFloor();
    PlayerInputState fire = aimUp();
    fire.intents.fire_pressed = true;
    PlayerInputState jump;
    jump.intents.jump_pressed = true;
    PlayerInputState hold = aimUp();
    hold.intents.throw_held = true;
    PlayerInputState sw;
    sw.intents.select_slot = k_w2;
    std::vector<GateCase> const cases{
        {"fire / cooldown running", fire, ActionKind::k_fire,
         [](PlayerState& p) { p.live.slots.cooldown_remaining[k_w1] = 1'000'000'000 * ns; }},
        {"fire / melee swing out", fire, ActionKind::k_fire,
         [](PlayerState& p) { p.live.melee.swing_remaining_ns = 1'000'000'000 * ns; }},
        {"fire / spawn hold", fire, ActionKind::k_fire,
         [](PlayerState& p) { p.live.vitals.spawn_hold_remaining_ns = 1'000'000'000 * ns; }},
        {"jump / not grounded", jump, ActionKind::k_jump,
         [](PlayerState& p) {
             p.live.body.position = pointAt(0, 0, 3000);
             p.live.body.prev_position = p.live.body.position;
             p.live.body.grounded = false;
         }},
        {"dash / energy short", dashRight(), ActionKind::k_dash,
         [](PlayerState& p) { p.live.vitals.energy = 0; }},
        {"arm commit / overcharged", hold, ActionKind::k_arm_commit,
         [](PlayerState& p) { p.live.vitals.overcharge_remaining_ns = 1'000'000'000 * ns; }},
        {"switch / unoccupied slot", sw, ActionKind::k_slot_switch,
         [](PlayerState& p) { p.spawn.loadout.weapons[k_w2] = WeaponType::k_none; }},
    };
    for (suit::SuitType const suit : allSuits()) {
        for (GateCase const& c : cases) {
            WorldState const w = loneAuthor(suit);
            Judged const j = judgedFrom(w, c.input, map);
            std::optional<AgentAction> const action = onlyOfKind(j.actions, c.kind);
            ASSERT_TRUE(action.has_value()) << c.name;
            EXPECT_EQ(judgeOne(j.before, j, *action, map), std::nullopt) << c.name;
            PlayerState closed = j.before;
            c.close(closed);
            EXPECT_EQ(judgeOne(closed, j, *action, map), ActionRejectReason::k_gate_closed)
                << c.name;
        }
    }
}

AgentAction decidedShot(WorldState const& w, GameMap const& map, Judged* out) {
    PlayerInputState fire = aimUp();
    fire.intents.fire_pressed = true;
    *out = judgedFrom(w, fire, map);
    std::optional<AgentAction> const shot = onlyOfKind(out->actions, ActionKind::k_fire);
    EXPECT_TRUE(shot.has_value());
    return shot.value_or(AgentAction{});
}

TEST(CheckAuthoredActionsTest, AShotsOriginIsKeptExactlyAtTheToleranceAndReBasedAMillimetreBeyond) {
    GameMap const map = flatFloor();
    Judged j;
    AgentAction const shot = decidedShot(loneAuthor(), map, &j);
    AgentAction at = shot;
    at.basis.origin.x = at.basis.origin.x + k_action_origin_tolerance_mm;
    AuthoredJudgement const kept = judgeOneFull(j.before, j, at, map);
    EXPECT_EQ(kept.reason, std::nullopt);
    EXPECT_FALSE(kept.rebased);
    EXPECT_TRUE(samePoint(kept.basis.origin, at.basis.origin));
    AgentAction beyond = at;
    beyond.basis.origin.x = beyond.basis.origin.x + 1 * mm;
    AuthoredJudgement const rebased = judgeOneFull(j.before, j, beyond, map);
    EXPECT_EQ(rebased.reason, std::nullopt);
    EXPECT_TRUE(rebased.rebased);
    EXPECT_TRUE(samePoint(rebased.basis.origin, shot.basis.origin));
}

// An authored marker placement is judged against placementLaunchBasis for the
// marker (checkAuthoredActions/stepAuthored: "placementLaunchBasis ... for a throw by the arm item
// it holds"), so the decided placement passes, a shifted origin is re-based to it, and the placed
// turret sits at that basis's origin, which differs from the protector's basis for the same aim.
TEST(CheckAuthoredActionsTest, AMarkerPlacementIsJudgedAgainstTheMarkersPlacementBasis) {
    GameMap const map = flatFloor();
    WorldState w = loneAuthor();
    giveArm(w.agents[0], WeaponType::k_marker);
    ASSERT_EQ(w.agents[0].live.arm.item, ArmItem::k_marker_turret);
    PlayerInputState in;
    in.controls.aim_target = pointAt(3000, 0, 0);
    std::optional<AgentAction> placement;
    Judged j;
    WorldState after;
    for (int t = 0; t < 400 && !placement.has_value(); ++t) {
        in.intents.throw_held = t < 30;
        j = judgedFrom(w, in, map);
        Decided const d = decide(w, in, map);
        placement = onlyOfKind(d.actions, ActionKind::k_arm_throw);
        after = d.world;
        if (!placement.has_value()) w = d.world;
    }
    ASSERT_TRUE(placement.has_value()) << "the marker was never placed";
    EXPECT_EQ(judgeOne(j.before, j, *placement, map), std::nullopt);

    AgentAction shifted = *placement;
    shifted.basis.origin.x = shifted.basis.origin.x + k_action_origin_tolerance_mm + 1 * mm;
    AuthoredJudgement const rebased = judgeOneFull(j.before, j, shifted, map);
    EXPECT_EQ(rebased.reason, std::nullopt);
    EXPECT_TRUE(rebased.rebased);
    EXPECT_TRUE(samePoint(rebased.basis.origin, placement->basis.origin));

    LaunchBasis const expected =
        placementLaunchBasis(author(after), placement->basis.aim_target, placement->basis.yaw, map,
                             DeployableKind::k_marker_turret);
    EXPECT_TRUE(samePoint(placement->basis.origin, expected.origin));
    LaunchBasis const protector_basis =
        placementLaunchBasis(author(after), placement->basis.aim_target, placement->basis.yaw, map,
                             DeployableKind::k_protector_turret);
    EXPECT_FALSE(samePoint(placement->basis.origin, protector_basis.origin))
        << "the marker's basis must differ from the protector's";
    bool placed = false;
    for (DeployableState const& d : after.deployables) {
        if (d.spawn.kind != DeployableKind::k_marker_turret) continue;
        placed = true;
        EXPECT_TRUE(samePoint(d.live.center, expected.origin));
    }
    EXPECT_TRUE(placed);
}

// A jump from a protector's top is judged against the deployables of its tick: the decided jump
// passes, as it would in time, and the same author with no deployable under it is airborne.
TEST(CheckAuthoredActionsTest, AJumpFromADeployablesTopPassesAgainstThatTicksDeployables) {
    GameMap const map = flatFloor();
    WorldState w = loneAuthor();
    PlayerState placer;
    placer.spawn.agent_id = k_bystander;
    w.deployables.push_back(
        placedDeployable(DeployableKind::k_protector_turret, placer, 0, pointAt(0, 0, 0), 1));
    w.agents[0].live.body.position = pointAt(0, 0, 4000);
    w.agents[0].live.body.prev_position = w.agents[0].live.body.position;
    w.agents[0].live.body.grounded = false;
    w = idle(w, map, 300);
    ASSERT_EQ(w.deployables.size(), 1U);
    ASSERT_TRUE(author(w).live.body.grounded);
    ASSERT_GT(author(w).live.body.position.z, 100 * mm) << "the author must rest on the top";
    PlayerInputState jump;
    jump.intents.jump_pressed = true;
    Judged const j = judgedFrom(w, jump, map);
    std::optional<AgentAction> const action = onlyOfKind(j.actions, ActionKind::k_jump);
    ASSERT_TRUE(action.has_value());
    std::vector<AuthoredJudgement> const verdicts =
        checkAuthoredActions(j.before, j.controls, std::vector<AgentAction>{*action}, map,
                             MovementConstraint(Slice{}), w.deployables, w.rubber_patches);
    ASSERT_EQ(verdicts.size(), 1U);
    EXPECT_EQ(verdicts[0].reason, std::nullopt);
    EXPECT_EQ(judgeOne(j.before, j, *action, map), ActionRejectReason::k_gate_closed);
}

TEST(CheckAuthoredActionsTest, AShotsVelocityIsKeptExactlyAtTheToleranceAndReBasedBeyond) {
    GameMap const map = flatFloor();
    Judged j;
    AgentAction const shot = decidedShot(loneAuthor(), map, &j);
    AgentAction at = shot;
    at.basis.shooter_velocity.z = at.basis.shooter_velocity.z + k_action_shooter_velocity_tolerance;
    AuthoredJudgement const kept = judgeOneFull(j.before, j, at, map);
    EXPECT_EQ(kept.reason, std::nullopt);
    EXPECT_FALSE(kept.rebased);
    EXPECT_EQ(kept.basis.shooter_velocity.z, at.basis.shooter_velocity.z);
    AgentAction beyond = at;
    beyond.basis.shooter_velocity.z = beyond.basis.shooter_velocity.z + 1 * (mm / s);
    AuthoredJudgement const rebased = judgeOneFull(j.before, j, beyond, map);
    EXPECT_EQ(rebased.reason, std::nullopt);
    EXPECT_TRUE(rebased.rebased);
    EXPECT_EQ(rebased.basis.shooter_velocity.z, shot.basis.shooter_velocity.z);
}

TEST(CheckAuthoredActionsTest, AShotsIdMustBeTheAuthorsOwnAndNotAlreadySpent) {
    GameMap const map = flatFloor();
    WorldState w = loneAuthor();
    w.agents[0].live.projectiles_spawned = 5;
    Judged j;
    AgentAction const shot = decidedShot(w, map, &j);
    EXPECT_EQ(shot.first_projectile_id, (k_author << 32) | 5U);
    EXPECT_EQ(judgeOne(j.before, j, shot, map), std::nullopt);

    AgentAction foreign = shot;
    foreign.first_projectile_id = ((k_author + 1) << 32) | 5U;
    EXPECT_EQ(judgeOne(j.before, j, foreign, map), ActionRejectReason::k_bad_projectile_id);
    AgentAction spent = shot;
    spent.first_projectile_id = (k_author << 32) | 4U;
    EXPECT_EQ(judgeOne(j.before, j, spent, map), ActionRejectReason::k_bad_projectile_id);
}

// An honest large-chaingun shot is admitted from either barrel: the server derives the origin
// with the action's own first_projectile_id, so the barrel an even and an odd spawn count pick
// matches. An origin shifted past the tolerance is re-based to that barrel's muzzle.
TEST(CheckAuthoredActionsTest, AnHonestLargeChaingunShotPassesFromEitherBarrel) {
    GameMap const map = flatFloor();
    std::vector<Vec3Point<ExactLength>> origins;
    for (std::uint64_t const spawned : {10U, 11U}) {
        WorldState w = loneAuthor(suit::SuitType::k_heavy);
        putInSlot(w.agents[0], InventorySlot::k_weapon_1, WeaponType::k_chaingun_l);
        spunUp(w.agents[0]);
        w.agents[0].live.projectiles_spawned = spawned;
        PlayerInputState fire = aimUp();
        fire.controls.aim_target = pointAt(20'000, 3000, 1500);
        fire.intents.fire_pressed = true;
        fire.controls.fire_held = true;
        Judged const j = judgedFrom(w, fire, map);
        std::optional<AgentAction> const shot = onlyOfKind(j.actions, ActionKind::k_fire);
        ASSERT_TRUE(shot.has_value()) << spawned;
        EXPECT_EQ(shot->first_projectile_id & 0xFFFF'FFFFU, spawned);
        EXPECT_EQ(judgeOne(j.before, j, *shot, map), std::nullopt) << spawned;
        origins.push_back(shot->basis.origin);

        AgentAction shifted = *shot;
        shifted.basis.origin.y = shifted.basis.origin.y + k_action_origin_tolerance_mm + 1 * mm;
        AuthoredJudgement const rebased = judgeOneFull(j.before, j, shifted, map);
        EXPECT_EQ(rebased.reason, std::nullopt) << spawned;
        EXPECT_TRUE(rebased.rebased) << spawned;
        EXPECT_TRUE(samePoint(rebased.basis.origin, shot->basis.origin)) << spawned;
    }
    ASSERT_EQ(origins.size(), 2U);
    EXPECT_NE(origins[0].y, origins[1].y) << "consecutive spawn counts left the same barrel";
}

// A batch is judged in order against the state the earlier actions leave: a fire on the new slot
// right after a switch in the same tick is judged against the post-switch slot, whose switch gate
// (AgentSlots::cooldown_remaining) refuses it; the same fire from a body already on that slot is
// admitted.
TEST(CheckAuthoredActionsTest, ASwitchThenAFireInTheSameTickJudgesTheFireOnTheSwitchGatedNewSlot) {
    GameMap const map = flatFloor();
    WorldState w = loneAuthor();
    PlayerInputState switch_only = aimUp();
    switch_only.intents.select_slot = k_w2;
    Judged const j = judgedFrom(w, switch_only, map);
    std::optional<AgentAction> const sw = onlyOfKind(j.actions, ActionKind::k_slot_switch);
    ASSERT_TRUE(sw.has_value());
    EXPECT_FALSE(onlyOfKind(j.actions, ActionKind::k_fire).has_value());

    WorldState on_new_slot = w;
    on_new_slot.agents[0].live.slots.current = k_w2;
    spunUp(on_new_slot.agents[0]);
    PlayerInputState fire = aimUp();
    fire.intents.fire_pressed = true;
    fire.controls.fire_held = true;
    Judged const on_new = judgedFrom(on_new_slot, fire, map);
    std::optional<AgentAction> const decided_shot = onlyOfKind(on_new.actions, ActionKind::k_fire);
    ASSERT_TRUE(decided_shot.has_value());
    AgentAction shot = *decided_shot;
    shot.seq = sw->seq + 1;
    ASSERT_EQ(shot.slot, k_w2);
    EXPECT_EQ(judgeOne(on_new.before, on_new, shot, map), std::nullopt)
        << "the same fire from a body already on the new slot is admitted";

    std::vector<std::optional<ActionRejectReason>> const both =
        judge(j.before, j, {*sw, shot}, map);
    ASSERT_EQ(both.size(), 2U);
    EXPECT_EQ(both[0], std::nullopt);
    EXPECT_EQ(both[1], ActionRejectReason::k_gate_closed)
        << "the fire right after the switch is refused by the new slot's switch gate";
}

TEST(CheckAuthoredActionsTest, ARefusedFirstActionDoesNotChangeTheSecondsVerdict) {
    GameMap const map = flatFloor();
    Judged j;
    AgentAction const shot = decidedShot(loneAuthor(), map, &j);
    AgentAction bad_switch;
    bad_switch.kind = ActionKind::k_slot_switch;
    bad_switch.tick = shot.tick;
    bad_switch.seq = 50;
    bad_switch.slot = static_cast<std::uint8_t>(InventorySlot::k_weapon_4);
    ASSERT_EQ(j.before.spawn.loadout.weapons[bad_switch.slot], WeaponType::k_sword)
        << "loneAuthor leaves k_weapon_4 at its default";
    j.before.spawn.loadout.weapons[bad_switch.slot] = WeaponType::k_none;
    std::vector<std::optional<ActionRejectReason>> const r =
        judge(j.before, j, {bad_switch, shot}, map);
    ASSERT_EQ(r.size(), 2U);
    EXPECT_EQ(r[0], ActionRejectReason::k_gate_closed);
    EXPECT_EQ(r[1], std::nullopt);
    EXPECT_EQ(r[1], judgeOne(j.before, j, shot, map));
}

// --- spawnFromBasis ---

ProjectileState spawnedFor(WorldState const& after, AgentAction const& action, std::size_t pellet) {
    return spawnFromBasis(author(after), action, pellet);
}

TEST(SpawnFromBasisTest, EveryPelletMatchesTheDecidePathsFireEvent) {
    GameMap const map = flatFloor();
    for (WeaponType const w : handWeapons()) {
        WorldState w0 = loneAuthor();
        putInSlot(w0.agents[0], InventorySlot::k_weapon_1, w);
        spunUp(w0.agents[0]);
        PlayerInputState fire = aimUp();
        fire.intents.fire_pressed = true;
        fire.controls.fire_held = true;
        Decided const d = decide(w0, fire, map);
        std::optional<AgentAction> const shot = onlyOfKind(d.actions, ActionKind::k_fire);
        ASSERT_TRUE(shot.has_value()) << weapon::name(w);
        std::size_t const pellets = roundsSpawnedBy(author(d.world), *shot);
        ASSERT_EQ(pellets, d.events.fires.size()) << weapon::name(w);
        for (std::size_t i = 0; i < pellets; ++i) {
            ProjectileState const p = spawnedFor(d.world, *shot, i);
            EXPECT_EQ(p.spawn.id, shot->first_projectile_id + i) << weapon::name(w);
            EXPECT_TRUE(samePoint(p.live.position, shot->basis.origin)) << weapon::name(w);
            FireEvent const* match = nullptr;
            for (FireEvent const& f : d.events.fires) {
                if (f.projectile_id == p.spawn.id) match = &f;
            }
            ASSERT_NE(match, nullptr) << weapon::name(w) << " pellet " << i;
            EXPECT_TRUE(sameVelocity(p.live.velocity, match->velocity)) << weapon::name(w);
            EXPECT_EQ(p.spawn.spawn_timestamp, shot->tick);
            EXPECT_EQ(p.spawn.owner, k_author);
        }
    }
}

double relativeSpeedMmS(ProjectileState const& p, Vec3<ExactSpeed> const& shooter) {
    double const x =
        static_cast<double>((p.live.velocity.x - shooter.x).numerical_value_in(mm / s));
    double const y =
        static_cast<double>((p.live.velocity.y - shooter.y).numerical_value_in(mm / s));
    double const z =
        static_cast<double>((p.live.velocity.z - shooter.z).numerical_value_in(mm / s));
    return std::sqrt(x * x + y * y + z * z);
}

TEST(SpawnFromBasisTest, PelletsDifferFromPelletZeroOnlyByDirection) {
    GameMap const map = flatFloor();
    WorldState w0 = loneAuthor();
    putInSlot(w0.agents[0], InventorySlot::k_weapon_1, WeaponType::k_shotgun);
    std::size_t const pellets = weapon::describe(WeaponType::k_shotgun).firing.pellets;
    ASSERT_GT(pellets, 1U);
    w0.agents[0].live.body.velocity = Vec3<ExactSpeed>{3000 * (mm / s), 0 * (mm / s), 0 * (mm / s)};
    PlayerInputState fire = aimUp();
    fire.intents.fire_pressed = true;
    Decided const d = decide(w0, fire, map);
    std::optional<AgentAction> const shot = onlyOfKind(d.actions, ActionKind::k_fire);
    ASSERT_TRUE(shot.has_value());
    ProjectileState const zero = spawnedFor(d.world, *shot, 0);
    double const speed0 = relativeSpeedMmS(zero, shot->basis.shooter_velocity);
    bool any_other_direction = false;
    for (std::size_t i = 1; i < pellets; ++i) {
        ProjectileState const p = spawnedFor(d.world, *shot, i);
        // The launch velocity is quantized to whole mm/s per axis.
        EXPECT_NEAR(relativeSpeedMmS(p, shot->basis.shooter_velocity), speed0, 3.0) << i;
        EXPECT_TRUE(samePoint(p.live.position, zero.live.position));
        any_other_direction =
            any_other_direction || !sameVelocity(p.live.velocity, zero.live.velocity);
    }
    EXPECT_TRUE(any_other_direction);
}

TEST(SpawnFromBasisTest, ADegenerateAimLaunchesLikeTheDecidePath) {
    GameMap const map = flatFloor();
    WorldState const w0 = loneAuthor();
    Judged j;
    AgentAction const normal = decidedShot(w0, map, &j);
    // Aim straight at the muzzle the normal shot left from.
    PlayerInputState fire;
    fire.intents.fire_pressed = true;
    fire.controls.aim_target = normal.basis.origin;
    Decided const d = decide(w0, fire, map);
    std::optional<AgentAction> const shot = onlyOfKind(d.actions, ActionKind::k_fire);
    ASSERT_TRUE(shot.has_value());
    ASSERT_EQ(d.events.fires.size(), 1U);
    ProjectileState const p = spawnedFor(d.world, *shot, 0);
    EXPECT_TRUE(sameVelocity(p.live.velocity, d.events.fires[0].velocity));
    EXPECT_GT(relativeSpeedMmS(p, shot->basis.shooter_velocity), 0.0);

    AgentAction at_origin = *shot;
    at_origin.basis.aim_target = at_origin.basis.origin;
    ProjectileState const q = spawnedFor(d.world, at_origin, 0);
    EXPECT_GT(relativeSpeedMmS(q, at_origin.basis.shooter_velocity), 0.0)
        << "an aim point on the origin still launches along the fallback direction";
}

// --- Several actions of a kind landing on one tick ---

// The chaingun in k_weapon_2 equipped and spun up: the author's first shot at tick 1 and a second
// shot the decide path fires as soon as the cooldown allows, with the world just before each.
struct TwoShots {
    WorldState w0;
    AgentAction first;
    AgentAction second;
    int second_after = 0;  // ticks from w0 to the second shot's tick
};

TwoShots twoChaingunShots(GameMap const& map) {
    TwoShots out;
    out.w0 = loneAuthor();
    out.w0.agents[0].live.slots.current = k_w2;
    spunUp(out.w0.agents[0]);
    PlayerInputState fire = aimUp();
    fire.intents.fire_pressed = true;
    fire.controls.fire_held = true;
    Decided d = decide(out.w0, fire, map);
    out.first = onlyOfKind(d.actions, ActionKind::k_fire).value_or(AgentAction{});
    WorldState w = d.world;
    for (int t = 2; t < k_action_late_window_ticks; ++t) {
        Decided next = decide(w, fire, map, 10 + static_cast<std::uint64_t>(t));
        if (std::optional<AgentAction> const s = onlyOfKind(next.actions, ActionKind::k_fire)) {
            out.second = *s;
            out.second_after = t;
            break;
        }
        w = next.world;
    }
    return out;
}

std::size_t firesWithId(WorldStepEvents const& events, std::uint64_t id) {
    std::size_t n = 0;
    for (FireEvent const& f : events.fires) n += f.projectile_id == id ? 1 : 0;
    return n;
}

TEST(LateApplyTest, TwoLateFiresLandingOnOneTickBothSpawn) {
    GameMap const map = flatFloor();
    TwoShots const shots = twoChaingunShots(map);
    ASSERT_GT(shots.second_after, 0) << "the chaingun never fired twice inside the window";
    WorldState const before = idle(shots.w0, map, shots.second_after + 1);
    WorldStepEvents events;
    WorldState const late = applyActions(before, {shots.first, shots.second}, map, &events);
    EXPECT_TRUE(events.rejected_actions.empty());
    EXPECT_EQ(firesWithId(events, shots.first.first_projectile_id), 1U);
    EXPECT_EQ(firesWithId(events, shots.second.first_projectile_id), 1U);
    EXPECT_NE(findRound(late, shots.first.first_projectile_id), nullptr);
    EXPECT_NE(findRound(late, shots.second.first_projectile_id), nullptr);
}

TEST(LateApplyTest, ALateFireAndAnInTimeFireLandingOnOneTickBothSpawn) {
    GameMap const map = flatFloor();
    TwoShots const shots = twoChaingunShots(map);
    ASSERT_GT(shots.second_after, 0);
    // Late by more than the cooldown, so the back-dated cooldown has run out by the produced tick.
    // The author kept the chaingun spun up meanwhile and still holds fire on the produced tick.
    WorldState before = idle(shots.w0, map, shots.second_after + 1);
    spunUp(before.agents[0]);
    PlayerInputState fire = aimUp();
    fire.intents.fire_pressed = true;
    fire.controls.fire_held = true;
    Decided const own = decide(before, fire, map, 50);
    std::optional<AgentAction> in_time = onlyOfKind(own.actions, ActionKind::k_fire);
    ASSERT_TRUE(in_time.has_value());
    in_time->first_projectile_id = shots.first.first_projectile_id + 1;  // after the late round
    WorldStepEvents events;
    WorldState const next =
        applyActions(before, {shots.first, *in_time}, map, &events, /*fire_held=*/true);
    EXPECT_TRUE(events.rejected_actions.empty());
    EXPECT_EQ(firesWithId(events, shots.first.first_projectile_id), 1U);
    EXPECT_EQ(firesWithId(events, in_time->first_projectile_id), 1U);
    EXPECT_NE(findRound(next, in_time->first_projectile_id), nullptr);
}

// An in-time k_fire of a chaingun is admitted only on the tick the author's
// server-side spin reaches the spin-up; the same action against an unspun chaingun is refused.
TEST(SpinGateTest, AnInTimeChaingunFireNeedsTheServerSideSpinUp) {
    GameMap const map = flatFloor();
    WorldState w0 = loneAuthor();
    w0.agents[0].live.slots.current = k_w2;
    WeaponType const w = w0.agents[0].spawn.loadout.weapons[k_w2];
    int const n = static_cast<int>(toNanos(weaponSpinup(w)) / k_physics_tick_ns);
    ASSERT_GT(n, 1);
    PlayerInputState hold = aimUp();
    hold.controls.fire_held = true;
    WorldState const held = idle(w0, map, n - 1, hold);
    ASSERT_LT(author(held).live.slots.spin_ns, weaponSpinup(w));

    PlayerInputState fire = hold;
    fire.intents.fire_pressed = true;
    Decided const d = decide(held, fire, map);
    std::optional<AgentAction> const shot = onlyOfKind(d.actions, ActionKind::k_fire);
    ASSERT_TRUE(shot.has_value()) << "the decide path fires on the spun-up tick";

    WorldStepEvents admitted;
    WorldState const next = applyActions(held, {*shot}, map, &admitted, /*fire_held=*/true);
    EXPECT_TRUE(admitted.rejected_actions.empty());
    EXPECT_EQ(firesWithId(admitted, shot->first_projectile_id), 1U);
    EXPECT_NE(findRound(next, shot->first_projectile_id), nullptr);

    WorldState unspun = held;
    unspun.agents[0].live.slots.spin_ns = 0 * ns;
    WorldStepEvents refused;
    (void)applyActions(unspun, {*shot}, map, &refused, /*fire_held=*/true);
    ASSERT_EQ(refused.rejected_actions.size(), 1U);
    EXPECT_EQ(refused.rejected_actions[0].seq, shot->seq);
    EXPECT_EQ(refused.rejected_actions[0].reason, ActionRejectReason::k_gate_closed);
    EXPECT_EQ(firesWithId(refused, shot->first_projectile_id), 0U);
}

TEST(SpinGateTest, ALateChaingunFireIsNotRefusedForSpin) {
    GameMap const map = flatFloor();
    TwoShots const shots = twoChaingunShots(map);
    WorldState before = idle(shots.w0, map, 3);
    before.agents[0].live.slots.spin_ns = 0 * ns;
    ASSERT_LT(shots.first.tick, nextTick(before.tick)) << "test setup: the fire is late";
    WorldStepEvents events;
    WorldState const next = applyActions(before, {shots.first}, map, &events);
    EXPECT_TRUE(events.rejected_actions.empty());
    EXPECT_EQ(firesWithId(events, shots.first.first_projectile_id), 1U);
    EXPECT_NE(findRound(next, shots.first.first_projectile_id), nullptr);
}

TEST(LateApplyTest, ALateFireAndAnInTimeSwitchOnOneTickBothApply) {
    GameMap const map = flatFloor();
    WorldState const w0 = loneAuthor();
    PlayerInputState fire = aimUp();
    fire.intents.fire_pressed = true;
    Decided const d = decide(w0, fire, map);
    std::optional<AgentAction> const shot = onlyOfKind(d.actions, ActionKind::k_fire);
    ASSERT_TRUE(shot.has_value());
    WorldState const before = idle(w0, map, 3);
    AgentAction sw;
    sw.kind = ActionKind::k_slot_switch;
    sw.tick = nextTick(before.tick);
    sw.seq = 20;
    sw.slot = k_w2;
    WorldStepEvents events;
    WorldState const next = applyActions(before, {*shot, sw}, map, &events);
    EXPECT_TRUE(events.rejected_actions.empty());
    EXPECT_EQ(firesWithId(events, shot->first_projectile_id), 1U);
    EXPECT_EQ(author(next).live.slots.current, k_w2);
}

TEST(LateApplyTest, ALateSpawnWithASpentIdIsRejectedWithoutAFireEvent) {
    GameMap const map = flatFloor();
    TwoShots const shots = twoChaingunShots(map);
    ASSERT_GT(shots.second_after, 0);
    WorldState const before = idle(shots.w0, map, shots.second_after + 1);
    WorldState const applied = applyActions(before, {shots.first}, map, nullptr);
    ASSERT_NE(findRound(applied, shots.first.first_projectile_id), nullptr);

    AgentAction again = shots.second;                             // late, its cooldown long over
    again.first_projectile_id = shots.first.first_projectile_id;  // already spent
    ASSERT_LT(again.tick, nextTick(applied.tick));
    WorldStepEvents events;
    (void)applyActions(applied, {again}, map, &events);
    ASSERT_EQ(events.rejected_actions.size(), 1U);
    EXPECT_EQ(events.rejected_actions[0].seq, again.seq);
    EXPECT_EQ(events.rejected_actions[0].reason, ActionRejectReason::k_bad_projectile_id);
    EXPECT_EQ(firesWithId(events, shots.first.first_projectile_id), 0U);
}

TEST(LateApplyTest, ALateFireWhoseSlotNoLongerHoldsAProjectileWeaponIsRefused) {
    GameMap const map = flatFloor();
    WorldState const w0 = loneAuthor();
    PlayerInputState fire = aimUp();
    fire.intents.fire_pressed = true;
    Decided const d = decide(w0, fire, map);
    std::optional<AgentAction> const shot = onlyOfKind(d.actions, ActionKind::k_fire);
    ASSERT_TRUE(shot.has_value());
    WorldState before = idle(w0, map, 3);
    before.agents[0].spawn.loadout.weapons[shot->slot] = WeaponType::k_sword;
    WorldStepEvents events;
    WorldState const next = applyActions(before, {*shot}, map, &events);
    ASSERT_EQ(events.rejected_actions.size(), 1U);
    EXPECT_EQ(events.rejected_actions[0].seq, shot->seq);
    EXPECT_EQ(events.rejected_actions[0].reason, ActionRejectReason::k_gate_closed);
    EXPECT_TRUE(events.fires.empty());
    EXPECT_EQ(findRound(next, shot->first_projectile_id), nullptr);
}

TEST(LateApplyTest, ALateGrappleCommitAndItsLaterInTimeCastBothApply) {
    GameMap const map = flatFloor();
    WorldState w0 = loneAuthor();
    giveArm(w0.agents[0], WeaponType::k_grapple);
    w0.agents.push_back(agentAt(k_bystander, suit::SuitType::k_heavy, 3000));
    PlayerInputState hold;
    hold.intents.throw_held = true;
    hold.controls.aim_target = pointAt(3000, 0, 900);
    PlayerInputState release;
    release.controls.aim_target = *hold.controls.aim_target;

    // The decide path: commit on the press, a tap released at once, the cast on the tick the
    // charge reaches the grapple's spin-up.
    Decided const first = decide(w0, hold, map);
    std::optional<AgentAction> const commit = onlyOfKind(first.actions, ActionKind::k_arm_commit);
    ASSERT_TRUE(commit.has_value());
    WorldState decided = first.world;
    std::optional<AgentAction> cast;
    for (std::uint64_t seq = 100; seq < 300 && !cast.has_value(); ++seq) {
        Decided const next = decide(decided, release, map, seq);
        cast = onlyOfKind(next.actions, ActionKind::k_grapple_cast);
        decided = next.world;
    }
    ASSERT_TRUE(cast.has_value()) << "test setup: the grapple never casts after a tap";
    ASSERT_GT(cast->tick, nextTick(commit->tick));

    // The commit arrives one tick late on the server; the cast arrives in time on its own tick.
    WorldState before = w0;
    while (nextTick(before.tick) <= commit->tick) before = idle(before, map, 1);
    bool commit_applied = false;
    bool cast_applied = false;
    bool any_rejected = false;
    auto const record = [&](WorldStepEvents const& events) {
        any_rejected = any_rejected || !events.rejected_actions.empty();
        for (AgentActionRecord const& r : events.actions) {
            commit_applied = commit_applied || r.action.seq == commit->seq;
            cast_applied = cast_applied || r.action.seq == cast->seq;
        }
    };
    WorldStepEvents commit_events;
    before = applyActions(before, {*commit}, map, &commit_events);
    record(commit_events);
    while (nextTick(before.tick) < cast->tick) {
        WorldStepEvents charging_events;
        before = applyActions(before, {}, map, &charging_events);
        record(charging_events);
    }
    WorldStepEvents events;
    WorldState const next = applyActions(before, {*cast}, map, &events);
    record(events);
    EXPECT_FALSE(any_rejected);
    EXPECT_TRUE(commit_applied);
    EXPECT_TRUE(cast_applied);
    EXPECT_EQ(author(next).live.grapple.phase, GrapplePhase::k_flying);
}

// --- stepWorld's debug_out ---

TEST(StepWorldDebugOutTest, CollectingDebugSamplesNeverChangesTheWorld) {
    GameMap const map = flatFloor();
    WorldState with = loneAuthor();
    with.agents.push_back(agentAt(k_bystander, suit::SuitType::k_heavy, 3000));
    WorldState without = with;
    std::vector<AgentDebugSample> samples{AgentDebugSample{999, {}}};  // replaced, not appended
    for (int t = 0; t < 120; ++t) {
        PlayerInputState in = busyInput(t, author(with), {k_w1, k_w2}, std::nullopt, false);
        in.controls.tick = nextTick(with.tick);
        WorldInput wi;
        wi.agent_inputs = {AgentInput(in), AgentInput(PlayerInputState{})};
        with = stepWorld(with, wi, map, nullptr, nullptr, &samples);
        without = stepWorld(without, wi, map, nullptr, nullptr, nullptr);
        ASSERT_EQ(serializeWorldState(with, k_everything),
                  serializeWorldState(without, k_everything))
            << "tick " << t;
        ASSERT_EQ(samples.size(), with.agents.size()) << "tick " << t;
        for (std::size_t i = 0; i < samples.size(); ++i) {
            EXPECT_EQ(samples[i].agent_id, with.agents[i].spawn.agent_id) << "tick " << t;
        }
    }
}

TEST(StepWorldDebugOutTest, ADeadAgentHasNoSample) {
    GameMap const map = flatFloor();
    WorldState w = loneAuthor();
    PlayerState doomed = agentAt(k_bystander, suit::SuitType::k_light, 3000);
    doomed.live.vitals.armor = 0;
    doomed.live.vitals.shield = 0;
    w.agents.push_back(doomed);
    std::vector<AgentDebugSample> samples;
    WorldState const next = stepWorld(w, WorldInput{}, map, nullptr, nullptr, &samples);
    ASSERT_LT(next.agents.size(), w.agents.size()) << "test setup: the agent at 0 armor died";
    ASSERT_EQ(samples.size(), next.agents.size());
    for (std::size_t i = 0; i < samples.size(); ++i) {
        EXPECT_EQ(samples[i].agent_id, next.agents[i].spawn.agent_id);
    }
}

// --- The weapon switch gate (step()'s and
// AgentSlots::cooldown_remaining's Doxygen). N is derived from the suit's slot_switch_duration. ---

std::int64_t switchTicks(suit::SuitType suit) {
    return toNanos(suit::describe(suit).slot_switch_duration) / k_physics_tick_ns;
}

TickPoint ticksAfter(TickPoint t, std::int64_t n) { return t + n * k_physics_tick_ns * ns; }

// Steps `*w` with `in` each tick until the author fires; the fire action, or nullopt after
// `max_ticks`.
std::optional<AgentAction> firstFire(WorldState* w, PlayerInputState const& in, GameMap const& map,
                                     std::int64_t max_ticks) {
    for (std::int64_t i = 0; i < max_ticks; ++i) {
        Decided const d = decide(*w, in, map);
        *w = d.world;
        if (std::optional<AgentAction> const shot = onlyOfKind(d.actions, ActionKind::k_fire)) {
            return shot;
        }
    }
    return std::nullopt;
}

PlayerInputState holdFire() {
    PlayerInputState in = aimUp();
    in.controls.fire_held = true;
    in.intents.fire_pressed = true;
    return in;
}

PlayerInputState switchTo(std::uint8_t slot, PlayerInputState in = aimUp()) {
    in.intents.select_slot = slot;
    return in;
}

// loneAuthor with an automatic weapon without spin-up (the small impaler) in k_weapon_2 instead of
// the chaingun, so the first fire after a switch is the switch gate's alone (a chaingun's spin
// restarts from 0 on a switch).
WorldState switchAuthor(suit::SuitType suit) {
    WorldState w = loneAuthor(suit);
    putInSlot(w.agents[0], InventorySlot::k_weapon_2, WeaponType::k_impaler_s);
    return w;
}

// switchAuthor with k_weapon_2 equipped instead of k_weapon_1.
WorldState switchAuthorOnTheAutomatic(suit::SuitType suit) {
    WorldState w = switchAuthor(suit);
    w.agents[0].live.slots.current = k_w2;
    return w;
}

TEST(SwitchGateTest, HeldFireAfterASwitchFirstFiresExactlyNTicksLaterForEverySuit) {
    GameMap const map = flatFloor();
    for (suit::SuitType const suit : allSuits()) {
        std::int64_t const n = switchTicks(suit);
        ASSERT_GT(n, 0);
        Decided const at_switch = decide(switchAuthor(suit), switchTo(k_w2, holdFire()), map);
        ASSERT_TRUE(onlyOfKind(at_switch.actions, ActionKind::k_slot_switch).has_value());
        EXPECT_FALSE(onlyOfKind(at_switch.actions, ActionKind::k_fire).has_value());
        TickPoint const t = at_switch.world.tick;
        WorldState w = at_switch.world;
        std::optional<AgentAction> const shot = firstFire(&w, holdFire(), map, 4 * n);
        ASSERT_TRUE(shot.has_value()) << suit::name(suit);
        EXPECT_EQ(shot->tick, ticksAfter(t, n)) << suit::name(suit);
        EXPECT_EQ(shot->slot, k_w2);
    }
}

TEST(SwitchGateTest, APressOnEveryTickOfTheWindowNeverFiresAndThePressAtNFires) {
    GameMap const map = flatFloor();
    for (suit::SuitType const suit : allSuits()) {
        std::int64_t const n = switchTicks(suit);
        PlayerInputState press = aimUp();
        press.intents.fire_pressed = true;
        Decided const at_switch =
            decide(switchAuthorOnTheAutomatic(suit), switchTo(k_w1, press), map);
        EXPECT_FALSE(onlyOfKind(at_switch.actions, ActionKind::k_fire).has_value());
        WorldState w = at_switch.world;
        for (std::int64_t k = 1; k < n; ++k) {
            Decided const d = decide(w, press, map);
            EXPECT_FALSE(onlyOfKind(d.actions, ActionKind::k_fire).has_value())
                << suit::name(suit) << " T+" << k;
            w = d.world;
        }
        Decided const at_n = decide(w, press, map);
        std::optional<AgentAction> const shot = onlyOfKind(at_n.actions, ActionKind::k_fire);
        ASSERT_TRUE(shot.has_value()) << suit::name(suit);
        EXPECT_EQ(shot->tick, ticksAfter(at_switch.world.tick, n));
        EXPECT_EQ(shot->slot, k_w1);
    }
}

// An in-time authored fire of the new slot is judged against the author's switch-gated state:
// refused on T+1..T+N-1, admitted at T+N. The fire itself is decided from the same body with the
// gate lifted, so only the gate differs.
TEST(SwitchGateTest, AnInTimeAuthoredFireInsideTheWindowIsRefusedAndAtNIsAdmitted) {
    GameMap const map = flatFloor();
    for (suit::SuitType const suit : allSuits()) {
        std::int64_t const n = switchTicks(suit);
        Decided const at_switch = decide(switchAuthor(suit), switchTo(k_w2), map);
        for (std::int64_t k = 0; k < n; ++k) {
            WorldState const w = idle(at_switch.world, map, static_cast<int>(k));
            WorldState ungated = w;
            ungated.agents[0].live.slots.cooldown_remaining[k_w2] = 0 * ns;
            Judged const j = judgedFrom(ungated, holdFire(), map);
            std::optional<AgentAction> const shot = onlyOfKind(j.actions, ActionKind::k_fire);
            ASSERT_TRUE(shot.has_value()) << suit::name(suit) << " k " << k;
            ASSERT_EQ(shot->tick, ticksAfter(at_switch.world.tick, k + 1));
            std::optional<ActionRejectReason> const verdict = judgeOne(author(w), j, *shot, map);
            if (k + 1 < n) {
                EXPECT_EQ(verdict, ActionRejectReason::k_gate_closed)
                    << suit::name(suit) << " T+" << (k + 1);
            } else {
                EXPECT_EQ(verdict, std::nullopt) << suit::name(suit) << " T+N";
            }
        }
    }
}

// The gate runs on the destination's slotSwitchDuration. A
// pistol on the side-arm carrier (k_weapon_1) and a small weapon on the small carrier
// (k_weapon_2); a switch to either with fire held first fires on the first tick at or after
// switched_at + slotSwitchDuration(suit, weapons, destination), the side arm strictly sooner.
WorldState sideArmAndSmallAuthor(suit::SuitType suit, std::uint8_t current) {
    PlayerState a = agentAt(k_author, suit, 0);
    putInSlot(a, InventorySlot::k_weapon_1, WeaponType::k_pistol);
    putInSlot(a, InventorySlot::k_weapon_2, WeaponType::k_impaler_s);
    a.live.slots.current = current;
    WorldState w;
    w.agents.push_back(a);
    return w;
}

std::int64_t ticksCovering(NanosecondI64 d) {
    return (toNanos(d) + k_physics_tick_ns - 1) / k_physics_tick_ns;
}

TEST(SwitchGateTest, ASwitchToTheSideArmOrASmallWeaponFirstFiresAtItsOwnSlotSwitchDuration) {
    GameMap const map = flatFloor();
    for (suit::SuitType const suit : allSuits()) {
        std::int64_t fire_ticks[2] = {0, 0};
        for (std::uint8_t const to : {k_w1, k_w2}) {
            std::uint8_t const from = to == k_w1 ? k_w2 : k_w1;
            WorldState const w0 = sideArmAndSmallAuthor(suit, from);
            SlotWeapons const& weapons = w0.agents[0].spawn.loadout.weapons;
            ASSERT_EQ(carrierClass(suit, weapons, InventorySlot::k_weapon_1),
                      weapon::WeaponCategoryType::k_side_arm);
            ASSERT_EQ(carrierClass(suit, weapons, InventorySlot::k_weapon_2),
                      weapon::WeaponCategoryType::k_small);
            std::int64_t const n =
                ticksCovering(slotSwitchDuration(suit, weapons, static_cast<InventorySlot>(to)));
            ASSERT_GT(n, 0);
            Decided const at_switch = decide(w0, switchTo(to, holdFire()), map);
            ASSERT_TRUE(onlyOfKind(at_switch.actions, ActionKind::k_slot_switch).has_value());
            EXPECT_FALSE(onlyOfKind(at_switch.actions, ActionKind::k_fire).has_value());
            WorldState w = at_switch.world;
            std::optional<AgentAction> const shot = firstFire(&w, holdFire(), map, 4 * n);
            ASSERT_TRUE(shot.has_value()) << suit::name(suit) << " to " << int{to};
            EXPECT_EQ(shot->tick, ticksAfter(at_switch.world.tick, n))
                << suit::name(suit) << " to " << int{to};
            EXPECT_EQ(shot->slot, to);
            fire_ticks[to == k_w1 ? 0 : 1] = n;
        }
        EXPECT_LT(fire_ticks[0], fire_ticks[1]) << suit::name(suit);
        EXPECT_EQ(fire_ticks[1], switchTicks(suit)) << suit::name(suit);
    }
}

// The occupied arm slot's draw is k_robot_arm_draw_duration. A switch from
// the small weapon to an arm-slot railgun or an arm-slot pistol with fire held first fires on the
// first tick at or after switched_at + k_robot_arm_draw_duration, every suit.
WorldState armSlotAuthor(suit::SuitType suit, WeaponType arm_weapon) {
    WorldState w = sideArmAndSmallAuthor(suit, k_w2);
    w.agents[0].live.arm.item = ArmItem::k_weapon;
    putInSlot(w.agents[0], InventorySlot::k_arm, arm_weapon);
    return w;
}

TEST(SwitchGateTest, ASwitchToTheArmSlotFirstFiresAtTheArmSlotDraw) {
    GameMap const map = flatFloor();
    std::int64_t const n = ticksCovering(k_robot_arm_draw_duration);
    for (suit::SuitType const suit : allSuits()) {
        for (WeaponType const arm_weapon : {WeaponType::k_railgun, WeaponType::k_disc_launcher_s}) {
            WorldState const w0 = armSlotAuthor(suit, arm_weapon);
            ASSERT_EQ(
                slotSwitchDuration(suit, w0.agents[0].spawn.loadout.weapons, InventorySlot::k_arm),
                k_robot_arm_draw_duration);
            Decided const at_switch = decide(w0, switchTo(k_arm_slot, holdFire()), map);
            ASSERT_TRUE(onlyOfKind(at_switch.actions, ActionKind::k_slot_switch).has_value());
            EXPECT_FALSE(onlyOfKind(at_switch.actions, ActionKind::k_fire).has_value());
            WorldState w = at_switch.world;
            std::optional<AgentAction> const shot = firstFire(&w, holdFire(), map, 4 * n);
            ASSERT_TRUE(shot.has_value()) << suit::name(suit) << " " << int(arm_weapon);
            EXPECT_EQ(shot->tick, ticksAfter(at_switch.world.tick, n))
                << suit::name(suit) << " " << int(arm_weapon);
            EXPECT_EQ(shot->slot, k_arm_slot);
        }
    }
}

// The in-time authored k_fire of the arm slot is gated the same way: refused before the draw ends,
// admitted on the tick it does.
TEST(SwitchGateTest, AnInTimeAuthoredArmSlotFireIsRefusedDuringTheDrawAndAdmittedAtItsEnd) {
    GameMap const map = flatFloor();
    std::int64_t const n = ticksCovering(k_robot_arm_draw_duration);
    suit::SuitType const suit = suit::SuitType::k_light;
    Decided const at_switch =
        decide(armSlotAuthor(suit, WeaponType::k_railgun), switchTo(k_arm_slot), map);
    for (std::int64_t const k : {std::int64_t{0}, n / 2, n - 2, n - 1}) {
        WorldState const w = idle(at_switch.world, map, static_cast<int>(k));
        WorldState ungated = w;
        ungated.agents[0].live.slots.cooldown_remaining[k_arm_slot] = 0 * ns;
        Judged const j = judgedFrom(ungated, holdFire(), map);
        std::optional<AgentAction> const shot = onlyOfKind(j.actions, ActionKind::k_fire);
        ASSERT_TRUE(shot.has_value()) << "k " << k;
        ASSERT_EQ(shot->tick, ticksAfter(at_switch.world.tick, k + 1));
        std::optional<ActionRejectReason> const verdict = judgeOne(author(w), j, *shot, map);
        if (k + 1 < n) {
            EXPECT_EQ(verdict, ActionRejectReason::k_gate_closed) << "T+" << (k + 1);
        } else {
            EXPECT_EQ(verdict, std::nullopt) << "T+N";
        }
    }
}

TEST(SwitchGateTest, ALargerRemainingFireCooldownKeepsGoverning) {
    GameMap const map = flatFloor();
    for (suit::SuitType const suit : allSuits()) {
        std::int64_t const n = switchTicks(suit);
        WorldState w0 = switchAuthor(suit);
        w0.agents[0].live.slots.cooldown_remaining[k_w2] =
            suit::describe(suit).slot_switch_duration * 4;
        Decided const at_switch = decide(w0, switchTo(k_w2, holdFire()), map);
        WorldState w = at_switch.world;
        std::optional<AgentAction> const shot = firstFire(&w, holdFire(), map, 10 * n);
        ASSERT_TRUE(shot.has_value()) << suit::name(suit);
        EXPECT_GT(shot->tick, ticksAfter(at_switch.world.tick, n)) << suit::name(suit);
    }
}

// A late authored switch stamped at T and applied at T_now = T + L gates to T + N, and never
// before the first tick after it was applied.
TEST(SwitchGateTest, ALateAuthoredSwitchGatesFromItsOwnTick) {
    GameMap const map = flatFloor();
    for (suit::SuitType const suit : allSuits()) {
        std::int64_t const n = switchTicks(suit);
        for (int const lag : {1, static_cast<int>(n / 2), k_action_late_window_ticks - 1}) {
            WorldState const w0 = switchAuthor(suit);
            Decided const d = decide(w0, switchTo(k_w2), map);
            std::optional<AgentAction> const sw = onlyOfKind(d.actions, ActionKind::k_slot_switch);
            ASSERT_TRUE(sw.has_value());
            WorldStepEvents events;
            WorldState w = applyActions(idle(w0, map, lag), {*sw}, map, &events);
            ASSERT_TRUE(events.rejected_actions.empty()) << "lag " << lag;
            TickPoint const applied_at = w.tick;
            ASSERT_EQ(applied_at, ticksAfter(sw->tick, lag));
            std::optional<AgentAction> const shot = firstFire(&w, holdFire(), map, 4 * n);
            ASSERT_TRUE(shot.has_value()) << suit::name(suit) << " lag " << lag;
            TickPoint const gate_opens = ticksAfter(sw->tick, n);
            TickPoint const first_decidable = ticksAfter(applied_at, 1);
            EXPECT_EQ(shot->tick, std::max(gate_opens, first_decidable))
                << suit::name(suit) << " lag " << lag;
        }
    }
}

TEST(SwitchGateTest, AMeleeSwingOnTheTickAfterASwitchCommits) {
    GameMap const map = flatFloor();
    PlayerInputState melee = aimUp();
    melee.intents.melee_pressed = true;
    for (suit::SuitType const suit : allSuits()) {
        Decided const baseline = decide(switchAuthor(suit), melee, map);
        ASSERT_TRUE(onlyOfKind(baseline.actions, ActionKind::k_melee_swing).has_value());
        Decided const at_switch = decide(switchAuthor(suit), switchTo(k_w2), map);
        Decided const next = decide(at_switch.world, melee, map);
        EXPECT_TRUE(onlyOfKind(next.actions, ActionKind::k_melee_swing).has_value())
            << suit::name(suit);
    }
}

TEST(SwitchGateTest, AnArmCommitOnTheTickAfterASwitchIsUnaffected) {
    GameMap const map = flatFloor();
    PlayerInputState hold = aimUp();
    hold.intents.throw_held = true;
    for (suit::SuitType const suit : allSuits()) {
        Decided const baseline = decide(switchAuthor(suit), hold, map);
        ASSERT_TRUE(onlyOfKind(baseline.actions, ActionKind::k_arm_commit).has_value());
        Decided const at_switch = decide(switchAuthor(suit), switchTo(k_w2), map);
        Decided const next = decide(at_switch.world, hold, map);
        EXPECT_TRUE(onlyOfKind(next.actions, ActionKind::k_arm_commit).has_value())
            << suit::name(suit);
    }
}

TEST(SwitchGateTest, WithoutASwitchTheEquippedWeaponFiresOnTheFirstTick) {
    GameMap const map = flatFloor();
    for (suit::SuitType const suit : allSuits()) {
        WorldState const w0 = switchAuthorOnTheAutomatic(suit);
        ASSERT_FALSE(author(w0).live.slots.switched_at.has_value());
        Decided const d = decide(w0, holdFire(), map);
        std::optional<AgentAction> const shot = onlyOfKind(d.actions, ActionKind::k_fire);
        ASSERT_TRUE(shot.has_value()) << suit::name(suit);
        EXPECT_EQ(shot->tick, nextTick(w0.tick));
    }
}

// A -> B -> A inside one window: A waits a full N from the second switch, not more.
TEST(SwitchGateTest, SwitchingAwayAndBackInsideTheWindowWaitsNFromTheSecondSwitch) {
    GameMap const map = flatFloor();
    for (suit::SuitType const suit : allSuits()) {
        std::int64_t const n = switchTicks(suit);
        Decided const away =
            decide(switchAuthorOnTheAutomatic(suit), switchTo(k_w1, holdFire()), map);
        Decided const back = decide(away.world, switchTo(k_w2, holdFire()), map);
        ASSERT_EQ(author(back.world).live.slots.current, k_w2);
        EXPECT_FALSE(onlyOfKind(back.actions, ActionKind::k_fire).has_value());
        WorldState w = back.world;
        std::optional<AgentAction> const shot = firstFire(&w, holdFire(), map, 4 * n);
        ASSERT_TRUE(shot.has_value()) << suit::name(suit);
        EXPECT_EQ(shot->tick, ticksAfter(back.world.tick, n)) << suit::name(suit);
    }
}

// A late authored A->B and an in-time B->A applied on one tick leave A current, stamp that tick
// and gate A for a full N from it.
TEST(SwitchGateTest, ALateSwitchAwayAndAnInTimeSwitchBackOnOneTickGateTheSlotFromThatTick) {
    GameMap const map = flatFloor();
    PlayerInputState press = aimUp();
    press.intents.fire_pressed = true;
    for (suit::SuitType const suit : allSuits()) {
        std::int64_t const n = switchTicks(suit);
        WorldState const w0 = switchAuthor(suit);
        ASSERT_EQ(author(w0).live.slots.current, k_w1);
        Decided const d = decide(w0, switchTo(k_w2), map);
        std::optional<AgentAction> const away = onlyOfKind(d.actions, ActionKind::k_slot_switch);
        ASSERT_TRUE(away.has_value());
        WorldState const before = idle(w0, map, 3);
        AgentAction back;
        back.kind = ActionKind::k_slot_switch;
        back.tick = nextTick(before.tick);
        back.seq = away->seq + 1;
        back.slot = k_w1;
        WorldStepEvents events;
        WorldState w = applyActions(before, {*away, back}, map, &events);
        ASSERT_TRUE(events.rejected_actions.empty()) << suit::name(suit);
        ASSERT_EQ(author(w).live.slots.current, k_w1);
        ASSERT_TRUE(author(w).live.slots.switched_at.has_value());
        EXPECT_EQ(*author(w).live.slots.switched_at, w.tick) << suit::name(suit);
        std::optional<AgentAction> const shot = firstFire(&w, press, map, 4 * n);
        ASSERT_TRUE(shot.has_value()) << suit::name(suit);
        EXPECT_EQ(shot->tick, ticksAfter(back.tick, n)) << suit::name(suit);
        EXPECT_EQ(shot->slot, k_w1);
    }
}

// --- Smoke: the switch gate and the firing positions through stepWorld ---

// The first slot of `suit`'s default loadout whose occupant is of `category`.
std::optional<InventorySlot> defaultSlotOf(suit::SuitType suit,
                                           weapon::WeaponCategoryType category) {
    Loadout const loadout = defaultLoadout(suit);
    for (std::size_t i = 0; i < k_inventory_slot_count; ++i) {
        if (weapon::category(loadout.weapons[i]) == category) return static_cast<InventorySlot>(i);
    }
    return std::nullopt;
}

PlayerState defaultLoadoutAgent(std::uint64_t id, suit::SuitType suit, std::int64_t x_mm) {
    PlayerState p = agentAt(id, suit, x_mm);
    Loadout const loadout = defaultLoadout(suit);
    for (std::size_t i = 0; i < k_inventory_slot_count; ++i) {
        putInSlot(p, static_cast<InventorySlot>(i), loadout.weapons[i]);
    }
    return p;
}

std::optional<AgentAction> fireOf(WorldStepEvents const& events, std::uint64_t id) {
    for (AgentActionRecord const& r : events.actions) {
        if (r.agent_id == id && r.action.kind == ActionKind::k_fire) return r.action;
    }
    return std::nullopt;
}

void expectOriginAt(Vec3Point<ExactLength> const& origin, Vec3<Length> const& expected) {
    Length const one_mm = 1.0 * mm;
    EXPECT_QUANTITY_NEAR(expected.x, Length{origin.x}, one_mm);
    EXPECT_QUANTITY_NEAR(expected.y, Length{origin.y}, one_mm);
    EXPECT_QUANTITY_NEAR(expected.z, Length{origin.z}, one_mm);
}

TEST(SwitchGateSmokeTest, AHeavysLargeWeaponFiresNTicksAfterTheSwitchFromTheLeftShoulder) {
    GameMap const map = flatFloor();
    std::optional<InventorySlot> const large =
        defaultSlotOf(suit::SuitType::k_heavy, weapon::WeaponCategoryType::k_large);
    std::optional<InventorySlot> const sidearm =
        defaultSlotOf(suit::SuitType::k_light, weapon::WeaponCategoryType::k_side_arm);
    ASSERT_TRUE(large.has_value());
    ASSERT_TRUE(sidearm.has_value());

    PlayerState heavy = defaultLoadoutAgent(k_author, suit::SuitType::k_heavy, 0);
    heavy.live.slots.current = k_melee_slot;
    PlayerState light = defaultLoadoutAgent(k_bystander, suit::SuitType::k_light, 0);
    light.live.body.position = pointAt(6000, 0, 0);
    light.live.body.prev_position = light.live.body.position;
    light.live.slots.current = static_cast<std::uint8_t>(*sidearm);
    WorldState w;
    w.agents = {heavy, light};

    // Both on the default slice line (the x axis), the light ahead of the heavy. Level aim along
    // +x at a far point, so the aim direction is +x to well below a micrometre.
    PlayerInputState heavy_in;
    heavy_in.controls.aim_target = pointAt(100'000'000, 0, 2000);
    heavy_in.controls.fire_held = true;
    heavy_in.intents.fire_pressed = true;
    PlayerInputState light_in = heavy_in;
    light_in.controls.aim_target = pointAt(100'000'000, 0, 2000);
    Vec3<double> const aim{1.0, 0.0, 0.0};

    PlayerInputState heavy_switch = heavy_in;
    heavy_switch.intents.select_slot = static_cast<std::uint8_t>(*large);
    std::int64_t const n = ticksCovering(k_robot_arm_draw_duration);
    TickPoint const switch_tick = nextTick(w.tick);
    std::optional<AgentAction> heavy_shot;
    std::optional<AgentAction> light_shot;
    PlayerState heavy_before;
    PlayerState light_before;
    for (std::int64_t t = 0; t <= 2 * n && !heavy_shot.has_value(); ++t) {
        PlayerInputState h = t == 0 ? heavy_switch : heavy_in;
        PlayerInputState l = light_in;
        h.controls.tick = nextTick(w.tick);
        l.controls.tick = h.controls.tick;
        WorldInput wi;
        wi.agent_inputs = {AgentInput(h), AgentInput(l)};
        PlayerState const heavy_now = *findAgent(w, k_author);
        PlayerState const light_now = *findAgent(w, k_bystander);
        WorldStepEvents events;
        w = stepWorld(w, wi, map, nullptr, &events);
        heavy_shot = fireOf(events, k_author);
        if (heavy_shot) heavy_before = heavy_now;
        if (!light_shot) {
            light_shot = fireOf(events, k_bystander);
            if (light_shot) light_before = light_now;
        }
    }

    ASSERT_TRUE(heavy_shot.has_value());
    EXPECT_EQ(heavy_shot->tick, ticksAfter(switch_tick, n));
    EXPECT_EQ(heavy_shot->slot, static_cast<std::uint8_t>(*large));
    ASSERT_EQ(heavy_before.live.slots.current, static_cast<std::uint8_t>(*large));
    expectOriginAt(
        heavy_shot->basis.origin,
        muzzlePoint(heavy_before, WeaponAim{aim, toLength(*heavy_in.controls.aim_target)},
                    heavy_shot->first_projectile_id & 0xFFFF'FFFFULL));
    expectOriginAt(
        heavy_shot->basis.origin,
        heldGunMuzzleAnchor(heavy_before, aim,
                            heavy_before.spawn.loadout.weapons[static_cast<std::size_t>(*large)],
                            holdClassForSlot(heavy_before.spawn.suit_type, *large,
                                             heavy_before.spawn.loadout.weapons))
            .muzzle_anchor);

    ASSERT_TRUE(light_shot.has_value());
    auto const light_slot = static_cast<InventorySlot>(light_before.live.slots.current);
    expectOriginAt(
        light_shot->basis.origin,
        heldGunMuzzleAnchor(light_before, aim,
                            light_before.spawn.loadout.weapons[light_before.live.slots.current],
                            holdClassForSlot(light_before.spawn.suit_type, light_slot,
                                             light_before.spawn.loadout.weapons))
            .muzzle_anchor);
}

// A heavy's mortar shot whose laser rests on the floor is decided
// toward ballisticAimTarget (world_state.hpp); replayed as an authored k_fire from the same prior
// state it passes checkAuthoredActions and spawns the identical round.
TEST(CheckAuthoredActionsTest, ABallisticallyLiftedMortarShotAppliesExactlyAsDecided) {
    GameMap const map = flatFloor();
    PlayerState a = agentAt(k_author, suit::SuitType::k_heavy, -6000);
    putInSlot(a, InventorySlot::k_weapon_4, WeaponType::k_mortar);
    a.live.slots.current = static_cast<std::uint8_t>(InventorySlot::k_weapon_4);
    a.live.look.laser_warmup_ns = k_laser_warmup_ns;
    a.live.look.guided = true;
    WorldState w;
    w.rules.constraint = freeHeading();
    w.agents.push_back(a);

    // The view meets the floor 8 m ahead; the plain aim point is that floor point.
    double const eye_z = eyePoint(a).z.numerical_value_in(mm);
    PlayerInputState fire;
    fire.controls.view_pitch = pitchToQuantum(-std::atan2(eye_z, 8000.0));
    fire.controls.aim_target = pointAt(2000, 0, 0);
    fire.intents.fire_pressed = true;
    fire.controls.fire_held = true;

    Decided const d = decide(w, fire, map);
    std::optional<AgentAction> const shot = onlyOfKind(d.actions, ActionKind::k_fire);
    ASSERT_TRUE(shot.has_value());
    ASSERT_FALSE(samePoint(shot->basis.aim_target, *fire.controls.aim_target))
        << "the decided shot was not lifted";

    PlayerControls controls = fire.controls;
    controls.tick = nextTick(w.tick);
    std::vector<AuthoredJudgement> const verdicts =
        checkAuthoredActions(author(w), controls, std::vector<AgentAction>{*shot}, map,
                             freeHeading(), w.deployables, w.rubber_patches);
    ASSERT_EQ(verdicts.size(), 1U);
    EXPECT_EQ(verdicts[0].reason, std::nullopt);
    EXPECT_FALSE(verdicts[0].rebased);

    WorldInput wi;
    wi.agent_inputs.push_back(AgentInput(controls, d.actions));
    WorldStepEvents applied_events;
    WorldState const applied = stepWorld(w, wi, map, nullptr, &applied_events);
    EXPECT_TRUE(applied_events.rejected_actions.empty());
    ASSERT_EQ(applied_events.fires.size(), d.events.fires.size());
    for (std::size_t i = 0; i < d.events.fires.size(); ++i) {
        EXPECT_TRUE(sameFire(d.events.fires[i], applied_events.fires[i])) << "fire " << i;
    }
    ProjectileState const* decided_round = findRound(d.world, shot->first_projectile_id);
    ProjectileState const* applied_round = findRound(applied, shot->first_projectile_id);
    ASSERT_NE(decided_round, nullptr);
    ASSERT_NE(applied_round, nullptr);
    EXPECT_TRUE(samePoint(decided_round->live.position, applied_round->live.position));
    EXPECT_TRUE(sameVelocity(decided_round->live.velocity, applied_round->live.velocity));
}

// ---- boom blaster: the energy gate and the catch-up sweep on the authored path -----------

// A heavy at `author_x_mm` holding the boom blaster on its large carrier, energy at half its pool,
// and a light bystander at `bystander_x_mm`, both on the x axis.
WorldState boomWorld(std::int64_t author_x_mm, std::int64_t bystander_x_mm) {
    PlayerState a = agentAt(k_author, suit::SuitType::k_heavy, author_x_mm);
    a.live.vitals.energy = suit::describe(suit::SuitType::k_heavy).energy / 2;
    for (auto i = 1U; i <= 4U; ++i) {
        auto weapons = a.spawn.loadout.weapons;
        weapons[i] = WeaponType::k_boom_blaster;
        if (holdClassForSlot(suit::SuitType::k_heavy, static_cast<InventorySlot>(i), weapons) ==
            HoldClass::k_large) {
            putInSlot(a, static_cast<InventorySlot>(i), WeaponType::k_boom_blaster);
            a.live.slots.current = static_cast<std::uint8_t>(i);
            break;
        }
    }
    EXPECT_EQ(a.spawn.loadout.weapons[a.live.slots.current], WeaponType::k_boom_blaster);
    WorldState w;
    w.rules.constraint = freeHeading();
    w.agents.push_back(a);
    w.agents.push_back(agentAt(k_bystander, suit::SuitType::k_light, bystander_x_mm));
    return w;
}

PlayerControls idleControls(WorldState const& prev) {
    PlayerControls c;
    c.tick = nextTick(prev.tick);
    return c;
}

// One tick with the author on `author_in` and every other agent idle.
WorldState stepAll(WorldState const& prev, AgentInput const& author_in, GameMap const& map,
                   WorldStepEvents* events = nullptr) {
    WorldInput wi;
    for (PlayerState const& a : prev.agents) {
        PlayerInputState idle_in;
        idle_in.controls.tick = nextTick(prev.tick);
        wi.agent_inputs.push_back(a.spawn.agent_id == k_author ? author_in : AgentInput(idle_in));
    }
    return stepWorld(prev, wi, map, nullptr, events);
}

WorldState idleAll(WorldState w, GameMap const& map, int ticks) {
    for (int i = 0; i < ticks; ++i) w = stepAll(w, AgentInput(idleControls(w), {}), map);
    return w;
}

// The boom blaster shot the decide path produces from `w`, aimed level along +x.
AgentAction decidedBoomShot(WorldState const& w, GameMap const& map) {
    PlayerInputState in;
    in.controls.tick = nextTick(w.tick);
    in.controls.aim_target =
        pointAt(toMillimeters(w.agents[0].live.body.position.x) + 50'000, 0, 1500);
    in.controls.fire_held = true;
    in.intents.fire_pressed = true;
    WorldStepEvents events;
    stepAll(w, AgentInput(in), map, &events);
    for (AgentActionRecord const& r : events.actions) {
        if (r.agent_id == k_author && r.action.kind == ActionKind::k_fire) {
            AgentAction a = r.action;
            a.seq = 1;
            return a;
        }
    }
    ADD_FAILURE() << "the decide path did not fire the boom blaster";
    return {};
}

int boomFires(WorldStepEvents const& events) {
    int n = 0;
    for (FireEvent const& f : events.fires) n += f.weapon == WeaponType::k_boom_blaster ? 1 : 0;
    return n;
}

// Applies `shot` on `before` once with energy one short of the cost (refused, gate closed) and
// once as is (applied, paying the cost once against an idle control).
void expectEnergyGated(WorldState const& before, AgentAction const& shot, GameMap const& map) {
    std::int32_t const cost = weapon::fireEnergyCost(WeaponType::k_boom_blaster);
    ASSERT_GT(cost, 0);
    WorldState short_of = before;
    short_of.agents[0].live.vitals.energy = cost - 1;
    WorldStepEvents refused;
    stepAll(short_of, AgentInput(idleControls(short_of), {shot}), map, &refused);
    ASSERT_EQ(refused.rejected_actions.size(), 1U);
    EXPECT_EQ(refused.rejected_actions[0].reason, ActionRejectReason::k_gate_closed);
    EXPECT_EQ(boomFires(refused), 0);

    WorldStepEvents applied;
    WorldState const fired =
        stepAll(before, AgentInput(idleControls(before), {shot}), map, &applied);
    WorldState const control = stepAll(before, AgentInput(idleControls(before), {}), map);
    EXPECT_TRUE(applied.rejected_actions.empty());
    EXPECT_EQ(boomFires(applied),
              static_cast<int>(weapon::describe(WeaponType::k_boom_blaster).firing.pellets));
    EXPECT_EQ(author(control).live.vitals.energy - author(fired).live.vitals.energy, cost);
}

TEST(BoomBlasterEnergyGateTest, AnInTimeAuthoredShotNeedsItsEnergyCostAndPaysItOnce) {
    GameMap const map = flatFloor();
    WorldState const w0 = boomWorld(0, 5'000);
    expectEnergyGated(w0, decidedBoomShot(w0, map), map);
}

TEST(BoomBlasterEnergyGateTest, ALateAuthoredShotNeedsItsEnergyCostAndPaysItOnce) {
    GameMap const map = flatFloor();
    WorldState const w0 = boomWorld(0, 5'000);
    AgentAction const shot = decidedBoomShot(w0, map);
    expectEnergyGated(idleAll(w0, map, 3), shot, map);
}

Vec3<double> launchDir(ProjectileState const& p, AgentAction const& a) {
    return normalized(Vec3<double>{
        static_cast<double>(
            (p.live.velocity.x - a.basis.shooter_velocity.x).numerical_value_in(mm / s)),
        static_cast<double>(
            (p.live.velocity.y - a.basis.shooter_velocity.y).numerical_value_in(mm / s)),
        static_cast<double>(
            (p.live.velocity.z - a.basis.shooter_velocity.z).numerical_value_in(mm / s))});
}

// Every part of `shot` leaves along normalize(f + right_mix * right + up_mix * up) of its pattern
// row, f the centre part's direction, with the documented basis (or its near-vertical fallback).
void expectPelletRule(PlayerState const& who, AgentAction const& shot, bool expect_vertical) {
    std::size_t const n = weapon::describe(WeaponType::k_boom_blaster).firing.pellets;
    Vec3<double> const f = launchDir(spawnFromBasis(who, shot, 0), shot);
    ASSERT_EQ(std::abs(f.z) > 0.999, expect_vertical) << "f.z " << f.z;
    Vec3<double> right{1.0, 0.0, 0.0};
    Vec3<double> up{0.0, 1.0, 0.0};
    if (std::abs(f.z) <= 0.999) {
        right = normalized(cross(f, Vec3<double>{0.0, 0.0, 1.0}));
        up = cross(right, f);
    }
    double const speed = static_cast<double>(
        weapon::describe(WeaponType::k_boom_blaster).launch_speed.numerical_value_in(mm / s));
    double const tolerance = 2.0 * std::asin(std::sqrt(3.0) / 2.0 / speed);
    for (std::size_t k = 0; k < n; ++k) {
        ShotgunPelletMix const m = pelletMix(WeaponType::k_boom_blaster, k);
        Vec3<double> const expected = normalized(f + right * m.right_mix + up * m.up_mix);
        Vec3<double> const got = launchDir(spawnFromBasis(who, shot, k), shot);
        EXPECT_NEAR(std::acos(std::min(1.0, dot(expected, got))), 0.0, tolerance) << k;
    }
}

TEST(BoomBlasterPelletRuleTest, PartsLeaveAlongTheCentreTurnedByTheirPatternRow) {
    GameMap const map = flatFloor();
    WorldState const w0 = boomWorld(0, 5'000);
    expectPelletRule(author(w0), decidedBoomShot(w0, map), false);
}

TEST(BoomBlasterPelletRuleTest, AStraightDownCentreUsesTheFixedBasis) {
    GameMap const map = flatFloor();
    WorldState const w0 = boomWorld(0, 5'000);
    AgentAction shot = decidedBoomShot(w0, map);
    shot.basis.aim_target = Vec3Point<ExactLength>{shot.basis.origin.x, shot.basis.origin.y,
                                                   shot.basis.origin.z - 50'000 * mm};
    shot.basis.pitch = static_cast<std::int16_t>(-k_pitch_quarter_turn_units);  // straight down
    expectPelletRule(author(w0), shot, true);
}

// A shot applied 10 ticks after it was authored: its parts flew past a bystander 3 m ahead
// during the catch-up (still inside the map, no bounce), and the catch-up sweep still pushes it
// on the apply tick.
TEST(BoomBlasterCatchUpTest, ALateShotPushesAnAgentOnItsCaughtUpPath) {
    GameMap const map = flatFloor();
    auto const half = static_cast<std::int64_t>(map.width_m * 1000.0 / 2.0);
    std::int64_t const start = -half + 1'000;  // the map's -x end: room for the whole catch-up
    WorldState const w0 = boomWorld(start, start + 3'000);
    AgentAction const shot = decidedBoomShot(w0, map);
    ASSERT_LE(10, k_action_late_window_ticks);
    WorldState const before = idleAll(w0, map, 10);

    WorldStepEvents events;
    WorldState const late = stepAll(before, AgentInput(idleControls(before), {shot}), map, &events);
    WorldState const control = stepAll(before, AgentInput(idleControls(before), {}), map);
    ASSERT_TRUE(events.rejected_actions.empty());
    PlayerState const* pushed = findAgent(late, k_bystander);
    PlayerState const* still = findAgent(control, k_bystander);
    ASSERT_NE(pushed, nullptr);
    ASSERT_NE(still, nullptr);
    EXPECT_GT(pushed->live.body.velocity.x, still->live.body.velocity.x);
    bool recorded = false;
    for (ProjectileState const& p : late.projectiles) {
        for (std::size_t i = 0; i < p.live.shockwave_hits.agent_count; ++i) {
            recorded = recorded || p.live.shockwave_hits.agents[i] == k_bystander;
        }
    }
    EXPECT_TRUE(recorded);
    for (ProjectileState const& p : late.projectiles) {
        EXPECT_FALSE(p.live.left_map_at.has_value()) << "setup: the parts stay inside the map";
    }
}

// ---- boom jump: a late shot at the floor beside the feet lifts its shooter like an in-time one

// The decide path's boom blaster shot from `w` aimed at `target`.
AgentAction decidedBoomShotAt(WorldState const& w, GameMap const& map,
                              Vec3Point<ExactLength> const& target) {
    PlayerInputState in;
    in.controls.tick = nextTick(w.tick);
    in.controls.aim_target = target;
    in.controls.fire_held = true;
    in.intents.fire_pressed = true;
    WorldStepEvents events;
    stepAll(w, AgentInput(in), map, &events);
    for (AgentActionRecord const& r : events.actions) {
        if (r.agent_id == k_author && r.action.kind == ActionKind::k_fire) {
            AgentAction a = r.action;
            a.seq = 1;
            return a;
        }
    }
    ADD_FAILURE() << "the decide path did not fire the boom blaster";
    return {};
}

// The shot aimed about 85 degrees down from its own muzzle at the floor (z = 0) ahead of the feet,
// the aim point derived from the decided shot's origin (refined once, as the muzzle follows the
// aim).
AgentAction boomJumpShot(WorldState const& w, GameMap const& map) {
    double const k_tan85 = std::tan(85.0 * std::numbers::pi / 180.0);
    AgentAction shot = decidedBoomShot(w, map);
    for (int i = 0; i < 2; ++i) {
        double const h = static_cast<double>(toMillimeters(shot.basis.origin.z));
        Vec3Point<ExactLength> const target =
            pointAt(toMillimeters(shot.basis.origin.x) + std::llround(h / k_tan85),
                    toMillimeters(shot.basis.origin.y), 0);
        shot = decidedBoomShotAt(w, map, target);
    }
    return shot;
}

struct BoomRun {
    Speed author_vz;
    ExactSpeed author_peak_vz_from_apply_tick;
    std::set<std::uint64_t> parts_listing_author;
};

// Applies `shot` `lag` ticks after its tick and steps on to 10 ticks after it, recording every
// part whose hit list held the author on any of those ticks.
BoomRun runShot(WorldState const& w0, AgentAction const& shot, int lag, GameMap const& map) {
    constexpr int k_after = 10;
    WorldState w = idleAll(w0, map, lag);
    WorldStepEvents events;
    w = stepAll(w, AgentInput(idleControls(w), {shot}), map, &events);
    EXPECT_TRUE(events.rejected_actions.empty()) << "lag " << lag;
    BoomRun run;
    run.author_peak_vz_from_apply_tick = author(w).live.body.velocity.z;
    auto record = [&](WorldState const& s) {
        run.author_peak_vz_from_apply_tick =
            std::max(run.author_peak_vz_from_apply_tick, author(s).live.body.velocity.z);
        for (ProjectileState const& p : s.projectiles) {
            for (std::size_t i = 0; i < p.live.shockwave_hits.agent_count; ++i) {
                if (p.live.shockwave_hits.agents[i] == k_author)
                    run.parts_listing_author.insert(p.spawn.id);
            }
        }
    };
    record(w);
    for (int t = lag; t < k_after; ++t) {
        w = idleAll(w, map, 1);
        record(w);
    }
    run.author_vz = author(w).live.body.velocity.z;
    return run;
}

// The z velocity the shot's recoil alone gives a shooter at rest: `recoil_impulse / suit mass`
// against the centre part's launch direction (stepWorld's shockwave \detail), in mm/s.
double recoilAloneVzMmS(PlayerState const& who, AgentAction const& shot) {
    Vec3<double> const dir = launchDir(spawnFromBasis(who, shot, 0), shot);
    double const per_mass = extension<weapon::Shockwave>(WeaponType::k_boom_blaster)
                                ->recoil_impulse.numerical_value_in(kg * mm / s) /
                            suit::describe(who.spawn.suit_type).mass.numerical_value_in(kg);
    return -dir.z * per_mass;
}

// The lift exceeds what the recoil alone could give: gravity only lowers z velocity after the
// recoil tick, so a peak above the recoil's own upward share needs the parts' push.
TEST(BoomJumpTest, AShotAtTheFloorBesideTheFeetLiftsTheShooterBeyondItsRecoilInTimeAndLate) {
    GameMap const map = flatFloor();
    WorldState const w0 = boomWorld(0, 20'000);
    AgentAction const jump = boomJumpShot(w0, map);
    double const recoil_up = recoilAloneVzMmS(author(w0), jump);
    ASSERT_GT(recoil_up, 0.0) << "setup: a shot at the floor recoils upward";
    ASSERT_LE(10, k_action_late_window_ticks);
    for (int const lag : {0, 3, 5, 10}) {
        BoomRun const lifted = runShot(w0, jump, lag, map);
        EXPECT_GT(
            static_cast<double>(lifted.author_peak_vz_from_apply_tick.numerical_value_in(mm / s)),
            recoil_up + 1.0)
            << "lag " << lag;
        EXPECT_FALSE(lifted.parts_listing_author.empty()) << "lag " << lag;
    }
}

TEST(BoomJumpTest, ALateBoomJumpIsReachedByAsManyPartsAsTheInTimeOne) {
    GameMap const map = flatFloor();
    WorldState const w0 = boomWorld(0, 20'000);
    AgentAction const jump = boomJumpShot(w0, map);
    BoomRun const in_time = runShot(w0, jump, 0, map);
    ASSERT_FALSE(in_time.parts_listing_author.empty());
    for (int const lag : {3, 5, 10}) {
        BoomRun const late = runShot(w0, jump, lag, map);
        EXPECT_EQ(late.parts_listing_author.size(), in_time.parts_listing_author.size())
            << "lag " << lag;
    }
}

// --- a late bouncy round crossing an active rubber patch ---

// Rubber patches along the floor in front of the author, every one active from tick 1 on.
std::vector<RubberPatch> floorPatches() {
    std::vector<RubberPatch> out;
    for (std::int64_t x = -4000; x <= 20'000; x += 2000) {
        RubberPatch p;
        p.center = pointAt(x, 0, 500);
        p.source_weapon = WeaponType::k_grenade_impact_rubber;
        p.spawn_tick = tickFromNanos(0);
        out.push_back(p);
    }
    return out;
}

// Steps the author with authored, empty action lists: nothing is decided for it.
WorldState idleAuthored(WorldState w, GameMap const& map, int ticks) {
    for (int i = 0; i < ticks; ++i) {
        PlayerControls controls;
        controls.tick = nextTick(w.tick);
        WorldInput wi;
        wi.agent_inputs.push_back(AgentInput(controls, {}));
        w = stepWorld(w, wi, map);
    }
    return w;
}

struct DecidedThrow {
    WorldState before;  // the world the throw tick starts from
    WorldState after;   // the world the decide path produced with the throw
    AgentAction action;
};

// Holds then releases a bouncy grenade aimed at the floor just ahead.
std::optional<DecidedThrow> throwAtTheFloor(WorldState w, GameMap const& map) {
    PlayerInputState in;
    in.controls.aim_target = pointAt(800, 0, 0);
    for (int t = 0; t < 400; ++t) {
        in.intents.throw_held = t < 30;
        Decided const d = decide(w, in, map);
        std::optional<AgentAction> const a = onlyOfKind(d.actions, ActionKind::k_arm_throw);
        if (a.has_value()) return DecidedThrow{w, d.world, *a};
        w = d.world;
    }
    return std::nullopt;
}

std::optional<DecidedThrow> rubberFloorThrow(GameMap const& map, bool with_patches) {
    WorldState w0 = loneAuthor();
    giveArm(w0.agents[0], WeaponType::k_grenade_bouncy_explosive);
    if (with_patches) w0.rubber_patches = floorPatches();
    return throwAtTheFloor(w0, map);
}

TEST(LateApplyTest, ALateBouncyRoundCrossingARubberPatchBouncesLikeTheInTimeRound) {
    GameMap const map = flatFloor();
    int const lag = k_action_late_window_ticks;
    std::optional<DecidedThrow> const thrown = rubberFloorThrow(map, true);
    ASSERT_TRUE(thrown.has_value()) << "the grenade was never thrown";
    std::uint64_t const id = thrown->action.first_projectile_id;

    WorldState in_time = thrown->after;
    bool bounced = false;
    for (int i = 0; i < lag; ++i) {
        in_time = idleAuthored(in_time, map, 1);
        ProjectileState const* r = findRound(in_time, id);
        if (r != nullptr && r->live.velocity.z > 0 * mm / s) bounced = true;
    }
    ASSERT_TRUE(bounced) << "test setup: the in-time round must bounce within the late window";

    WorldStepEvents events;
    WorldState const late =
        applyActions(idleAuthored(thrown->before, map, lag), {thrown->action}, map, &events);
    ASSERT_EQ(late.tick, in_time.tick);
    EXPECT_TRUE(events.rejected_actions.empty());
    ProjectileState const* late_round = findRound(late, id);
    ProjectileState const* ref_round = findRound(in_time, id);
    ASSERT_NE(late_round, nullptr);
    ASSERT_NE(ref_round, nullptr);
    EXPECT_TRUE(samePoint(late_round->live.position, ref_round->live.position));
    EXPECT_TRUE(sameVelocity(late_round->live.velocity, ref_round->live.velocity));

    // Not vacuous: without the patches the same throw ends the window in another state.
    std::optional<DecidedThrow> const plain = rubberFloorThrow(map, false);
    ASSERT_TRUE(plain.has_value());
    WorldState const plain_late =
        applyActions(idleAuthored(plain->before, map, lag), {plain->action}, map, nullptr);
    ProjectileState const* plain_round = findRound(plain_late, plain->action.first_projectile_id);
    ASSERT_NE(plain_round, nullptr);
    EXPECT_FALSE(sameVelocity(plain_round->live.velocity, late_round->live.velocity));
}

// --- jump with jet ---

TEST(JumpGateTest, OpensOnTheGroundWithTheCooldownAtOrBelowZero) {
    EXPECT_TRUE(jumpGate(true, 0 * ns));
    EXPECT_TRUE(jumpGate(true, -1 * ns));
    EXPECT_FALSE(jumpGate(true, k_physics_tick_ns * ns));
    EXPECT_FALSE(jumpGate(false, 0 * ns));
}

PlayerInputState jumpJet(bool jump, bool jet) {
    PlayerInputState in;
    in.intents.jump_pressed = jump;
    in.controls.jet_held = jet;
    in.controls.thrust_z = jet ? 1 : 0;
    return in;
}

TEST(JumpWithJetTest, AGroundedJumpAndJetBothApplyAndLiftHigherThanTheJetAlone) {
    GameMap const map = flatFloor();
    for (suit::SuitType const suit : allSuits()) {
        WorldState const w0 = loneAuthor(suit);
        Decided const both = decide(w0, jumpJet(true, true), map);
        Decided const jet = decide(w0, jumpJet(false, true), map);
        Decided const jump = decide(w0, jumpJet(true, false), map);
        std::string const name(suit::displayName(suit));
        EXPECT_TRUE(onlyOfKind(both.actions, ActionKind::k_jump).has_value()) << name;
        EXPECT_TRUE(onlyOfKind(jump.actions, ActionKind::k_jump).has_value()) << name;
        EXPECT_FALSE(onlyOfKind(jet.actions, ActionKind::k_jump).has_value()) << name;
        EXPECT_GT(author(both.world).live.body.velocity.z, author(jet.world).live.body.velocity.z)
            << name;
        EXPECT_EQ(author(both.world).live.body.jump_cooldown_remaining, k_jump_min_interval)
            << name;
        EXPECT_EQ(author(jump.world).live.body.jump_cooldown_remaining, k_jump_min_interval)
            << name;
    }
}

TEST(JumpWithJetTest, AnAirborneBodyJettingDoesNotJump) {
    GameMap const map = flatFloor();
    for (suit::SuitType const suit : allSuits()) {
        WorldState w0 = loneAuthor(suit);
        PlayerState& a = w0.agents[0];
        a.live.body.position = pointAt(0, 0, 5000);
        a.live.body.prev_position = a.live.body.position;
        a.live.body.grounded = false;
        Decided const d = decide(w0, jumpJet(true, true), map);
        EXPECT_FALSE(onlyOfKind(d.actions, ActionKind::k_jump).has_value())
            << suit::displayName(suit);
    }
}

TEST(JumpWithJetTest, AGroundedJettingBodyOnJumpCooldownDoesNotJump) {
    GameMap const map = flatFloor();
    for (suit::SuitType const suit : allSuits()) {
        WorldState w0 = loneAuthor(suit);
        w0.agents[0].live.body.jump_cooldown_remaining = k_jump_min_interval;
        Decided const d = decide(w0, jumpJet(true, true), map);
        EXPECT_FALSE(onlyOfKind(d.actions, ActionKind::k_jump).has_value())
            << suit::displayName(suit);
    }
}

TEST(JumpWithJetTest, AnInTimeJumpOnAGroundedJettingTickApplies) {
    GameMap const map = flatFloor();
    for (suit::SuitType const suit : allSuits()) {
        WorldState const w0 = loneAuthor(suit);
        PlayerInputState in = jumpJet(true, true);
        Decided const d = decide(w0, in, map);
        std::optional<AgentAction> const jump = onlyOfKind(d.actions, ActionKind::k_jump);
        ASSERT_TRUE(jump.has_value()) << suit::displayName(suit);
        in.controls.tick = nextTick(w0.tick);
        WorldInput wi;
        wi.agent_inputs.push_back(AgentInput(in.controls, {*jump}));
        WorldStepEvents events;
        WorldState const applied = stepWorld(w0, wi, map, nullptr, &events);
        EXPECT_TRUE(events.rejected_actions.empty()) << suit::displayName(suit);
        bool applied_jump = false;
        for (AgentActionRecord const& r : events.actions) {
            applied_jump = applied_jump || (r.agent_id == k_author && r.action.seq == jump->seq);
        }
        EXPECT_TRUE(applied_jump) << suit::displayName(suit);
        EXPECT_EQ(author(applied).live.body.jump_cooldown_remaining, k_jump_min_interval)
            << suit::displayName(suit);
    }
}

// stepWorld's `prejudged_agent` and stepAuthored's `judge_basis` (world_state.hpp,
// action_gate.hpp): the named author's in-time spawns skip the basis judgement (they keep their
// own basis, never re-based) only; ids are still judged.
namespace prejudged {

constexpr std::uint64_t k_absent = 99;

WorldState stepWith(WorldState const& prev, std::vector<AgentAction> actions, GameMap const& map,
                    WorldStepEvents* events, std::optional<std::uint64_t> prejudged) {
    PlayerControls controls;
    controls.tick = nextTick(prev.tick);
    WorldInput wi;
    wi.agent_inputs.push_back(AgentInput(controls, std::move(actions)));
    return stepWorld(prev, wi, map, nullptr, events, nullptr, prejudged);
}

bool rejectedAs(WorldStepEvents const& events, std::uint64_t seq, ActionRejectReason reason) {
    for (RejectedAction const& r : events.rejected_actions) {
        if (r.agent_id == k_author && r.seq == seq && r.reason == reason) return true;
    }
    return false;
}

AgentAction originOff(AgentAction shot, ExactLength dx) {
    shot.basis.origin.x = shot.basis.origin.x + dx;
    return shot;
}

AgentAction velocityOff(AgentAction shot, ExactSpeed dz) {
    shot.basis.shooter_velocity.z = shot.basis.shooter_velocity.z + dz;
    return shot;
}

struct Outcome {
    bool round = false;
    std::optional<LaunchBasis> applied;
    bool rejected_id = false;
    std::size_t rejected_count = 0;
};

Outcome run(WorldState const& w, AgentAction const& shot, GameMap const& map,
            std::optional<std::uint64_t> prejudged) {
    WorldStepEvents events;
    WorldState const after = stepWith(w, {shot}, map, &events, prejudged);
    Outcome o;
    o.round = findRound(after, shot.first_projectile_id) != nullptr;
    for (AgentActionRecord const& r : events.actions) {
        if (r.agent_id == k_author && r.action.seq == shot.seq) o.applied = r.action.basis;
    }
    o.rejected_id = rejectedAs(events, shot.seq, ActionRejectReason::k_bad_projectile_id);
    o.rejected_count = events.rejected_actions.size();
    return o;
}

bool sameVelocity(Vec3<ExactSpeed> const& a, Vec3<ExactSpeed> const& b) {
    return a.x == b.x && a.y == b.y && a.z == b.z;
}

WorldState withBystander() {
    WorldState w = loneAuthor();
    w.agents.push_back(agentAt(k_bystander, suit::SuitType::k_heavy, 3000));
    return w;
}

}  // namespace prejudged

TEST(PrejudgedAgentTest, AnOriginWithinTheTolerancePassesWithAndWithoutTheMarker) {
    GameMap const map = flatFloor();
    WorldState const w = prejudged::withBystander();
    Judged j;
    AgentAction const at =
        prejudged::originOff(decidedShot(w, map, &j), k_action_origin_tolerance_mm);
    for (std::optional<std::uint64_t> const marker :
         {std::optional<std::uint64_t>{}, std::optional<std::uint64_t>{k_author}}) {
        prejudged::Outcome const o = prejudged::run(w, at, map, marker);
        EXPECT_TRUE(o.round);
        EXPECT_EQ(o.rejected_count, 0U);
    }
}

TEST(PrejudgedAgentTest, AnOriginBeyondTheToleranceIsReBasedOnlyWithoutTheAuthorMarked) {
    GameMap const map = flatFloor();
    WorldState const w = prejudged::withBystander();
    Judged j;
    AgentAction const shot = decidedShot(w, map, &j);
    for (ExactLength const dx :
         {k_action_origin_tolerance_mm + 1 * mm, k_action_origin_tolerance_mm + 1000 * mm}) {
        AgentAction const off = prejudged::originOff(shot, dx);
        for (std::optional<std::uint64_t> const refusing :
             {std::optional<std::uint64_t>{}, std::optional<std::uint64_t>{k_bystander},
              std::optional<std::uint64_t>{prejudged::k_absent}}) {
            prejudged::Outcome const o = prejudged::run(w, off, map, refusing);
            EXPECT_TRUE(o.round);
            EXPECT_EQ(o.rejected_count, 0U);
            ASSERT_TRUE(o.applied.has_value());
            EXPECT_TRUE(samePoint(o.applied->origin, shot.basis.origin));
        }
        prejudged::Outcome const marked = prejudged::run(w, off, map, k_author);
        EXPECT_TRUE(marked.round);
        EXPECT_EQ(marked.rejected_count, 0U);
        ASSERT_TRUE(marked.applied.has_value());
        EXPECT_TRUE(samePoint(marked.applied->origin, off.basis.origin));
    }
}

TEST(PrejudgedAgentTest, AVelocityBeyondTheToleranceIsReBasedOnlyWithoutTheAuthorMarked) {
    GameMap const map = flatFloor();
    WorldState const w = prejudged::withBystander();
    Judged j;
    AgentAction const shot = decidedShot(w, map, &j);
    AgentAction const at = prejudged::velocityOff(shot, k_action_shooter_velocity_tolerance);
    EXPECT_TRUE(prejudged::run(w, at, map, std::nullopt).round);
    EXPECT_TRUE(prejudged::run(w, at, map, k_author).round);
    AgentAction const beyond = prejudged::velocityOff(at, 1 * (mm / s));
    AgentAction const far = prejudged::velocityOff(shot, k_action_shooter_velocity_tolerance * 2);
    for (AgentAction const& off : {beyond, far}) {
        for (std::optional<std::uint64_t> const refusing :
             {std::optional<std::uint64_t>{}, std::optional<std::uint64_t>{k_bystander},
              std::optional<std::uint64_t>{prejudged::k_absent}}) {
            prejudged::Outcome const o = prejudged::run(w, off, map, refusing);
            EXPECT_TRUE(o.round);
            EXPECT_EQ(o.rejected_count, 0U);
            ASSERT_TRUE(o.applied.has_value());
            EXPECT_TRUE(
                prejudged::sameVelocity(o.applied->shooter_velocity, shot.basis.shooter_velocity));
        }
        prejudged::Outcome const marked = prejudged::run(w, off, map, k_author);
        EXPECT_TRUE(marked.round);
        EXPECT_EQ(marked.rejected_count, 0U);
        ASSERT_TRUE(marked.applied.has_value());
        EXPECT_TRUE(
            prejudged::sameVelocity(marked.applied->shooter_velocity, off.basis.shooter_velocity));
    }
}

TEST(PrejudgedAgentTest, ABadProjectileIdIsStillRefusedWithTheAuthorMarked) {
    GameMap const map = flatFloor();
    WorldState w = prejudged::withBystander();
    w.agents[0].live.projectiles_spawned = 5;
    Judged j;
    AgentAction spent = decidedShot(w, map, &j);
    spent.first_projectile_id = (k_author << 32) | 4U;
    prejudged::Outcome const o = prejudged::run(w, spent, map, k_author);
    EXPECT_TRUE(o.rejected_id);
}

TEST(PrejudgedAgentTest, AnAbsentIdOrNoMarkerLeavesTheResultExactlyAsWithout) {
    GameMap const map = flatFloor();
    WorldState const w = prejudged::withBystander();
    Judged j;
    AgentAction const off =
        prejudged::originOff(decidedShot(w, map, &j), k_action_origin_tolerance_mm * 2);
    WorldStepEvents plain_events;
    WorldState const plain = prejudged::stepWith(w, {off}, map, &plain_events, std::nullopt);
    WorldStepEvents absent_events;
    WorldState const absent =
        prejudged::stepWith(w, {off}, map, &absent_events, prejudged::k_absent);
    EXPECT_EQ(serializeWorldState(plain, k_everything), serializeWorldState(absent, k_everything));
    EXPECT_EQ(plain_events.rejected_actions.size(), absent_events.rejected_actions.size());
}

TEST(PrejudgedAgentTest, ADecidingInputOfTheMarkedAgentStepsExactlyAsUnmarked) {
    GameMap const map = flatFloor();
    WorldState const w = prejudged::withBystander();
    PlayerInputState fire = aimUp();
    fire.intents.fire_pressed = true;
    fire.controls.tick = nextTick(w.tick);
    WorldInput wi;
    wi.agent_inputs.push_back(AgentInput(fire));
    WorldState const plain = stepWorld(w, wi, map);
    WorldState const marked = stepWorld(w, wi, map, nullptr, nullptr, nullptr, k_author);
    EXPECT_EQ(serializeWorldState(plain, k_everything), serializeWorldState(marked, k_everything));
}

namespace prejudged {

AgentStep authored(Judged const& j, AgentAction const& action, TickPoint now, GameMap const& map,
                   bool judge_basis) {
    PlayerControls controls = j.controls;
    controls.tick = now;
    return stepAuthored(j.before, controls, {action}, now, map, MovementConstraint(Slice{}),
                        SolidSet(map), 0, {}, judge_basis);
}

bool performed(AgentStep const& step, std::uint64_t seq) {
    return std::ranges::any_of(step.output.actions,
                               [seq](AgentAction const& a) { return a.seq == seq; });
}

}  // namespace prejudged

TEST(StepAuthoredJudgeBasisTest, AnInTimeSpawnBeyondTheToleranceIsReBasedOnlyWhenJudged) {
    GameMap const map = flatFloor();
    Judged j;
    AgentAction const shot = decidedShot(loneAuthor(), map, &j);
    TickPoint const now = j.controls.tick;
    for (AgentAction const& off :
         {prejudged::originOff(shot, k_action_origin_tolerance_mm + 1 * mm),
          prejudged::velocityOff(shot, k_action_shooter_velocity_tolerance + 1 * (mm / s))}) {
        AgentStep const judged = prejudged::authored(j, off, now, map, true);
        EXPECT_TRUE(prejudged::performed(judged, off.seq));
        EXPECT_TRUE(judged.output.rejected.empty());
        ASSERT_EQ(judged.output.actions.size(), 1U);
        EXPECT_TRUE(samePoint(judged.output.actions[0].basis.origin, shot.basis.origin));
        EXPECT_TRUE(prejudged::sameVelocity(judged.output.actions[0].basis.shooter_velocity,
                                            shot.basis.shooter_velocity));
        AgentStep const unjudged = prejudged::authored(j, off, now, map, false);
        EXPECT_TRUE(prejudged::performed(unjudged, off.seq));
        EXPECT_TRUE(unjudged.output.rejected.empty());
        ASSERT_EQ(unjudged.output.actions.size(), 1U);
        EXPECT_TRUE(samePoint(unjudged.output.actions[0].basis.origin, off.basis.origin));
    }
}

TEST(StepAuthoredJudgeBasisTest, ABadProjectileIdIsRefusedEitherWay) {
    GameMap const map = flatFloor();
    WorldState w = loneAuthor();
    w.agents[0].live.projectiles_spawned = 5;
    Judged j;
    AgentAction spent = decidedShot(w, map, &j);
    spent.first_projectile_id = (k_author << 32) | 4U;
    for (bool const judge_basis : {true, false}) {
        AgentStep const step = prejudged::authored(j, spent, j.controls.tick, map, judge_basis);
        EXPECT_FALSE(prejudged::performed(step, spent.seq));
        ASSERT_EQ(step.output.rejected.size(), 1U);
        EXPECT_EQ(step.output.rejected[0].reason, ActionRejectReason::k_bad_projectile_id);
    }
}

TEST(StepAuthoredJudgeBasisTest, ALateSpawnIsNeverBasisJudgedEitherWay) {
    GameMap const map = flatFloor();
    Judged j;
    AgentAction const off =
        prejudged::originOff(decidedShot(loneAuthor(), map, &j), k_action_origin_tolerance_mm * 2);
    TickPoint const now = nextTick(j.controls.tick);
    for (bool const judge_basis : {true, false}) {
        AgentStep const step = prejudged::authored(j, off, now, map, judge_basis);
        EXPECT_TRUE(prejudged::performed(step, off.seq)) << judge_basis;
        EXPECT_TRUE(step.output.rejected.empty()) << judge_basis;
    }
}

TEST(CheckAuthoredActionsTest, AlwaysJudgesTheBasis) {
    GameMap const map = flatFloor();
    Judged j;
    AgentAction const shot = decidedShot(loneAuthor(), map, &j);
    AuthoredJudgement const judged = judgeOneFull(
        j.before, j, prejudged::originOff(shot, k_action_origin_tolerance_mm * 2), map);
    EXPECT_EQ(judged.reason, std::nullopt);
    EXPECT_TRUE(judged.rebased);
    EXPECT_TRUE(samePoint(judged.basis.origin, shot.basis.origin));
}

// --- The blind window W: kept at actionOriginTolerance(W) / actionShooterVelocityTolerance(W),
// re-based to the server basis beyond (action_gate.hpp stepAuthored, checkAuthoredActions;
// world_state.hpp stepWorld's `blind_window_ticks`) ---
namespace knock {

struct Spawn {
    Judged j;
    AgentAction action;
    WorldState world;  // the world the action's tick is stepped from
};

// The first decided `kind` action from `w` under `in`, the arm key held for `hold_ticks`.
std::optional<Spawn> firstOfKind(WorldState w, PlayerInputState in, ActionKind kind, int hold_ticks,
                                 GameMap const& map) {
    for (int t = 0; t < 400; ++t) {
        in.intents.throw_held = t < hold_ticks;
        Decided const d = decide(w, in, map);
        if (std::optional<AgentAction> const a = onlyOfKind(d.actions, kind)) {
            PlayerInputState at = in;
            at.controls.tick = nextTick(w.tick);
            return Spawn{Judged{author(w), d.actions, at.controls}, *a, w};
        }
        w = d.world;
    }
    return std::nullopt;
}

WorldState flagCarrier() {
    PlayerState a = agentAt(k_author, suit::SuitType::k_medium, 0);
    a.spawn.team_id = 1;
    a.live.arm.item = ArmItem::k_flag;
    a.live.arm.items_ready = 1;
    WorldState w;
    w.agents.push_back(a);
    FlagState carried;
    carried.spawn.team_id = 2;
    carried.spawn.stand = pointAt(6000, 0, 0);
    carried.live.position = a.live.body.position;
    carried.live.phase = FlagPhase::k_carried;
    carried.live.holder = k_author;
    w.flags = {carried};
    return w;
}

WorldState armAuthor(WeaponType arm) {
    WorldState w = loneAuthor();
    giveArm(w.agents[0], arm);
    return w;
}

struct KindCase {
    std::string name;
    std::optional<Spawn> spawn;
};

std::vector<KindCase> everySpawnKind(GameMap const& map) {
    PlayerInputState fire = aimUp();
    fire.intents.fire_pressed = true;
    PlayerInputState up = aimUp();
    PlayerInputState place;
    place.controls.aim_target = pointAt(3000, 0, 0);
    PlayerInputState cast;
    cast.controls.aim_target = pointAt(2000, 0, 6000);
    return {
        {"fire", firstOfKind(loneAuthor(), fire, ActionKind::k_fire, 0, map)},
        {"projectile throw",
         firstOfKind(armAuthor(weapon::k_default_arm_throw), up, ActionKind::k_arm_throw, 30, map)},
        {"flag throw", firstOfKind(flagCarrier(), up, ActionKind::k_arm_throw, 30, map)},
        {"placement",
         firstOfKind(armAuthor(WeaponType::k_marker), place, ActionKind::k_arm_throw, 30, map)},
        {"grapple cast",
         firstOfKind(armAuthor(WeaponType::k_grapple), cast, ActionKind::k_grapple_cast, 30, map)},
    };
}

AuthoredJudgement judgeAt(Spawn const& sp, AgentAction const& action, GameMap const& map,
                          std::int64_t w) {
    std::vector<AuthoredJudgement> const r = checkAuthoredActions(
        sp.j.before, sp.j.controls, std::vector<AgentAction>{action}, map,
        MovementConstraint(Slice{}), sp.world.deployables, sp.world.rubber_patches, w);
    EXPECT_EQ(r.size(), 1U);
    return r.empty() ? AuthoredJudgement{} : r[0];
}

AgentStep stepAt(Spawn const& sp, std::vector<AgentAction> actions, GameMap const& map,
                 bool judge_basis, std::int64_t w) {
    return stepAuthored(sp.j.before, sp.j.controls, std::move(actions), sp.j.controls.tick, map,
                        MovementConstraint(Slice{}), SolidSet(map), 0, {}, judge_basis, w);
}

bool sameAim(LaunchBasis const& a, LaunchBasis const& b) {
    return samePoint(a.aim_target, b.aim_target) && a.yaw == b.yaw && a.pitch == b.pitch;
}

std::string stateBytes(PlayerState const& p) {
    WorldState w;
    w.agents.push_back(p);
    auto const bytes = serializeWorldState(w, k_everything);
    return {bytes.begin(), bytes.end()};
}

// Checks one claimed basis is kept (exactly its own) by checkAuthoredActions and stepAuthored.
void expectKept(Spawn const& sp, AgentAction const& claimed, GameMap const& map, std::int64_t w,
                std::string const& what) {
    AuthoredJudgement const j = judgeAt(sp, claimed, map, w);
    EXPECT_EQ(j.reason, std::nullopt) << what;
    EXPECT_FALSE(j.rebased) << what;
    EXPECT_TRUE(samePoint(j.basis.origin, claimed.basis.origin)) << what;
    EXPECT_TRUE(sameVelocity(j.basis.shooter_velocity, claimed.basis.shooter_velocity)) << what;
    AgentStep const step = stepAt(sp, {claimed}, map, true, w);
    EXPECT_TRUE(step.output.rejected.empty()) << what;
    std::optional<AgentAction> const done = onlyOfKind(step.output.actions, claimed.kind);
    ASSERT_TRUE(done.has_value()) << what;
    EXPECT_TRUE(samePoint(done->basis.origin, claimed.basis.origin)) << what;
    EXPECT_TRUE(sameVelocity(done->basis.shooter_velocity, claimed.basis.shooter_velocity)) << what;
}

// Checks one claimed basis is re-based to the decided (server) one: origin and shooter velocity
// the server's, aim and view the claim's, performed, nothing rejected, the same state as the
// decided action's step.
void expectRebased(Spawn const& sp, AgentAction const& claimed, GameMap const& map, std::int64_t w,
                   std::string const& what) {
    AuthoredJudgement const j = judgeAt(sp, claimed, map, w);
    EXPECT_EQ(j.reason, std::nullopt) << what;
    EXPECT_TRUE(j.rebased) << what;
    EXPECT_TRUE(samePoint(j.basis.origin, sp.action.basis.origin)) << what;
    EXPECT_TRUE(sameVelocity(j.basis.shooter_velocity, sp.action.basis.shooter_velocity)) << what;
    EXPECT_TRUE(sameAim(j.basis, claimed.basis)) << what;
    AgentStep const step = stepAt(sp, {claimed}, map, true, w);
    EXPECT_TRUE(step.output.rejected.empty()) << what;
    std::optional<AgentAction> const done = onlyOfKind(step.output.actions, claimed.kind);
    ASSERT_TRUE(done.has_value()) << what;
    EXPECT_TRUE(samePoint(done->basis.origin, sp.action.basis.origin)) << what;
    EXPECT_TRUE(sameVelocity(done->basis.shooter_velocity, sp.action.basis.shooter_velocity))
        << what;
    EXPECT_TRUE(sameAim(done->basis, claimed.basis)) << what;
    AgentStep const honest = stepAt(sp, {sp.action}, map, true, w);
    EXPECT_EQ(stateBytes(step.state), stateBytes(honest.state)) << what;
}

}  // namespace knock

TEST(BlindWindowBasisTest, EveryKindsOriginIsKeptAtTheToleranceForWAndReBasedAMillimetreBeyond) {
    GameMap const map = flatFloor();
    for (knock::KindCase const& c : knock::everySpawnKind(map)) {
        ASSERT_TRUE(c.spawn.has_value()) << c.name << " was never decided";
        for (std::int64_t const w : {std::int64_t{0}, std::int64_t{10}}) {
            std::string const what = c.name + " W=" + std::to_string(w);
            ExactLength const tol = actionOriginTolerance(w);
            knock::expectKept(*c.spawn, prejudged::originOff(c.spawn->action, tol), map, w, what);
            knock::expectRebased(*c.spawn, prejudged::originOff(c.spawn->action, tol + 1 * mm), map,
                                 w, what + " +1 mm");
        }
    }
}

TEST(BlindWindowBasisTest, EveryKindsVelocityIsKeptAtTheToleranceForWAndReBasedBeyond) {
    GameMap const map = flatFloor();
    for (knock::KindCase const& c : knock::everySpawnKind(map)) {
        ASSERT_TRUE(c.spawn.has_value()) << c.name << " was never decided";
        for (std::int64_t const w : {std::int64_t{0}, std::int64_t{1}}) {
            std::string const what = c.name + " W=" + std::to_string(w);
            ExactSpeed const tol = actionShooterVelocityTolerance(w);
            knock::expectKept(*c.spawn, prejudged::velocityOff(c.spawn->action, tol), map, w, what);
            knock::expectRebased(*c.spawn,
                                 prejudged::velocityOff(c.spawn->action, tol + 1 * (mm / s)), map,
                                 w, what + " +1 mm/s");
        }
    }
}

TEST(BlindWindowBasisTest, AnOffsetBeyondTheBaseToleranceIsKeptOnceWCoversIt) {
    GameMap const map = flatFloor();
    Judged j;
    AgentAction const shot = decidedShot(loneAuthor(), map, &j);
    knock::Spawn const sp{j, shot, loneAuthor()};
    // Between the W = 0 and the W = 10 origin tolerance; between the W = 0 and W = 1 velocity one.
    ExactLength const between = (actionOriginTolerance(0) + actionOriginTolerance(10)) / 2;
    ASSERT_GT(between, actionOriginTolerance(0));
    knock::expectKept(sp, prejudged::originOff(shot, between), map, 10, "origin W=10");
    knock::expectRebased(sp, prejudged::originOff(shot, between), map, 0, "origin W=0");
    ExactSpeed const fast =
        (actionShooterVelocityTolerance(0) + actionShooterVelocityTolerance(1)) / 2;
    ASSERT_GT(fast, actionShooterVelocityTolerance(0));
    knock::expectKept(sp, prejudged::velocityOff(shot, fast), map, 1, "velocity W=1");
    knock::expectRebased(sp, prejudged::velocityOff(shot, fast), map, 0, "velocity W=0");
}

TEST(BlindWindowBasisTest, WithoutJudgingTheBasisEveryOffsetIsKeptAtAnyW) {
    GameMap const map = flatFloor();
    Judged j;
    AgentAction const shot = decidedShot(loneAuthor(), map, &j);
    knock::Spawn const sp{j, shot, loneAuthor()};
    AgentAction off = prejudged::originOff(shot, actionOriginTolerance(1'000'000) + 1000 * mm);
    off = prejudged::velocityOff(off, actionShooterVelocityTolerance(1'000'000) + 1000 * (mm / s));
    for (std::int64_t const w :
         {std::int64_t{-1}, std::int64_t{0}, std::int64_t{10}, k_action_blind_window_cap_ticks,
          std::numeric_limits<std::int64_t>::max()}) {
        AgentStep const step = knock::stepAt(sp, {off}, map, false, w);
        EXPECT_TRUE(step.output.rejected.empty()) << w;
        ASSERT_EQ(step.output.actions.size(), 1U) << w;
        EXPECT_TRUE(samePoint(step.output.actions[0].basis.origin, off.basis.origin)) << w;
        EXPECT_TRUE(
            sameVelocity(step.output.actions[0].basis.shooter_velocity, off.basis.shooter_velocity))
            << w;
    }
}

TEST(BlindWindowBasisTest, AReBasedSpawnWithAForeignOrSpentIdIsStillABadProjectileId) {
    GameMap const map = flatFloor();
    WorldState w = loneAuthor();
    w.agents[0].live.projectiles_spawned = 5;
    Judged j;
    AgentAction const shot = decidedShot(w, map, &j);
    knock::Spawn const sp{j, shot, w};
    AgentAction const off = prejudged::originOff(shot, actionOriginTolerance(0) + 1 * mm);
    AgentAction foreign = off;
    foreign.first_projectile_id = ((k_author + 1) << 32) | 5U;
    AgentAction spent = off;
    spent.first_projectile_id = (k_author << 32) | 4U;
    for (AgentAction const& bad : {foreign, spent}) {
        AuthoredJudgement const judged = knock::judgeAt(sp, bad, map, 0);
        EXPECT_EQ(judged.reason, ActionRejectReason::k_bad_projectile_id);
        AgentStep const step = knock::stepAt(sp, {bad}, map, true, 0);
        EXPECT_FALSE(prejudged::performed(step, bad.seq));
        ASSERT_EQ(step.output.rejected.size(), 1U);
        EXPECT_EQ(step.output.rejected[0].reason, ActionRejectReason::k_bad_projectile_id);
    }
}

namespace knock {

// A tick on which the author both fires its chaingun and throws its default arm projectile.
std::optional<Spawn> fireAndThrowTick(GameMap const& map, AgentAction* fire_out,
                                      AgentAction* throw_out) {
    WorldState w = armAuthor(weapon::k_default_arm_throw);
    w.agents[0].live.slots.current = k_w2;
    spunUp(w.agents[0]);
    PlayerInputState in = aimUp();
    in.controls.fire_held = true;
    for (int t = 0; t < 400; ++t) {
        in.intents.fire_pressed = true;
        in.intents.throw_held = t % 60 < 30;
        Decided const d = decide(w, in, map);
        std::optional<AgentAction> const f = onlyOfKind(d.actions, ActionKind::k_fire);
        std::optional<AgentAction> const th = onlyOfKind(d.actions, ActionKind::k_arm_throw);
        if (f && th) {
            *fire_out = *f;
            *throw_out = *th;
            PlayerInputState at = in;
            at.controls.tick = nextTick(w.tick);
            return Spawn{Judged{author(w), d.actions, at.controls}, *f, w};
        }
        w = d.world;
    }
    return std::nullopt;
}

}  // namespace knock

TEST(BlindWindowBasisTest, TwoInTimeSpawnsWhereTheSecondIsReBasedKeepTheirOrderAndIds) {
    GameMap const map = flatFloor();
    AgentAction fire;
    AgentAction thrown;
    std::optional<knock::Spawn> const sp = knock::fireAndThrowTick(map, &fire, &thrown);
    ASSERT_TRUE(sp.has_value()) << "no tick both fired and threw";
    ASSERT_GT(roundsSpawnedBy(sp->j.before, thrown), 0U);
    AgentAction const off = prejudged::originOff(thrown, actionOriginTolerance(0) + 1 * mm);
    AgentStep const step = knock::stepAt(*sp, {fire, off}, map, true, 0);
    EXPECT_TRUE(step.output.rejected.empty());
    ASSERT_EQ(step.output.actions.size(), 2U);
    EXPECT_EQ(step.output.actions[0].seq, fire.seq);
    EXPECT_EQ(step.output.actions[0].first_projectile_id, fire.first_projectile_id);
    EXPECT_TRUE(samePoint(step.output.actions[0].basis.origin, fire.basis.origin));
    EXPECT_EQ(step.output.actions[1].seq, off.seq);
    EXPECT_EQ(step.output.actions[1].first_projectile_id, thrown.first_projectile_id);
    EXPECT_TRUE(samePoint(step.output.actions[1].basis.origin, thrown.basis.origin));
}

TEST(BlindWindowBasisTest, CheckAuthoredActionsReportsReasonAndBasisPerActionOfAMixedList) {
    GameMap const map = flatFloor();
    AgentAction fire;
    AgentAction thrown;
    std::optional<knock::Spawn> const sp = knock::fireAndThrowTick(map, &fire, &thrown);
    ASSERT_TRUE(sp.has_value()) << "no tick both fired and threw";
    AgentAction const off = prejudged::originOff(thrown, actionOriginTolerance(0) + 1 * mm);
    AgentAction second = fire;
    second.seq = 100;
    second.first_projectile_id = fire.first_projectile_id + 50;
    std::vector<AuthoredJudgement> const r = checkAuthoredActions(
        sp->j.before, sp->j.controls, std::vector<AgentAction>{fire, off, second}, map,
        MovementConstraint(Slice{}), sp->world.deployables, sp->world.rubber_patches, 0);
    ASSERT_EQ(r.size(), 3U);
    EXPECT_EQ(r[0].reason, std::nullopt);
    EXPECT_FALSE(r[0].rebased);
    EXPECT_TRUE(samePoint(r[0].basis.origin, fire.basis.origin));
    EXPECT_EQ(r[1].reason, std::nullopt);
    EXPECT_TRUE(r[1].rebased);
    EXPECT_TRUE(samePoint(r[1].basis.origin, thrown.basis.origin));
    EXPECT_EQ(r[2].reason, ActionRejectReason::k_gate_closed);
    EXPECT_FALSE(r[2].rebased);
    EXPECT_TRUE(samePoint(r[2].basis.origin, second.basis.origin));
}

// stepWorld's `blind_window_ticks`: the authored agent at index 1 fires 3 m off its muzzle,
// between actionOriginTolerance(0) and actionOriginTolerance(10).
namespace knock {

struct TwoAgents {
    WorldState world;
    AgentAction shot;  // the decided fire (server basis)
    AgentAction off;   // shifted 3 m up
    PlayerControls controls;
};

TwoAgents twoAgents(GameMap const& map) {
    TwoAgents t;
    t.world.agents.push_back(agentAt(k_bystander, suit::SuitType::k_heavy, -6000));
    t.world.agents.push_back(loneAuthor().agents[0]);
    PlayerInputState fire = aimUp();
    fire.intents.fire_pressed = true;
    fire.controls.tick = nextTick(t.world.tick);
    PlayerInputState idle_in;
    idle_in.controls.tick = fire.controls.tick;
    WorldInput wi;
    wi.agent_inputs = {AgentInput(idle_in), AgentInput(fire)};
    WorldStepEvents events;
    (void)stepWorld(t.world, wi, map, nullptr, &events);
    for (AgentActionRecord const& r : events.actions) {
        if (r.agent_id == k_author && r.action.kind == ActionKind::k_fire) t.shot = r.action;
    }
    t.shot.seq = 1;
    t.off = t.shot;
    t.off.basis.origin.z = t.off.basis.origin.z + 3000 * mm;
    t.controls = fire.controls;
    return t;
}

std::optional<FireEvent> authorFire(TwoAgents const& t, GameMap const& map,
                                    std::vector<std::int64_t> const& span,
                                    std::optional<std::uint64_t> prejudged = std::nullopt) {
    PlayerInputState idle_in;
    idle_in.controls.tick = t.controls.tick;
    WorldInput wi;
    wi.agent_inputs = {AgentInput(idle_in), AgentInput(t.controls, {t.off})};
    WorldStepEvents events;
    (void)stepWorld(t.world, wi, map, nullptr, &events, nullptr, prejudged, {}, span);
    EXPECT_TRUE(events.rejected_actions.empty());
    for (FireEvent const& f : events.fires) {
        if (f.owner == k_author) return f;
    }
    return std::nullopt;
}

}  // namespace knock

TEST(StepWorldBlindWindowTest, AFireThreeMetresOffIsKeptWithTheAuthorsEntryAtTen) {
    GameMap const map = flatFloor();
    knock::TwoAgents const t = knock::twoAgents(map);
    ASSERT_EQ(t.shot.kind, ActionKind::k_fire);
    ASSERT_GT(3000 * mm, actionOriginTolerance(0));
    ASSERT_LE(3000 * mm, actionOriginTolerance(10));
    std::optional<FireEvent> const f = knock::authorFire(t, map, {0, 10});
    ASSERT_TRUE(f.has_value());
    EXPECT_TRUE(samePoint(f->position, t.off.basis.origin));
}

TEST(StepWorldBlindWindowTest, AZeroMissingOrEmptyEntryReBasesItToTheServerOrigin) {
    GameMap const map = flatFloor();
    knock::TwoAgents const t = knock::twoAgents(map);
    for (std::vector<std::int64_t> const& span :
         {std::vector<std::int64_t>{0, 0}, std::vector<std::int64_t>{10},
          std::vector<std::int64_t>{}}) {
        std::optional<FireEvent> const f = knock::authorFire(t, map, span);
        ASSERT_TRUE(f.has_value()) << span.size();
        EXPECT_TRUE(samePoint(f->position, t.shot.basis.origin)) << span.size();
    }
}

TEST(StepWorldBlindWindowTest, APrejudgedAuthorKeepsItsBasisWithAnySpan) {
    GameMap const map = flatFloor();
    knock::TwoAgents const t = knock::twoAgents(map);
    for (std::vector<std::int64_t> const& span :
         {std::vector<std::int64_t>{0, 0}, std::vector<std::int64_t>{0, 10},
          std::vector<std::int64_t>{}}) {
        std::optional<FireEvent> const f = knock::authorFire(t, map, span, k_author);
        ASSERT_TRUE(f.has_value()) << span.size();
        EXPECT_TRUE(samePoint(f->position, t.off.basis.origin)) << span.size();
    }
}

TEST(StepWorldBlindWindowTest, ADecidingAgentsEntryHasNoEffect) {
    GameMap const map = flatFloor();
    knock::TwoAgents const t = knock::twoAgents(map);
    PlayerInputState fire = aimUp();
    fire.intents.fire_pressed = true;
    fire.controls.tick = t.controls.tick;
    PlayerInputState idle_in;
    idle_in.controls.tick = t.controls.tick;
    WorldInput wi;
    wi.agent_inputs = {AgentInput(idle_in), AgentInput(fire)};
    WorldState const plain = stepWorld(t.world, wi, map);
    std::vector<std::int64_t> const windows{k_action_blind_window_cap_ticks,
                                            k_action_blind_window_cap_ticks};
    WorldState const windowed =
        stepWorld(t.world, wi, map, nullptr, nullptr, nullptr, std::nullopt, {}, windows);
    EXPECT_EQ(serializeWorldState(plain, k_everything),
              serializeWorldState(windowed, k_everything));
}

}  // namespace
}  // namespace unbound
