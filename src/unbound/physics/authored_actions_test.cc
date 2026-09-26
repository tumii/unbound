#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include "src/unbound/core/units.hpp"
#include "src/unbound/physics/action_gate.hpp"
#include "src/unbound/physics/agent_action.hpp"
#include "src/unbound/physics/agent_input.hpp"
#include "src/unbound/physics/events.hpp"
#include "src/unbound/physics/flag.hpp"
#include "src/unbound/physics/loadout.hpp"
#include "src/unbound/physics/sim_constants.hpp"
#include "src/unbound/physics/state.hpp"
#include "src/unbound/physics/weapon.hpp"
#include "src/unbound/physics/weapon_table.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/sync/serialization.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/testing/quantity_matchers.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/weapon/weapons.hpp"

// PLAN-client-actions Phase 2: the decide path and the apply path of stepWorld agree (the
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
    p.agent_id = id;
    p.suit_type = suit;
    p.vitals.energy = suit::describe(suit).energy;
    p.vitals.armor = suit::describe(suit).armor;
    p.body.position = pointAt(x_mm, 0, 0);
    p.body.prev_position = p.body.position;
    p.body.grounded = true;
    p.arm.items_ready = armCapacity(suit, p.arm.item);
    return p;
}

void putInSlot(PlayerState& p, InventorySlot slot, WeaponType w) {
    auto const i = static_cast<std::size_t>(slot);
    p.loadout.weapons[i] = w;
    p.slots.magazine_rounds[i] = magazineRounds(w);
}

void giveArm(PlayerState& p, WeaponType w) {
    p.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_arm)] = w;
    p.arm.weapon = w;
    p.arm.item = armItemForWeapon(w);
    p.arm.items_ready = armCapacity(p.suit_type, p.arm.item);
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
        if (a.agent_id == id) return &a;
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
    in.intents.fire_held = t % 40 < 10;
    in.intents.melee_pressed = t % 77 == 30;
    in.intents.reload_pressed = t % 33 == 20;
    in.intents.throw_held = t % 120 < 70 || (t % 120 >= 90 && t % 120 < 95);
    if (t % 50 == 25 && !slots.empty()) {
        in.intents.select_slot = slots[static_cast<std::size_t>(t / 50) % slots.size()];
    }
    in.controls.view_pitch = static_cast<std::int16_t>((t % 13) * 100);
    in.intents.aim_target =
        aim_override.value_or(pointAt(toMillimeters(author.body.position.x) + 8000, 0, 1500));
    if (arm_only) {
        PlayerInputState quiet;
        quiet.controls = in.controls;
        quiet.controls.jet_held = false;
        quiet.intents.throw_held = in.intents.throw_held;
        quiet.intents.aim_target = in.intents.aim_target;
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
            if (world.agents[i].agent_id == k_author) {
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
            if (weapon::projectile(p.weapon) == weapon::ProjectileType::k_mine)
                seen->mine_body = true;
        }
        seen->placed = seen->placed || decided.deployables.size() > world.deployables.size();
        if (PlayerState const* a = findAgent(decided, k_author)) {
            if (a->grapple.target == GrappleTargetKind::k_flag) seen->grapple_on_flag = true;
        }
        for (FlagState const& f : decided.flags) {
            if (f.phase == FlagPhase::k_flying) seen->flag_flew = true;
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
            author.slots.current = k_w1;
            author.slots.previous = k_w1;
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
            author.slots.current = k_w2;
            author.slots.previous = k_w2;
            std::vector<std::uint8_t> slots{k_w2, k_melee_slot};
            if (author.arm.item == ArmItem::k_weapon) {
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
        author.team_id = 1;
        author.arm.item = ArmItem::k_flag;
        author.arm.items_ready = 1;
        WorldState w = duelWorld(author);
        FlagState carried;
        carried.team_id = 2;
        carried.stand = pointAt(6000, 0, 0);
        carried.position = author.body.position;
        carried.phase = FlagPhase::k_carried;
        carried.holder = k_author;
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
        author.team_id = 1;
        giveArm(author, WeaponType::k_grapple);
        WorldState w;
        w.agents.push_back(author);
        FlagState dropped;
        dropped.team_id = 2;
        dropped.stand = pointAt(6000, 0, 0);
        dropped.position = pointAt(1000, 0, 0);
        dropped.phase = FlagPhase::k_dropped;
        dropped.return_remaining_ns = w.flag_return_ns;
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

}  // namespace
}  // namespace unbound
