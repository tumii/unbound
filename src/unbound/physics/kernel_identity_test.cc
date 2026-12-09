/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// Kernel identity: two fixed scenarios whose every tick's full serialized state
// (SnapshotSections::k_full | k_loadouts) is folded into an FNV-1a 64 hash and compared with a
// committed constant. They turn "the kernel did not change" into a checked fact.
//
// The first, k_kernel_identity_hash, is a 1,000-tick, six-agent, two-team scenario on a flat floor
// with a structure wall, a floating structure ball, three flag stands (one flag starts planted), a
// seeded box, a seeded mine and a seeded marker turret. Its grapple agent hooks the ball, the band
// pulls it in and the rope wraps the wall's top edge, so a change to the band or the rope pivots
// moves the hash; the seeded mine's blast unearths the planted flag, so a change to the unearth
// rule moves it too. The second,
// k_ski_lock_identity_hash, is a 450-tick, three-suit scenario on a stacked map: each suit locks
// onto a region wall standing on a pair-bounded slab, rides, climbs, descends onto the lock line,
// jumps off and falls into a shaft.
//
// Both constants follow one edit rule. Only two kinds of plan may edit either, and each names the
// change in its commit message: a plan that intends to change simulation behaviour, and a plan
// that changes the snapshot serialization / wire layout (sync/serialization.hpp) the hashes are
// taken over. Extraction plans never edit them. A released game version records both values in
// `k_game_versions` (`unbound/common/game_version.hpp`); edits between releases leave that table
// alone.
//
// The hashes cover double arithmetic and is pinned for the Linux clang toolchain only (BUILD
// restricts the target to Linux).

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/physics/constants.hpp"
#include "src/unbound/physics/deployable_step.hpp"
#include "src/unbound/physics/flag.hpp"
#include "src/unbound/physics/movement.hpp"
#include "src/unbound/physics/projectile.hpp"
#include "src/unbound/physics/ski_field.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/sync/serialization.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/testing/net_test_util.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/region.hpp"
#include "src/unbound/world/spawn_zone.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/types.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/arm.hpp"
#include "unbound/game/arm_item.hpp"
#include "unbound/game/deployable.hpp"
#include "unbound/game/flag.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/kinematics/deployable.hpp"
#include "unbound/kinematics/suit.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/events.hpp"
#include "unbound/state/rules.hpp"
#include "unbound/structure/structure_primitive.hpp"

namespace unbound {
namespace {

constexpr std::uint64_t k_kernel_identity_hash = 0xe873cc075fe586f1ULL;

constexpr std::uint64_t k_fnv_offset_basis = 0xcbf29ce484222325ULL;
constexpr std::uint64_t k_fnv_prime = 0x100000001b3ULL;
constexpr int k_ticks = 1000;
constexpr int k_hostile_from_tick = 500;

using WeaponPredicate = bool (*)(weapon::WeaponType);

/// \brief Whether `t` fires discs.
bool isDisc(weapon::WeaponType t) {
    return weapon::projectile(t) == weapon::ProjectileType::k_disc;
}

/// \brief Whether `t` is a chaingun: automatic, one light bullet per shot.
bool isChaingun(weapon::WeaponType t) {
    weapon::WeaponDescription const& d = weapon::describe(t);
    return d.firing.automatic && d.projectile == weapon::ProjectileType::k_bullet_light &&
           d.firing.pellets == 1 && d.category != weapon::WeaponCategoryType::k_side_arm;
}

/// \brief Whether `t` is a hand-held grenade launcher: fires launcher grenades, not an arm row.
bool isGrenadeLauncher(weapon::WeaponType t) {
    return weapon::projectile(t) == weapon::ProjectileType::k_launcher_grenade &&
           weapon::category(t) != weapon::WeaponCategoryType::k_arm;
}

/// \brief Whether `t` is a shotgun: more than one pellet per shot.
bool isShotgun(weapon::WeaponType t) { return weapon::describe(t).firing.pellets > 1; }

/// \brief Whether `t` is the boom blaster (fires shockwave parts).
bool isBoomBlaster(weapon::WeaponType t) { return t == weapon::WeaponType::k_boom_blaster; }

constexpr std::array<WeaponPredicate, 5> k_fired_kinds = {&isDisc, &isChaingun, &isGrenadeLauncher,
                                                          &isShotgun, &isBoomBlaster};

/// \brief What an agent's arm slot should hold, chosen by property from the weapon table.
enum class ArmChoice : std::uint8_t {
    k_grapple,
    k_shock_grenade,
    k_protector,
    k_ground_mine,
    k_default_grenade,
};

/// \brief Whether catalogue row `d` is an arm weapon of kind `choice`.
/// \detail `k_shock_grenade` is a flying (grenade-body) throwable with the shock payload;
///   `k_ground_mine` a placed throwable; `k_default_grenade` matches nothing (the arm slot stays
///   empty and throws `weapon::k_default_arm_throw`).
bool matchesArmChoice(weapon::WeaponDescription const& d, ArmChoice choice) {
    switch (choice) {
        case ArmChoice::k_grapple:
            return armItemForWeapon(d.type) == ArmItem::k_grapple;
        case ArmChoice::k_shock_grenade:
            return weapon::isArmThrowable(d.type) &&
                   d.projectile == weapon::ProjectileType::k_grenade &&
                   d.payload == weapon::PayloadType::k_shock;
        case ArmChoice::k_protector:
            return armItemForWeapon(d.type) == ArmItem::k_protector_turret;
        case ArmChoice::k_ground_mine:
            return weapon::isArmThrowable(d.type) && d.behavior == weapon::ImpactBehavior::k_placed;
        case ArmChoice::k_default_grenade:
            return false;
    }
    return false;
}

/// \brief Places the first catalogue row satisfying `pred` into the first free numbered slot of
///   `loadout` that `weaponFitsLoadout` accepts; returns whether one was placed.
bool placeFirstFitting(Loadout& loadout, WeaponPredicate pred) {
    for (weapon::WeaponDescription const& d : weapon::k_weapons) {
        if (!pred(d.type)) continue;
        for (std::size_t i = static_cast<std::size_t>(InventorySlot::k_weapon_1);
             i <= static_cast<std::size_t>(InventorySlot::k_weapon_4); ++i) {
            if (loadout.weapons[i] != weapon::WeaponType::k_none) continue;
            if (!weaponFitsLoadout(loadout, static_cast<InventorySlot>(i), d.type)) continue;
            loadout.weapons[i] = d.type;
            return true;
        }
    }
    return false;
}

/// \brief Places the first catalogue row matching `choice` that the arm slot of `loadout`
///   accepts; returns whether the arm now holds `choice` (always true for `k_default_grenade`).
bool placeArm(Loadout& loadout, ArmChoice choice) {
    if (choice == ArmChoice::k_default_grenade) return true;
    for (weapon::WeaponDescription const& d : weapon::k_weapons) {
        if (!matchesArmChoice(d, choice)) continue;
        if (!weaponFitsLoadout(loadout, InventorySlot::k_arm, d.type)) continue;
        loadout.weapons[static_cast<std::size_t>(InventorySlot::k_arm)] = d.type;
        return true;
    }
    return false;
}

/// \brief One agent of the scenario: suit, team, arm and spawn x (y = 0, z = 1000 mm).
struct AgentSetup {
    suit::SuitType suit;
    std::uint8_t team;
    ArmChoice arm;
    std::int64_t x_mm;
};

constexpr std::array<AgentSetup, 6> k_setups = {
    AgentSetup{suit::SuitType::k_light, 1, ArmChoice::k_grapple, -6000},
    AgentSetup{suit::SuitType::k_medium, 2, ArmChoice::k_shock_grenade, -2500},
    AgentSetup{suit::SuitType::k_heavy, 1, ArmChoice::k_protector, 3000},
    AgentSetup{suit::SuitType::k_medium, 2, ArmChoice::k_ground_mine, 0},
    AgentSetup{suit::SuitType::k_light, 2, ArmChoice::k_default_grenade, 5500},
    AgentSetup{suit::SuitType::k_light, 1, ArmChoice::k_default_grenade, 7000},
};

/// \brief The two flag stands' x (y = 0, z = 0): team 2's under agent 5's spawn (a team-1 agent
///   that lands on it and grabs it), team 1's just beside it, so the carrier can capture.
constexpr std::int64_t k_team_2_stand_x_mm = 7000;
constexpr std::int64_t k_team_1_stand_x_mm = 7800;

/// \brief A third stand, team 1's, on the floor beside the seeded mine (same x) and off the lane
///   by more than the grab radius (y = 2000 mm), so no agent walking the lane touches it. Its flag
///   starts planted there (`k_dropped`), and the seeded mine's floor-level blast unearths it.
///   Listed after the other two stands, so a capture still reads team 1's first flag.
constexpr std::int64_t k_planted_stand_x_mm = 3000;
constexpr std::int64_t k_planted_stand_y_mm = 2000;

/// \brief The planted flag's starting return timer: longer than the seeded mine's arming time,
///   so the blast unearths it before it returns home.
constexpr NanosecondI64 k_planted_flag_return_ns = 5'000'000'000 * ns;

/// \brief Where a ground mine of the mine agent is seeded at tick 0 (y = 0, on the floor), near
///   the heavy agent's spawn, so it arms and is then triggered or destroyed.
constexpr std::int64_t k_seeded_mine_x_mm = 3000;

/// \brief The seeded mine's remaining arming time (1 s, a third of a placement's): it arms at
///   tick 100, before the first blast reaches it.
constexpr NanosecondI64 k_seeded_mine_arm_ns = 1'000'000'000 * ns;

/// \brief The seeded box's deployable id: the first id a fresh world mints.
constexpr std::uint64_t k_box_id = 1;

/// \brief The seeded mine's deployable id: the second id a fresh world mints, right after the box.
constexpr std::uint64_t k_seeded_mine_id = 2;

/// \brief The seeded marker turret's deployable id (the third minted) and x (y = 0, on the floor):
///   team 1's, owned by agent 0, between the spawns, so it turns onto and marks team-2 agents.
constexpr std::uint64_t k_seeded_marker_id = 3;
constexpr std::int64_t k_seeded_marker_x_mm = -1500;

/// \brief How long an unheld flag waits before it returns home, short enough that a return
///   happens inside the run.
constexpr NanosecondI64 k_flag_return_ns = 2'000'000'000 * ns;

/// \brief The grapple ball: a structure sphere floating high above the lane (y = 0) beyond the
///   wall, out of every round's path before `k_hostile_from_tick`. The grapple agent's hook
///   attaches to it over the wall; the band pulls the agent toward it and the rope wraps the wall's
///   near top edge on the way.
constexpr std::int64_t k_hook_ball_x_mm = -3000;
constexpr std::int64_t k_hook_ball_z_mm = 5000;
constexpr std::int64_t k_hook_ball_radius_mm = 500;

/// \brief The grapple agent's cast (release) tick.
constexpr int k_grapple_cast_tick = 408;

/// \brief The slot-switch cycle: melee and the four numbered slots.
constexpr std::array<InventorySlot, 5> k_slot_cycle = {
    InventorySlot::k_melee, InventorySlot::k_weapon_1, InventorySlot::k_weapon_2,
    InventorySlot::k_weapon_3, InventorySlot::k_weapon_4};

/// \brief The scenario map: `flatFloor` (16 m x 16 m at z = 0) plus a 0.6 m x 4 m x 3 m
///   structure wall at x = -4500 mm, the grapple ball (`k_hook_ball_x_mm`, `k_hook_ball_z_mm`,
///   `k_hook_ball_radius_mm`) and three flag stands: at `k_team_2_stand_x_mm`,
///   `k_team_1_stand_x_mm` and (`k_planted_stand_x_mm`, `k_planted_stand_y_mm`).
GameMap makeScenarioMap() {
    GameMap map = flatFloor();
    StructurePrimitive wall;
    wall.kind = StructureKind::k_box;
    wall.center_x_mm = -4500.0;
    wall.center_y_mm = 0.0;
    wall.center_z_mm = 1500.0;
    wall.half_x_mm = 300.0;
    wall.half_y_mm = 2000.0;
    wall.half_z_mm = 1500.0;
    map.structures.push_back(wall);
    StructurePrimitive ball;
    ball.kind = StructureKind::k_sphere;
    ball.center_x_mm = static_cast<double>(k_hook_ball_x_mm);
    ball.center_y_mm = 0.0;
    ball.center_z_mm = static_cast<double>(k_hook_ball_z_mm);
    ball.radius_mm = static_cast<double>(k_hook_ball_radius_mm);
    map.structures.push_back(ball);
    map.objectives.push_back(MapObjective{ObjectiveKind::k_flag_stand, 2,
                                          static_cast<double>(k_team_2_stand_x_mm), 0.0, 0.0});
    map.objectives.push_back(MapObjective{ObjectiveKind::k_flag_stand, 1,
                                          static_cast<double>(k_team_1_stand_x_mm), 0.0, 0.0});
    map.objectives.push_back(MapObjective{ObjectiveKind::k_flag_stand, 1,
                                          static_cast<double>(k_planted_stand_x_mm),
                                          static_cast<double>(k_planted_stand_y_mm), 0.0});
    return map;
}

/// \brief The initial world: one agent per `k_setups` entry (`agent_id` = its index), spawned by
///   `makeAgent` with its loadout, arm state and default slot set the way a spawn sets them; the
///   map's flags at home (returning after `k_flag_return_ns`) except the planted stand's, which
///   starts `k_dropped` on its stand with `k_planted_flag_return_ns` left; one seeded 1 m box
///   deployable at x = 1500 mm, one seeded ground mine of agent 3 at `k_seeded_mine_x_mm` and one
///   seeded marker turret of agent 0 at `k_seeded_marker_x_mm`.
WorldState makeInitialWorld(GameMap const& map) {
    WorldState w;
    w.rules.slice = Slice{};
    w.tick = tickFromNanos(0);
    for (std::size_t i = 0; i < k_setups.size(); ++i) {
        AgentSetup const& setup = k_setups[i];
        Loadout loadout{setup.suit, k_all_melee_weapons};
        for (std::size_t s = static_cast<std::size_t>(InventorySlot::k_weapon_1);
             s < k_inventory_slot_count; ++s) {
            loadout.weapons[s] = weapon::WeaponType::k_none;
        }
        for (WeaponPredicate pred : k_fired_kinds) placeFirstFitting(loadout, pred);
        EXPECT_TRUE(placeArm(loadout, setup.arm)) << "agent " << i;
        EXPECT_TRUE(validateLoadout(loadout)) << "agent " << i;

        PlayerState p = makeAgent(static_cast<double>(setup.x_mm), 1000.0,
                                  static_cast<std::uint64_t>(i), setup.suit);
        p.spawn.team_id = setup.team;
        p.spawn.loadout.weapons = loadout.weapons;
        p.spawn.arm_weapon = armWeapon(loadout);
        p.live.arm.item = armItemForWeapon(p.spawn.arm_weapon);
        p.live.arm.items_ready = armCapacity(setup.suit, p.live.arm.item);
        p.live.slots.current = defaultSpawnSlot(loadout.weapons);
        w.agents.push_back(p);
    }
    w.flags = initialFlags(map);
    w.rules.flag_return_ns = k_flag_return_ns;
    FlagState& planted_flag = w.flags.back();
    planted_flag.live.phase = FlagPhase::k_dropped;
    planted_flag.live.return_remaining_ns = k_planted_flag_return_ns;
    DeployableState box;
    box.spawn.id = w.next_deployable_id++;
    EXPECT_EQ(box.spawn.id, k_box_id);
    box.spawn.kind = DeployableKind::k_box;
    box.live.center =
        Vec3Point<ExactLength>{exactLengthFromMm(1500), 0 * mm, exactLengthFromMm(500)};
    box.spawn.half_extents =
        Vec3<ExactLength>{exactLengthFromMm(500), exactLengthFromMm(500), exactLengthFromMm(500)};
    box.live.hitpoints = 400;
    box.spawn.hitpoints_max = 400;
    w.deployables.push_back(box);
    DeployableState mine =
        placedDeployable(DeployableKind::k_mine, w.agents[3], 0,
                         Vec3Point<ExactLength>{exactLengthFromMm(k_seeded_mine_x_mm), 0 * mm,
                                                exactLengthFromMm(50)},
                         w.next_deployable_id++);
    EXPECT_EQ(mine.spawn.id, k_seeded_mine_id);
    mine.live.mine_arm_remaining_ns = k_seeded_mine_arm_ns;
    w.deployables.push_back(mine);
    DeployableState const marker = placedDeployable(
        DeployableKind::k_marker_turret, w.agents[0], 0,
        Vec3Point<ExactLength>{exactLengthFromMm(k_seeded_marker_x_mm), 0 * mm,
                               deployableHalfExtents(DeployableKind::k_marker_turret).z},
        w.next_deployable_id++);
    EXPECT_EQ(marker.spawn.id, k_seeded_marker_id);
    w.deployables.push_back(marker);
    return w;
}

/// \brief The input of the agent with setup index `id` at tick `t`: a pure function of both.
/// \detail Movement, jets, skis and jumps on staggered cycles; a fire edge every 37 ticks and the
///   fire level held the last 100 of every 151 ticks (long enough for every chaingun spin-up;
///   released over the first 51, so the seeded mine arms before the first chaingun burst);
///   a dash every 173; a slot switch every 97 cycling melee and the four numbered slots (so the
///   melee slot swings); the throw key held 60 of every 211 ticks (the arm's 0.5 s spin-up),
///   except the grapple agent, which holds it from tick 350 over the grapple's 0.5 s spin-up and
///   casts once on its release at `k_grapple_cast_tick`, aiming at the grapple ball's centre on
///   that tick; it holds fire from tick 350 until `k_hostile_from_tick`, so its own rounds
///   neither cut the rope nor blast it. The ground-mine agent never jets or
///   jumps, so it stays on the floor it places its mines on, and holds the throw key on the
///   unstaggered cycle (the first 60 of every 211 ticks from tick 0), on which one of its
///   placements stays on the floor past its tick. The shock-grenade agent never dashes:
///   a dash's overcharge outlasts the dash cycle
///   and would hold its arm inert for the rest of the run. Before `k_hostile_from_tick` every
///   agent aims high and down-slice (+x) so nobody dies before the grapple cast; from then on it
///   aims at the next agent's spawn at chest height, so agent-on-agent hits happen.
PlayerInputState scriptedInput(int t, std::size_t id) {
    int const a = static_cast<int>(id);
    PlayerInputState in;
    in.controls.tick = tickFromNanos(static_cast<std::int64_t>(t) * k_test_tick_ns);
    bool const rightward = ((t + 13 * a) / (40 + 9 * a)) % 2 == 0;
    in.controls.move_right = rightward;
    in.controls.move_left = !rightward;
    in.controls.jet_held = ((t + 7 * a) / 25) % 4 == 1;
    in.controls.thrust_z = in.controls.jet_held ? std::int8_t{1} : std::int8_t{0};
    in.controls.ski_held = ((t + 11 * a) / 60) % 3 == 2;
    in.controls.attach_held = in.controls.ski_held;
    in.intents.jump_pressed = (t + 5 * a) % 89 == 0;
    in.intents.dash_pressed = (t + 3 * a) % 173 == 0;
    in.intents.fire_pressed = (t + a) % 37 == 0;
    in.controls.fire_held = (t + a) % 151 >= 51;
    in.intents.throw_held = (t + 17 * a) % 211 < 60;
    bool const grapple_cast = k_setups[id].arm == ArmChoice::k_grapple && t == k_grapple_cast_tick;
    if (k_setups[id].arm == ArmChoice::k_grapple) {
        in.intents.throw_held = t >= 350 && t < k_grapple_cast_tick;
        if (t >= 350 && t < k_hostile_from_tick) {
            in.intents.fire_pressed = false;
            in.controls.fire_held = false;
        }
    }
    if (k_setups[id].arm == ArmChoice::k_shock_grenade) in.intents.dash_pressed = false;
    if (k_setups[id].arm == ArmChoice::k_ground_mine) {
        in.controls.jet_held = false;
        in.controls.thrust_z = 0;
        in.intents.jump_pressed = false;
        in.intents.dash_pressed = false;
        in.intents.throw_held = t % 211 < 60;
    }
    if ((t + 19 * a) % 97 == 0) {
        in.intents.select_slot = static_cast<std::uint8_t>(
            k_slot_cycle[static_cast<std::size_t>(((t + 19 * a) / 97)) % k_slot_cycle.size()]);
    }
    if (grapple_cast) {
        in.controls.aim_target = Vec3Point<ExactLength>{exactLengthFromMm(k_hook_ball_x_mm), 0 * mm,
                                                        exactLengthFromMm(k_hook_ball_z_mm)};
    } else if (t < k_hostile_from_tick) {
        in.controls.aim_target =
            Vec3Point<ExactLength>{exactLengthFromMm(k_setups[id].x_mm + 20000), 0 * mm,
                                   exactLengthFromMm(12000 + 4000 * ((t / 50) % 3))};
    } else {
        std::size_t const target = (id + 1) % k_setups.size();
        in.controls.aim_target = Vec3Point<ExactLength>{exactLengthFromMm(k_setups[target].x_mm),
                                                        0 * mm, exactLengthFromMm(900)};
    }
    return in;
}

/// \brief Folds `bytes` into the FNV-1a 64 `hash`.
std::uint64_t foldFnv1a(std::uint64_t hash, std::vector<std::byte> const& bytes) {
    for (std::byte const b : bytes) {
        hash ^= static_cast<std::uint64_t>(b);
        hash *= k_fnv_prime;
    }
    return hash;
}

/// \brief The run's hash and which scenario actions were observed at least once.
struct RunResult {
    std::uint64_t hash = k_fnv_offset_basis;
    std::array<bool, k_fired_kinds.size()> fired{};
    bool thrown_grenade = false;
    bool grapple_cast = false;
    bool grapple_attached = false;
    bool grapple_wrapped = false;
    bool protector_placed = false;
    bool marker_turned = false;
    bool marker_marked = false;
    bool mine_placed = false;
    bool dashed = false;
    bool melee_swung = false;
    bool flag_left_home = false;
    bool flag_flying = false;
    bool flag_dropped = false;
    bool flag_unearthed = false;
    bool flag_returned = false;
    bool flag_captured = false;
    bool shock_hit = false;
    bool mine_armed = false;
    bool mine_gone = false;
    bool agent_damaged = false;
    bool box_damaged = false;
};

/// \brief Runs the scenario for `k_ticks` ticks, hashing every tick's serialized state.
/// \detail Each tick's inputs are keyed by each live agent's `agent_id` (its setup index), not
///   its position in `WorldState::agents`, so a death (which erases the agent) never shifts a
///   survivor onto another agent's script.
RunResult run() {
    GameMap const map = makeScenarioMap();
    WorldState world = makeInitialWorld(map);
    RunResult result;
    for (int t = 0; t < k_ticks; ++t) {
        WorldInput input;
        for (PlayerState const& agent : world.agents) {
            input.agent_inputs.emplace_back(
                scriptedInput(t, static_cast<std::size_t>(agent.spawn.agent_id)));
        }
        std::vector<std::uint64_t> mines_before;
        for (DeployableState const& d : world.deployables) {
            if (d.spawn.kind == DeployableKind::k_mine) mines_before.push_back(d.spawn.id);
        }
        std::vector<FlagPhase> flag_phases_before;
        for (FlagState const& flag : world.flags) flag_phases_before.push_back(flag.live.phase);
        bool flag_grappled = false;
        WorldStepEvents events;
        world = stepWorld(world, input, map, nullptr, &events);
        for (PlayerState const& agent : world.agents) {
            if (agent.live.grapple.target == GrappleTargetKind::k_flag) flag_grappled = true;
        }
        // The planted stand's flag is the last; the stand flags before it are the ones the agents
        // touch, drop, throw and return.
        std::size_t const planted = world.flags.size() - 1;
        bool seeded_mine_blew = false;
        for (ExplosionEvent const& e : events.explosions) {
            if (e.projectile_id == deployableProjectileId(k_seeded_mine_id, 0)) {
                seeded_mine_blew = true;
            }
        }
        if (!flag_grappled && seeded_mine_blew &&
            flag_phases_before[planted] == FlagPhase::k_dropped &&
            world.flags[planted].live.phase == FlagPhase::k_flying) {
            result.flag_unearthed = true;
        }
        bool timer_return = false;
        for (FlagEvent const& e : events.flags) {
            if (e.kind == FlagEventKind::k_captured) result.flag_captured = true;
            if (e.kind == FlagEventKind::k_returned) timer_return = true;
        }
        for (std::size_t f = 0; f < planted; ++f) {
            if (timer_return && flag_phases_before[f] != FlagPhase::k_home &&
                world.flags[f].live.phase == FlagPhase::k_home) {
                result.flag_returned = true;
            }
        }
        for (DeployableDamageEvent const& e : events.deployable_damage) {
            if (e.deployable_id == k_box_id) result.box_damaged = true;
        }
        for (DamageEvent const& e : events.damage) {
            if (weapon::payload(e.weapon) == weapon::PayloadType::k_shock) result.shock_hit = true;
        }
        for (std::uint64_t const id : mines_before) {
            bool still = false;
            for (DeployableState const& d : world.deployables) still = still || d.spawn.id == id;
            if (!still) result.mine_gone = true;
        }
        result.hash = foldFnv1a(
            result.hash,
            serializeWorldState(world, SnapshotSections::k_full | SnapshotSections::k_loadouts));
        for (ProjectileState const& p : world.projectiles) {
            for (std::size_t k = 0; k < k_fired_kinds.size(); ++k) {
                if (k_fired_kinds[k](p.spawn.weapon)) result.fired[k] = true;
            }
            if (weapon::isArmThrowable(p.spawn.weapon)) result.thrown_grenade = true;
        }
        for (PlayerState const& agent : world.agents) {
            if (agent.live.grapple.phase != GrapplePhase::k_idle) {
                result.grapple_cast = true;
            }
            if (agent.live.grapple.phase == GrapplePhase::k_attached) {
                result.grapple_attached = true;
                if (agent.live.grapple.pivot_count > 0) result.grapple_wrapped = true;
            }
            if (toNanos(agent.live.melee.swing_remaining_ns) > 0) result.melee_swung = true;
            if (agent.live.vitals.last_damage.has_value()) result.agent_damaged = true;
        }
        for (PresentationSample const& sample : events.presentation) {
            if (sample.dashed) result.dashed = true;
            if (sample.shield_blocked) result.agent_damaged = true;
        }
        for (DeployableState const& d : world.deployables) {
            if (d.spawn.kind == DeployableKind::k_protector_turret) result.protector_placed = true;
            if (d.spawn.id == k_seeded_marker_id && d.live.aim_yaw_rate != 0)
                result.marker_turned = true;
            if (d.spawn.id == k_seeded_marker_id && d.live.marked_agent.has_value()) {
                result.marker_marked = true;
            }
            if (d.spawn.kind == DeployableKind::k_mine && d.spawn.id != k_seeded_mine_id) {
                result.mine_placed = true;
            }
            if (d.spawn.kind == DeployableKind::k_mine && d.live.mine_armed)
                result.mine_armed = true;
            if (d.spawn.kind == DeployableKind::k_box && d.live.hitpoints < d.spawn.hitpoints_max) {
                result.box_damaged = true;
            }
        }
        for (std::size_t f = 0; f < planted; ++f) {
            FlagPhase const phase = world.flags[f].live.phase;
            if (phase != FlagPhase::k_home) result.flag_left_home = true;
            if (phase == FlagPhase::k_flying) result.flag_flying = true;
            if (phase == FlagPhase::k_dropped) result.flag_dropped = true;
        }
    }
    return result;
}

// ISSUE 26-09-27-02 Kernel-identity scenario coverage holes
TEST(KernelIdentityTest, ScenarioHashMatchesCommittedHash) {
    RunResult const first = run();
    EXPECT_TRUE(first.fired[0]) << "no disc fired";
    EXPECT_TRUE(first.fired[1]) << "no chaingun fired";
    EXPECT_TRUE(first.fired[2]) << "no grenade launcher fired";
    EXPECT_TRUE(first.fired[3]) << "no shotgun fired";
    EXPECT_TRUE(first.fired[4]) << "no boom blaster fired";
    EXPECT_TRUE(first.thrown_grenade) << "no arm grenade thrown";
    EXPECT_TRUE(first.grapple_cast) << "no grapple cast";
    EXPECT_TRUE(first.grapple_attached) << "no rope attached";
    EXPECT_TRUE(first.grapple_wrapped) << "no attached rope wrapped a structure";
    EXPECT_TRUE(first.protector_placed) << "no protector placed";
    EXPECT_TRUE(first.marker_turned) << "the seeded marker never turned";
    EXPECT_TRUE(first.marker_marked) << "the seeded marker never marked an agent";
    EXPECT_TRUE(first.mine_placed) << "no mine placed besides the seeded one";
    EXPECT_TRUE(first.dashed) << "no dash";
    EXPECT_TRUE(first.melee_swung) << "no melee swing";
    EXPECT_TRUE(first.flag_left_home) << "no flag touched";
    EXPECT_TRUE(first.flag_flying) << "no flag flying";
    EXPECT_TRUE(first.flag_dropped) << "no flag dropped";
    EXPECT_TRUE(first.flag_unearthed) << "no planted flag unearthed by a blast";
    EXPECT_TRUE(first.flag_returned) << "no flag returned";
    EXPECT_TRUE(first.flag_captured) << "no flag captured";
    EXPECT_TRUE(first.shock_hit) << "no shock-payload damage";
    EXPECT_TRUE(first.mine_armed) << "no mine armed";
    EXPECT_TRUE(first.mine_gone) << "no mine triggered or destroyed";
    EXPECT_TRUE(first.agent_damaged) << "no agent damaged";
    EXPECT_TRUE(first.box_damaged) << "box never damaged";
    EXPECT_EQ(first.hash, k_kernel_identity_hash)
        << "computed kernel identity hash: 0x" << std::hex << first.hash;
    if (first.hash != k_kernel_identity_hash) {
        // A second run tells nondeterminism apart from a deliberate kernel change.
        EXPECT_EQ(run().hash, first.hash) << "the scenario is not reproducible: two runs differ";
    }
}

constexpr std::uint64_t k_ski_lock_identity_hash = 0xfb37eaff72c91d7aULL;

constexpr std::array<suit::SuitType, 3> k_ski_suits = {
    suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy};
constexpr std::array<std::int64_t, 3> k_ski_lane_y_mm = {-70'000, -20'000, 30'000};
constexpr double k_ski_slab_top_mm = 4000.0;
constexpr double k_ski_face_x_mm = 6000.0;
constexpr int k_ski_ticks = 450;
constexpr int k_ski_gate_ticks = 10;
constexpr int k_ski_climb_from = 110;
constexpr int k_ski_descend_from = 160;
constexpr int k_ski_coast_from = 260;
constexpr int k_ski_jump_tick = 350;
constexpr std::uint16_t k_ski_yaw_into_wall = 0;
constexpr std::uint16_t k_ski_yaw_along_wall = 16384;
constexpr std::uint16_t k_ski_yaw_away = 32768;

/// \brief A 160 m square map with flat layers at 0, 3000 and 4000 mm, a pair-bounded slab
/// between the upper two inside a polygon footprint, a wall region standing on the slab with its
/// -x face at x = 6000 mm, and one void shaft through the slab per lane.
GameMap makeSkiLockMap() {
    constexpr std::uint32_t k_n = 81;
    constexpr double k_cell = 2000.0;
    GameMap map;
    map_fixtures_detail::initExtent(&map, k_n, k_n, k_cell);
    for (double const h : {0.0, 3000.0, k_ski_slab_top_mm}) {
        map.layers.push_back(
            map_fixtures_detail::buildLayer(k_n, k_n, k_cell, [h](double, double) { return h; }));
    }
    map.layers[1].pair_bounded = true;

    Region footprint;
    footprint.shape = RegionShape::k_polygon;
    footprint.sign = RegionSign::k_solid;
    footprint.extent = RegionExtent::k_layer_gap;
    footprint.base_layer = 1;
    footprint.first_point = static_cast<std::uint32_t>(map.region_points.size());
    footprint.point_count = 4;
    map.region_points.push_back(RegionPoint{-30'000.0, -78'000.0});
    map.region_points.push_back(RegionPoint{40'000.0, -78'000.0});
    map.region_points.push_back(RegionPoint{40'000.0, 78'000.0});
    map.region_points.push_back(RegionPoint{-30'000.0, 78'000.0});
    map.regions.push_back(footprint);

    Region wall;
    wall.shape = RegionShape::k_wall;
    wall.sign = RegionSign::k_solid;
    wall.extent = RegionExtent::k_layer_offset;
    wall.base_layer = 2;
    wall.z_min_mm = 0.0;
    wall.z_max_mm = 8000.0;
    wall.half_width_mm = 200.0;
    wall.ax_mm = k_ski_face_x_mm + wall.half_width_mm;
    wall.ay_mm = -76'000.0;
    wall.bx_mm = wall.ax_mm;
    wall.by_mm = 76'000.0;
    map.regions.push_back(wall);

    for (std::int64_t const lane : k_ski_lane_y_mm) {
        Region shaft;
        shaft.shape = RegionShape::k_circle;
        shaft.sign = RegionSign::k_void;
        shaft.extent = RegionExtent::k_layer_gap;
        shaft.base_layer = 1;
        shaft.center_x_mm = 1000.0;
        shaft.center_y_mm = static_cast<double>(lane) + 35'000.0;
        shaft.radius_mm = 3000.0;
        map.regions.push_back(shaft);
    }
    buildRegionIndex(&map);
    return map;
}

/// \brief The ski-lock scenario's agent for `suit`: full armor and energy, in the wall's fade
/// band on the slab one lock height plus 800 mm above its top, moving along +y.
PlayerState makeSkiLockAgent(std::uint64_t id, suit::SuitType suit, std::int64_t lane_y_mm) {
    namespace si = mp_units::si::unit_symbols;
    Length const radius = suitCapsule(suit).radiusMm();
    double const x_mm = k_ski_face_x_mm - radius.numerical_value_in(si::mm) -
                        Length{k_ski_layer}.numerical_value_in(si::mm) -
                        Length{k_ski_layer_ramp}.numerical_value_in(si::mm) / 2.0;
    double const z_mm =
        k_ski_slab_top_mm + skiLockMinHeight(radius).numerical_value_in(si::mm) + 800.0;
    PlayerState p;
    p.spawn.agent_id = id;
    p.spawn.suit_type = suit;
    p.live.vitals.armor = suit::describe(suit).armor;
    p.live.vitals.energy = suit::describe(suit).energy;
    p.live.body.position =
        Vec3Point<ExactLength>{exactLengthFromMm(std::llround(x_mm)), exactLengthFromMm(lane_y_mm),
                               exactLengthFromMm(std::llround(z_mm))};
    p.live.body.prev_position = p.live.body.position;
    p.live.body.velocity =
        Vec3<ExactSpeed>{0 * si::mm / si::s, 8000 * si::mm / si::s, 0 * si::mm / si::s};
    return p;
}

/// \brief The ski-lock scenario's input for tick `t`: ski held throughout; attach held up to and
/// including the jump tick; view into the wall for the first ticks, then along +y with a climb, a
/// descent and a coast; a jump press on the jump tick; released and facing -x afterwards.
PlayerInputState skiLockInput(int t) {
    PlayerInputState in;
    in.controls.tick = tickFromNanos(static_cast<std::int64_t>(t + 1) * k_physics_tick_ns);
    in.controls.ski_held = true;
    if (t <= k_ski_jump_tick) {
        in.controls.attach_held = true;
        in.controls.view_yaw = t < k_ski_gate_ticks ? k_ski_yaw_into_wall : k_ski_yaw_along_wall;
        if (t >= k_ski_climb_from && t < k_ski_descend_from) in.controls.move_right = true;
        if (t >= k_ski_descend_from && t < k_ski_coast_from) in.controls.move_left = true;
        if (t == k_ski_jump_tick) in.intents.jump_pressed = true;
    } else {
        in.controls.view_yaw = k_ski_yaw_away;
    }
    return in;
}

/// \brief What one agent of the ski-lock scenario did, one flag per manoeuvre.
struct SkiLockFlags {
    bool gate_refused = true;
    bool face_in_gate = false;
    bool locked = false;
    bool fade_band = false;
    bool costed_lock = false;
    bool climbed = false;
    bool on_line = false;
    bool jumped_off = false;
    bool skied_after = false;
    bool in_shaft = false;
    double z_before_climb_mm = 0.0;
    double z_after_climb_mm = 0.0;
};

/// \brief The ski-lock scenario's folded hash, per-suit flags and surviving agent count.
struct SkiLockResult {
    std::uint64_t hash = k_fnv_offset_basis;
    std::array<SkiLockFlags, 3> flags;
    std::size_t alive = 0;
};

/// \brief The agent of `w` with `agent_id` `id`; the first agent if none matches.
PlayerState const& agentById(WorldState const& w, std::uint64_t id) {
    for (PlayerState const& a : w.agents) {
        if (a.spawn.agent_id == id) return a;
    }
    return w.agents.front();
}

/// \brief The feet position of `p` as a floating-point vector.
Vec3<Length> feetOf(PlayerState const& p) {
    return Vec3<Length>{Length{p.live.body.position.x}, Length{p.live.body.position.y},
                        Length{p.live.body.position.z}};
}

/// \brief Runs the ski-lock scenario for `k_ski_ticks` ticks through `stepWorld`, folding every
/// tick's serialized state into one FNV-1a 64 hash and collecting the observation flags.
SkiLockResult runSkiLock() {
    namespace si = mp_units::si::unit_symbols;
    GameMap const map = makeSkiLockMap();
    WorldState world;
    world.rules.constraint = freeHeading();
    for (std::size_t i = 0; i < k_ski_suits.size(); ++i) {
        world.agents.push_back(makeSkiLockAgent(i, k_ski_suits[i], k_ski_lane_y_mm[i]));
    }
    double const layer_mm = Length{k_ski_layer}.numerical_value_in(si::mm);
    double const ramp_mm = Length{k_ski_layer_ramp}.numerical_value_in(si::mm);
    SkiLockResult result;
    for (int t = 0; t < k_ski_ticks; ++t) {
        WorldState const before = world;
        WorldInput input;
        for (std::size_t i = 0; i < world.agents.size(); ++i) {
            input.agent_inputs.emplace_back(skiLockInput(t));
        }
        world = stepWorld(world, input, map);
        result.hash = foldFnv1a(
            result.hash,
            serializeWorldState(world, SnapshotSections::k_full | SnapshotSections::k_loadouts));
        for (std::size_t i = 0; i < k_ski_suits.size(); ++i) {
            PlayerState const& prev = agentById(before, i);
            PlayerState const& now = agentById(world, i);
            SkiLockFlags& f = result.flags[i];
            Length const radius = suitCapsule(k_ski_suits[i]).radiusMm();
            SkiSurface const surface = skiSurface(map, map.structures, feetOf(prev),
                                                  suitCapsule(k_ski_suits[i]), skiUp(prev));
            double const d = surface.distance.numerical_value_in(si::mm);
            if (surface.found && d > layer_mm && d < layer_mm + ramp_mm) f.fade_band = true;
            if (t < k_ski_gate_ticks) {
                if (now.live.body.ski_locked) f.gate_refused = false;
                if (surface.found && isSkiLockFace(surface.normal, skiUp(prev))) {
                    f.face_in_gate = true;
                }
            }
            if (now.live.body.ski_locked) {
                f.locked = true;
                if (now.live.vitals.energy < prev.live.vitals.energy) f.costed_lock = true;
                if (skiLockBoardClearance(map, feetOf(now), now.live.body.ski_normal, radius)
                        .numerical_value_in(si::mm) < 1.0) {
                    f.on_line = true;
                }
            }
            double const z =
                static_cast<double>(now.live.body.position.z.numerical_value_in(si::mm));
            if (t == k_ski_climb_from - 1) f.z_before_climb_mm = z;
            if (t == k_ski_descend_from - 1) f.z_after_climb_mm = z;
            if (t == k_ski_jump_tick && prev.live.body.ski_locked && !now.live.body.ski_locked &&
                now.live.body.velocity.x < prev.live.body.velocity.x - 500 * si::mm / si::s) {
                f.jumped_off = true;
            }
            if (t > k_ski_jump_tick) {
                if (now.live.body.skiing && !now.live.body.ski_locked) f.skied_after = true;
                if (z < k_ski_slab_top_mm - 1.0) f.in_shaft = true;
            }
        }
    }
    for (SkiLockFlags& f : result.flags) {
        f.climbed = f.z_after_climb_mm > f.z_before_climb_mm + 100.0;
    }
    result.alive = world.agents.size();
    return result;
}

TEST(KernelIdentityTest, SkiLockScenarioHashMatchesCommittedHash) {
    SkiLockResult const first = runSkiLock();
    for (std::size_t i = 0; i < k_ski_suits.size(); ++i) {
        SkiLockFlags const& f = first.flags[i];
        EXPECT_TRUE(f.gate_refused) << "suit " << i << " locked while looking into the wall";
        EXPECT_TRUE(f.face_in_gate) << "suit " << i << " found no lock face at the gate";
        EXPECT_TRUE(f.locked) << "suit " << i << " never locked";
        EXPECT_TRUE(f.fade_band) << "suit " << i << " never entered the fade band";
        EXPECT_TRUE(f.costed_lock) << "suit " << i << " never paid for a lock";
        EXPECT_TRUE(f.climbed) << "suit " << i << " did not climb";
        EXPECT_TRUE(f.on_line) << "suit " << i << " never reached the lock line";
        EXPECT_TRUE(f.jumped_off) << "suit " << i << " did not jump off the lock";
        EXPECT_TRUE(f.skied_after) << "suit " << i << " did not ski after the jump";
        EXPECT_TRUE(f.in_shaft) << "suit " << i << " did not fall into the shaft";
    }
    EXPECT_EQ(first.alive, k_ski_suits.size());
    EXPECT_EQ(first.hash, k_ski_lock_identity_hash)
        << "computed ski lock identity hash: 0x" << std::hex << first.hash;
    if (first.hash != k_ski_lock_identity_hash) {
        // A second run tells nondeterminism apart from a deliberate kernel change.
        EXPECT_EQ(runSkiLock().hash, first.hash)
            << "the ski lock scenario is not reproducible: two runs differ";
    }
}

}  // namespace
}  // namespace unbound
