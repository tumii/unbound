#include "src/unbound/app/ballistic_tilt.hpp"

#include <gtest/gtest.h>

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <optional>
#include <vector>

#include "src/unbound/core/angle.hpp"
#include "src/unbound/core/units.hpp"
#include "src/unbound/physics/agent_action.hpp"
#include "src/unbound/physics/agent_input.hpp"
#include "src/unbound/physics/ballistic_aim.hpp"
#include "src/unbound/physics/events.hpp"
#include "src/unbound/physics/movement_constraint.hpp"
#include "src/unbound/physics/physics_world.hpp"
#include "src/unbound/physics/sim_constants.hpp"
#include "src/unbound/physics/state.hpp"
#include "src/unbound/physics/weapon_pose.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/render/renderer_api.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/loadout.hpp"

// Playtest fixup after PLAN-laser-ballistic-aim: which agents' large weapons are drawn tilted
// (ballisticTilts), the once-per-tick cache, and the crosshair's launch elevation.
namespace unbound::app {
namespace {

using namespace mp_units::si::unit_symbols;  // NOLINT(build/namespaces)
using weapon::WeaponType;

constexpr std::uint64_t k_heavy_id = 5;
constexpr std::uint64_t k_light_id = 9;
constexpr auto k_w4 = InventorySlot::k_weapon_4;

GameMap wideFlatFloor() {
    constexpr std::uint32_t k_n = 81;
    constexpr double k_cell = 2000.0;
    GameMap map;
    map_fixtures_detail::initExtent(&map, k_n, k_n, k_cell);
    map.layers.push_back(
        map_fixtures_detail::buildLayer(k_n, k_n, k_cell, [](double, double) { return 0.0; }));
    buildRegionIndex(&map);
    return map;
}

PlayerState agentAt(std::uint64_t id, suit::SuitType suit, double x_mm) {
    PlayerState p;
    p.agent_id = id;
    p.suit_type = suit;
    p.vitals.energy = suit::describe(suit).energy;
    p.vitals.armor = suit::describe(suit).armor;
    p.body.position = Vec3Point<ExactLength>{std::llround(x_mm) * mm, 0 * mm, 0 * mm};
    p.body.prev_position = p.body.position;
    p.body.grounded = true;
    for (InventorySlot const s : {InventorySlot::k_weapon_1, InventorySlot::k_weapon_2,
                                  InventorySlot::k_weapon_3, InventorySlot::k_weapon_4}) {
        p.loadout.weapons[static_cast<std::size_t>(s)] = WeaponType::k_none;
    }
    return p;
}

void equip(PlayerState& p, InventorySlot slot, WeaponType w) {
    auto const i = static_cast<std::size_t>(slot);
    p.loadout.weapons[i] = w;
    p.slots.magazine_rounds[i] = magazineRounds(w);
    p.slots.current = static_cast<std::uint8_t>(slot);
    p.slots.previous = p.slots.current;
}

std::int16_t pitchOnFloorAhead(PlayerState const& p, double ahead_mm) {
    double const eye_z = eyePoint(p).z.numerical_value_in(mm);
    return pitchToQuantum(-std::atan2(eye_z, ahead_mm));
}

// A heavy with a mortar on its large carrier, its laser on the floor 30 m ahead.
PlayerState mortarHeavy() {
    PlayerState p = agentAt(k_heavy_id, suit::SuitType::k_heavy, 0.0);
    equip(p, k_w4, WeaponType::k_mortar);
    p.look.view_pitch = pitchOnFloorAhead(p, 30'000.0);
    return p;
}

// A light with a small disc launcher, facing the same way from behind the heavy.
PlayerState discLight() {
    PlayerState p = agentAt(k_light_id, suit::SuitType::k_light, -10'000.0);
    p.body.position.y = 5'000 * mm;
    p.body.prev_position = p.body.position;
    equip(p, InventorySlot::k_weapon_1, WeaponType::k_disc_launcher_s);
    p.look.view_pitch = pitchOnFloorAhead(p, 30'000.0);
    return p;
}

std::uint64_t nextShotId(PlayerState const& p) {
    return (p.agent_id << 32U) | p.projectiles_spawned;
}

Vec3d asMm(Vec3Point<ExactLength> const& p) {
    return Vec3d{static_cast<double>(p.x.numerical_value_in(mm)),
                 static_cast<double>(p.y.numerical_value_in(mm)),
                 static_cast<double>(p.z.numerical_value_in(mm))};
}

// --- ballisticTilts ---

TEST(BallisticTiltsTest, OnlyTheAgentWithALaunchTiltsAndItCarriesThatLaunch) {
    GameMap const map = wideFlatFloor();
    std::vector<PlayerState> const agents{discLight(), mortarHeavy()};
    std::vector<BallisticTilt> const tilts = ballisticTilts(agents, map, freeHeading());
    ASSERT_EQ(tilts.size(), 1U);
    EXPECT_EQ(tilts[0].agent_id, k_heavy_id);
    PlayerState const& heavy = agents[1];
    std::optional<BallisticLaunch> const launch =
        ballisticLaunch(agents, map, freeHeading(), heavy, heavy.slots.current, nextShotId(heavy));
    ASSERT_TRUE(launch.has_value());
    Vec3d const expected = asMm(launch->aim_point);
    EXPECT_DOUBLE_EQ(tilts[0].aim_point_mm.x, expected.x);
    EXPECT_DOUBLE_EQ(tilts[0].aim_point_mm.y, expected.y);
    EXPECT_DOUBLE_EQ(tilts[0].aim_point_mm.z, expected.z);
    EXPECT_DOUBLE_EQ(tilts[0].elevation_rad, launch->elevation_rad);
}

TEST(BallisticTiltsTest, EntriesFollowAgentsOrder) {
    GameMap const map = wideFlatFloor();
    PlayerState a = mortarHeavy();
    PlayerState b = mortarHeavy();
    b.agent_id = 77;
    b.body.position.y = 8'000 * mm;
    b.body.prev_position = b.body.position;
    for (bool const swapped : {false, true}) {
        std::vector<PlayerState> const agents =
            swapped ? std::vector<PlayerState>{b, a} : std::vector<PlayerState>{a, b};
        std::vector<BallisticTilt> const tilts = ballisticTilts(agents, map, freeHeading());
        ASSERT_EQ(tilts.size(), 2U);
        EXPECT_EQ(tilts[0].agent_id, agents[0].agent_id);
        EXPECT_EQ(tilts[1].agent_id, agents[1].agent_id);
    }
}

TEST(BallisticTiltsTest, NoTiltWhenLatchedOffClampedOrLaserOnTheSky) {
    GameMap const map = wideFlatFloor();
    PlayerState latched = mortarHeavy();
    latched.look.large_laser_off = true;
    EXPECT_TRUE(ballisticTilts(std::vector<PlayerState>{latched}, map, freeHeading()).empty());
    EXPECT_TRUE(
        ballisticTilts(std::vector<PlayerState>{mortarHeavy()}, map, clampedTo(Slice{})).empty());
    PlayerState sky = mortarHeavy();
    sky.look.view_pitch = pitchToQuantum(0.4);
    EXPECT_TRUE(ballisticTilts(std::vector<PlayerState>{sky}, map, freeHeading()).empty());
}

TEST(BallisticTiltsTest, AnotherSlotCurrentDoesNotTilt) {
    GameMap const map = wideFlatFloor();
    PlayerState p = mortarHeavy();
    std::int16_t const pitch = p.look.view_pitch;
    equip(p, InventorySlot::k_weapon_3, WeaponType::k_chaingun_m);
    p.look.view_pitch = pitch;
    EXPECT_TRUE(ballisticTilts(std::vector<PlayerState>{p}, map, freeHeading()).empty());
}

// The drawn barrel and the fired round share the solve: the tilt's aim point for a state is the
// aim point the fire path launches toward from that state with the id its next shot gets.
TEST(BallisticTiltsTest, TheDrawnAimPointIsTheFiredRoundsAimTarget) {
    GameMap const map = wideFlatFloor();
    PlayerState p = mortarHeavy();
    for (std::uint32_t const spawned : {0U, 3U}) {
        p.projectiles_spawned = spawned;
        std::vector<PlayerState> const agents{p};
        std::vector<BallisticTilt> const tilts = ballisticTilts(agents, map, freeHeading());
        ASSERT_EQ(tilts.size(), 1U);
        Vec3Point<ExactLength> const plain{30'000 * mm, 0 * mm, 0 * mm};
        Vec3d const fired = asMm(ballisticAimTarget(agents, map, freeHeading(), p, p.slots.current,
                                                    plain, nextShotId(p)));
        EXPECT_DOUBLE_EQ(tilts[0].aim_point_mm.x, fired.x);
        EXPECT_DOUBLE_EQ(tilts[0].aim_point_mm.y, fired.y);
        EXPECT_DOUBLE_EQ(tilts[0].aim_point_mm.z, fired.z);
    }
}

// End to end through stepWorld: a heavy standing still with its laser on the floor, the tilt
// drawn from one tick's state names the aim target of the round fired the next tick.
TEST(BallisticTiltsTest, TheNextTicksShotLaunchesTowardTheDrawnAimPoint) {
    GameMap const map = wideFlatFloor();
    PlayerState const heavy = mortarHeavy();
    WorldState w;
    w.constraint = freeHeading();
    w.agents.push_back(heavy);
    auto input = [&](bool fire) {
        PlayerInputState in;
        in.controls.tick = w.tick + k_physics_tick_ns * ns;
        in.controls.view_pitch = heavy.look.view_pitch;
        in.controls.aim_target = Vec3Point<ExactLength>{30'000 * mm, 0 * mm, 0 * mm};
        in.intents.fire_held = fire;
        in.intents.fire_pressed = fire;
        WorldInput wi;
        wi.agent_inputs.push_back(AgentInput(in));
        return wi;
    };
    for (int t = 0; t < 3; ++t) w = stepWorld(w, input(false), map, nullptr, nullptr);
    std::vector<BallisticTilt> const tilts = ballisticTilts(w.agents, map, w.constraint);
    ASSERT_EQ(tilts.size(), 1U);
    WorldStepEvents events;
    (void)stepWorld(w, input(true), map, nullptr, &events);
    std::optional<AgentAction> fired;
    for (AgentActionRecord const& r : events.actions) {
        if (r.agent_id == k_heavy_id && r.action.kind == ActionKind::k_fire) fired = r.action;
    }
    ASSERT_TRUE(fired.has_value());
    Vec3d const target = asMm(fired->basis.aim_target);
    EXPECT_DOUBLE_EQ(tilts[0].aim_point_mm.x, target.x);
    EXPECT_DOUBLE_EQ(tilts[0].aim_point_mm.y, target.y);
    EXPECT_DOUBLE_EQ(tilts[0].aim_point_mm.z, target.z);
}

// --- BallisticTiltCache ---

TEST(BallisticTiltCacheTest, TheFirstUpdateSolves) {
    GameMap const map = wideFlatFloor();
    std::vector<PlayerState> const agents{mortarHeavy()};
    BallisticTiltCache cache;
    std::vector<BallisticTilt> const& got =
        cache.update(tickFromNanos(0), agents, map, freeHeading());
    EXPECT_EQ(got.size(), ballisticTilts(agents, map, freeHeading()).size());
    EXPECT_EQ(got.size(), 1U);
}

TEST(BallisticTiltCacheTest, TheSameTickKeepsTheStoredListWhateverTheAgents) {
    GameMap const map = wideFlatFloor();
    std::vector<PlayerState> const tilting{mortarHeavy()};
    PlayerState latched = mortarHeavy();
    latched.look.large_laser_off = true;
    std::vector<PlayerState> const not_tilting{latched};
    BallisticTiltCache cache;
    TickPoint const t0 = tickFromNanos(0);
    ASSERT_EQ(cache.update(t0, tilting, map, freeHeading()).size(), 1U);
    EXPECT_EQ(cache.update(t0, not_tilting, map, freeHeading()).size(), 1U);
}

TEST(BallisticTiltCacheTest, ANewTickSolvesAgain) {
    GameMap const map = wideFlatFloor();
    std::vector<PlayerState> const tilting{mortarHeavy()};
    PlayerState latched = mortarHeavy();
    latched.look.large_laser_off = true;
    std::vector<PlayerState> const not_tilting{latched};
    BallisticTiltCache cache;
    TickPoint const t0 = tickFromNanos(0);
    TickPoint const t1 = t0 + k_physics_tick_ns * ns;
    ASSERT_EQ(cache.update(t0, tilting, map, freeHeading()).size(), 1U);
    EXPECT_TRUE(cache.update(t1, not_tilting, map, freeHeading()).empty());
    EXPECT_EQ(cache.update(t0, tilting, map, freeHeading()).size(), 1U);
}

// --- crosshairLaunchElevation ---

TEST(CrosshairLaunchElevationTest, TheOwnersFirstEntryElseNullopt) {
    std::vector<BallisticTilt> const tilts{BallisticTilt{1, Vec3d{}, 0.1},
                                           BallisticTilt{2, Vec3d{}, 0.2},
                                           BallisticTilt{2, Vec3d{}, 0.3}};
    ASSERT_TRUE(crosshairLaunchElevation(tilts, 1U).has_value());
    EXPECT_DOUBLE_EQ(*crosshairLaunchElevation(tilts, 1U), 0.1);
    EXPECT_DOUBLE_EQ(*crosshairLaunchElevation(tilts, 2U), 0.2);
    EXPECT_FALSE(crosshairLaunchElevation(tilts, 3U).has_value());
    EXPECT_FALSE(crosshairLaunchElevation(tilts, std::nullopt).has_value());
    EXPECT_FALSE(crosshairLaunchElevation({}, 1U).has_value());
}

}  // namespace
}  // namespace unbound::app
