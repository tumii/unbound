/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// End to end through stepWorld: six agents on and beside the highest broad base of katabatic_t2
// run, jet, ski, jump, fire discs at its roof and cast the grapple at it, with a seeded mine and
// box on the roof. The same run on a copy of the map whose structure grid is cleared must serialize
// to the same bytes on every tick.

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <utility>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/physics/deployable_step.hpp"
#include "src/unbound/physics/flag.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/sync/serialization.hpp"
#include "src/unbound/testing/net_test_util.hpp"
#include "src/unbound/testing/structure_fixtures.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/structure_contains.hpp"
#include "src/unbound/world/structure_grid.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/types.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/arm.hpp"
#include "unbound/game/arm_item.hpp"
#include "unbound/game/deployable.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/rules.hpp"
#include "unbound/structure/structure_primitive.hpp"

namespace unbound {
namespace {

constexpr int k_ticks = 600;

double topOf(StructurePrimitive const& s) { return s.center_z_mm + s.half_z_mm; }

Vec3Point<ExactLength> pointMm(double x, double y, double z) {
    return Vec3Point<ExactLength>{exactLengthFromMm(std::llround(x)),
                                  exactLengthFromMm(std::llround(y)),
                                  exactLengthFromMm(std::llround(z))};
}

bool isDisc(weapon::WeaponType t) {
    return weapon::projectile(t) == weapon::ProjectileType::k_disc;
}

/// \brief A loadout for `suit` holding the first disc launcher that fits and, in the arm slot,
///   the grapple when it fits; melee everywhere else.
Loadout scenarioLoadout(suit::SuitType suit) {
    Loadout loadout{suit, k_all_melee_weapons};
    for (std::size_t s = static_cast<std::size_t>(InventorySlot::k_weapon_1);
         s < k_inventory_slot_count; ++s) {
        loadout.weapons[s] = weapon::WeaponType::k_none;
    }
    bool disc_placed = false;
    for (weapon::WeaponDescription const& d : weapon::k_weapons) {
        if (disc_placed || !isDisc(d.type)) continue;
        for (std::size_t i = static_cast<std::size_t>(InventorySlot::k_weapon_1);
             i <= static_cast<std::size_t>(InventorySlot::k_weapon_4) && !disc_placed; ++i) {
            if (!weaponFitsLoadout(loadout, static_cast<InventorySlot>(i), d.type)) continue;
            loadout.weapons[i] = d.type;
            disc_placed = true;
        }
    }
    for (weapon::WeaponDescription const& d : weapon::k_weapons) {
        if (armItemForWeapon(d.type) != ArmItem::k_grapple) continue;
        if (!weaponFitsLoadout(loadout, InventorySlot::k_arm, d.type)) continue;
        loadout.weapons[static_cast<std::size_t>(InventorySlot::k_arm)] = d.type;
        break;
    }
    return loadout;
}

/// \brief The smallest half extent (mm) of a roof the scene stands agents on: the roof agents
///   spawn half of it from the centre, so a capsule there keeps a margin to the edge.
constexpr double k_min_roof_half_mm = 4000.0;

struct Scene {
    std::size_t base = 0;
    double cx = 0.0;
    double cy = 0.0;
    double top = 0.0;
    double mid_z = 0.0;
    double footprint = 0.0;  // the roof covers every point this close to its centre
    double inner = 0.0;      // half of footprint: where the roof agents spawn
    double outer = 0.0;      // a horizontal distance from the centre that clears the base
};

/// \brief The scene laid out around `map.structures[i]`.
Scene sceneAround(GameMap const& map, std::size_t i) {
    Scene sc;
    sc.base = i;
    StructurePrimitive const& b = map.structures[i];
    sc.cx = b.center_x_mm;
    sc.cy = b.center_y_mm;
    sc.top = topOf(b);
    sc.mid_z = b.center_z_mm;
    sc.footprint = std::min(b.half_x_mm, b.half_y_mm);
    sc.inner = sc.footprint / 2.0;
    sc.outer = std::hypot(b.half_x_mm, b.half_y_mm) + 2000.0;
    return sc;
}

constexpr int k_agent_count = 6;

/// \brief Agent `i`'s spawn (x, y) in mm: even agents on the roof, odd ones beside the base.
std::pair<double, double> spawnXy(Scene const& sc, int i) {
    double const angle = static_cast<double>(i) * 1.047;
    double const reach = i % 2 == 0 ? sc.inner : sc.outer;
    return {sc.cx + reach * std::cos(angle), sc.cy + reach * std::sin(angle)};
}

/// \brief Whether no structure of `map` contains any point from 0.1 m to 2 m above the roof
///   top at an agent spawn or at the seeded box and mine, so the agents start on the roof and
///   beside the base in the open, not inside something built on or next to it.
bool sceneIsClear(GameMap const& map, Scene const& sc) {
    std::vector<std::pair<double, double>> xy;
    for (int i = 0; i < k_agent_count; ++i) xy.push_back(spawnXy(sc, i));
    xy.emplace_back(sc.cx + sc.inner / 2.0, sc.cy);
    xy.emplace_back(sc.cx - sc.inner / 2.0, sc.cy);
    for (auto [x, y] : xy) {
        for (double dz : {100.0, 1000.0, 2000.0}) {
            for (StructurePrimitive const& s : map.structures) {
                if (structureContainsPoint(s, Vec3<double>{x, y, sc.top + dz})) return false;
            }
        }
    }
    return true;
}

/// \brief The index of the plain box (testing::isPlainBox) of `map.structures` with both
///   horizontal half extents >= k_min_roof_half_mm, a clear scene around it (sceneIsClear) and
///   the greatest top, the lowest index on a tie; `std::nullopt` when the map has none.
std::optional<std::size_t> highestBroadPlainBox(GameMap const& map) {
    std::optional<std::size_t> best;
    for (std::size_t i = 0; i < map.structures.size(); ++i) {
        StructurePrimitive const& s = map.structures[i];
        if (!testing::isPlainBox(s)) continue;
        if (std::min(s.half_x_mm, s.half_y_mm) < k_min_roof_half_mm) continue;
        if (best && topOf(s) <= topOf(map.structures[*best])) continue;
        if (sceneIsClear(map, sceneAround(map, i))) best = i;
    }
    return best;
}

Scene sceneOf(GameMap const& map) {
    std::optional<std::size_t> const base = highestBroadPlainBox(map);
    EXPECT_TRUE(base.has_value());
    return sceneAround(map, base.value_or(0));
}

constexpr std::array<suit::SuitType, k_agent_count> k_suits = {
    suit::SuitType::k_light,  suit::SuitType::k_light, suit::SuitType::k_medium,
    suit::SuitType::k_medium, suit::SuitType::k_heavy, suit::SuitType::k_heavy};

WorldState initialWorld(GameMap const& map, Scene const& sc) {
    WorldState w;
    w.rules.constraint = freeHeading();
    w.tick = tickFromNanos(0);
    for (std::size_t i = 0; i < k_suits.size(); ++i) {
        // Even agents on the roof, odd ones beside the base at roof height.
        auto const [x, y] = spawnXy(sc, static_cast<int>(i));
        PlayerState p = makeAgent(x, sc.top, static_cast<std::uint64_t>(i), k_suits[i]);
        p.live.body.position = pointMm(x, y, sc.top);
        p.live.body.prev_position = p.live.body.position;
        Loadout const loadout = scenarioLoadout(k_suits[i]);
        EXPECT_TRUE(validateLoadout(loadout)) << "agent " << i;
        p.spawn.team_id = static_cast<std::uint8_t>(1 + i % 2);
        p.spawn.loadout.weapons = loadout.weapons;
        p.spawn.arm_weapon = armWeapon(loadout);
        p.live.arm.item = armItemForWeapon(p.spawn.arm_weapon);
        p.live.arm.items_ready = armCapacity(k_suits[i], p.live.arm.item);
        p.live.slots.current = defaultSpawnSlot(loadout.weapons);
        w.agents.push_back(p);
    }
    w.flags = initialFlags(map);
    DeployableState box;
    box.spawn.id = w.next_deployable_id++;
    box.spawn.kind = DeployableKind::k_box;
    box.live.center = pointMm(sc.cx + sc.inner / 2.0, sc.cy, sc.top + 500.0);
    box.spawn.half_extents =
        Vec3<ExactLength>{exactLengthFromMm(500), exactLengthFromMm(500), exactLengthFromMm(500)};
    box.live.hitpoints = 400;
    box.spawn.hitpoints_max = 400;
    w.deployables.push_back(box);
    w.deployables.push_back(placedDeployable(DeployableKind::k_mine, w.agents[0], 0,
                                             pointMm(sc.cx - sc.inner / 2.0, sc.cy, sc.top + 50.0),
                                             w.next_deployable_id++));
    return w;
}

/// \brief Agent `id`'s input at tick `t`: a pure function of both. Runs forward and back while
///   turning, jets, skis and jumps on staggered cycles, fires a disc at the roof every 37 ticks,
///   and holds the throw key 60 of every 200 ticks with the aim on the base's side, so the
///   grapple casts on each release.
PlayerInputState scriptedInput(int t, std::size_t id, Scene const& sc) {
    int const a = static_cast<int>(id);
    PlayerInputState in;
    in.controls.tick = tickFromNanos(static_cast<std::int64_t>(t) * k_test_tick_ns);
    bool const forward = ((t + 13 * a) / (40 + 9 * a)) % 2 == 0;
    in.controls.move_forward = forward;
    in.controls.move_back = !forward;
    in.controls.move_right = ((t + 5 * a) / 70) % 3 == 1;
    in.controls.view_yaw = static_cast<std::uint16_t>((t * 97 + a * 10923) & 0xFFFF);
    in.controls.jet_held = ((t + 7 * a) / 25) % 4 == 1;
    in.controls.thrust_z = in.controls.jet_held ? std::int8_t{1} : std::int8_t{0};
    in.controls.ski_held = ((t + 11 * a) / 60) % 3 == 2;
    in.controls.attach_held = in.controls.ski_held;
    in.intents.jump_pressed = (t + 5 * a) % 89 == 0;
    in.intents.fire_pressed = (t + a) % 37 == 0;
    bool const casting = (t + 23 * a) % 200 < 60;
    in.intents.throw_held = casting;
    in.controls.aim_target = casting ? pointMm(sc.cx + sc.outer - 2000.0, sc.cy, sc.mid_z)
                                     : pointMm(sc.cx, sc.cy, sc.top);
    return in;
}

/// \brief Whether `p` stands on the roof: within its footprint, at its top.
bool onRoof(PlayerState const& p, Scene const& sc) {
    double const x = static_cast<double>(p.live.body.position.x.numerical_value_in(mm));
    double const y = static_cast<double>(p.live.body.position.y.numerical_value_in(mm));
    double const z = static_cast<double>(p.live.body.position.z.numerical_value_in(mm));
    return std::hypot(x - sc.cx, y - sc.cy) < sc.footprint && z >= sc.top - 5.0 &&
           z <= sc.top + 50.0;
}

TEST(StructureGridSmokeTest, AGriddedAndAGridClearedMapStepTheSameStateEveryTick) {
    GameMap const map = loadMap("maps/katabatic_t2.map.ubd");
    ASSERT_TRUE(structureGridCovers(map.structure_grid, map.structures.size()));
    GameMap cleared = map;
    cleared.structure_grid = StructureGrid{};
    ASSERT_FALSE(structureGridCovers(cleared.structure_grid, cleared.structures.size()));

    Scene const sc = sceneOf(map);
    ASSERT_TRUE(testing::isPlainBox(map.structures[sc.base]));
    WorldState gridded = initialWorld(map, sc);
    WorldState plain = initialWorld(cleared, sc);

    bool stood_on_roof = false;
    bool disc_fired = false;
    bool grapple_cast = false;
    for (int t = 0; t < k_ticks; ++t) {
        WorldInput input;
        for (PlayerState const& agent : gridded.agents) {
            input.agent_inputs.emplace_back(
                scriptedInput(t, static_cast<std::size_t>(agent.spawn.agent_id), sc));
        }
        gridded = stepWorld(gridded, input, map);
        plain = stepWorld(plain, input, cleared);
        ASSERT_EQ(
            serializeWorldState(gridded, SnapshotSections::k_full | SnapshotSections::k_loadouts),
            serializeWorldState(plain, SnapshotSections::k_full | SnapshotSections::k_loadouts))
            << "tick " << t;
        for (PlayerState const& agent : gridded.agents) {
            if (t > 10 && onRoof(agent, sc)) stood_on_roof = true;
            if (agent.live.grapple.phase != GrapplePhase::k_idle) grapple_cast = true;
        }
        for (ProjectileState const& p : gridded.projectiles) {
            if (isDisc(p.spawn.weapon)) disc_fired = true;
        }
    }
    // The run exercises the gridded queries: support on the roof, the projectile sweep and the
    // rope.
    EXPECT_TRUE(stood_on_roof) << "no agent stood on the roof";
    EXPECT_TRUE(disc_fired) << "no disc fired";
    EXPECT_TRUE(grapple_cast) << "no grapple cast";
}

}  // namespace
}  // namespace unbound
