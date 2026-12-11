/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/app/ballistic_tilt.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <optional>
#include <vector>

#include "src/unbound/animation/held_arm_model.hpp"
#include "src/unbound/physics/action_gate.hpp"
#include "src/unbound/physics/ballistic_aim.hpp"
#include "src/unbound/physics/physics_world.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/render/renderer_api.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "unbound/common/angle.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/kinematics/weapon.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/kinematics/wrist_laser.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/events.hpp"
#include "unbound/state/rules.hpp"

// Which agents' large weapons are drawn tilted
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

// A grounded `suit` with full energy and armour at `x_mm`, no numbered weapon, and its wrist laser
// warm (held, or its large weapon drawn, longer than the warm-up).
PlayerState agentAt(std::uint64_t id, suit::SuitType suit, double x_mm) {
    PlayerState p;
    p.spawn.agent_id = id;
    p.spawn.suit_type = suit;
    p.live.vitals.energy = suit::describe(suit).energy;
    p.live.vitals.armor = suit::describe(suit).armor;
    p.live.body.position = Vec3Point<ExactLength>{std::llround(x_mm) * mm, 0 * mm, 0 * mm};
    p.live.body.prev_position = p.live.body.position;
    p.live.body.grounded = true;
    p.live.look.laser_warmup_ns = k_laser_warmup_ns;
    p.live.look.guided = true;
    for (InventorySlot const s : {InventorySlot::k_weapon_1, InventorySlot::k_weapon_2,
                                  InventorySlot::k_weapon_3, InventorySlot::k_weapon_4}) {
        p.spawn.loadout.weapons[static_cast<std::size_t>(s)] = WeaponType::k_none;
    }
    return p;
}

void equip(PlayerState& p, InventorySlot slot, WeaponType w) {
    auto const i = static_cast<std::size_t>(slot);
    p.spawn.loadout.weapons[i] = w;
    p.live.slots.magazine_rounds[i] = magazineRounds(w);
    p.live.slots.current = static_cast<std::uint8_t>(slot);
}

std::int16_t pitchOnFloorAhead(PlayerState const& p, double ahead_mm) {
    double const eye_z = eyePoint(p).z.numerical_value_in(mm);
    return pitchToQuantum(-std::atan2(eye_z, ahead_mm));
}

// A heavy with a mortar on its large carrier, its laser on the floor 30 m ahead.
PlayerState mortarHeavy() {
    PlayerState p = agentAt(k_heavy_id, suit::SuitType::k_heavy, 0.0);
    equip(p, k_w4, WeaponType::k_mortar);
    p.live.look.view_pitch = pitchOnFloorAhead(p, 30'000.0);
    return p;
}

// A light with a small disc launcher, facing the same way from behind the heavy.
PlayerState discLight() {
    PlayerState p = agentAt(k_light_id, suit::SuitType::k_light, -10'000.0);
    p.live.body.position.y = 5'000 * mm;
    p.live.body.prev_position = p.live.body.position;
    equip(p, InventorySlot::k_weapon_1, WeaponType::k_disc_launcher_s);
    p.live.look.view_pitch = pitchOnFloorAhead(p, 30'000.0);
    return p;
}

std::uint64_t nextShotId(PlayerState const& p) {
    return (p.spawn.agent_id << 32U) | p.live.projectiles_spawned;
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
    std::optional<BallisticLaunch> const launch = ballisticLaunch(
        agents, map, freeHeading(), heavy, heavy.live.slots.current, nextShotId(heavy));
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
    b.spawn.agent_id = 77;
    b.live.body.position.y = 8'000 * mm;
    b.live.body.prev_position = b.live.body.position;
    for (bool const swapped : {false, true}) {
        std::vector<PlayerState> const agents =
            swapped ? std::vector<PlayerState>{b, a} : std::vector<PlayerState>{a, b};
        std::vector<BallisticTilt> const tilts = ballisticTilts(agents, map, freeHeading());
        ASSERT_EQ(tilts.size(), 2U);
        EXPECT_EQ(tilts[0].agent_id, agents[0].spawn.agent_id);
        EXPECT_EQ(tilts[1].agent_id, agents[1].spawn.agent_id);
    }
}

TEST(BallisticTiltsTest, NoTiltWhenLatchedOffClampedOrLaserOnTheSky) {
    GameMap const map = wideFlatFloor();
    PlayerState latched = mortarHeavy();
    latched.live.look.guided = false;
    EXPECT_TRUE(ballisticTilts(std::vector<PlayerState>{latched}, map, freeHeading()).empty());
    EXPECT_TRUE(
        ballisticTilts(std::vector<PlayerState>{mortarHeavy()}, map, clampedTo(Slice{})).empty());
    PlayerState sky = mortarHeavy();
    sky.live.look.view_pitch = pitchToQuantum(0.4);
    EXPECT_TRUE(ballisticTilts(std::vector<PlayerState>{sky}, map, freeHeading()).empty());
}

TEST(BallisticTiltsTest, AnotherSlotCurrentDoesNotTilt) {
    GameMap const map = wideFlatFloor();
    PlayerState p = mortarHeavy();
    std::int16_t const pitch = p.live.look.view_pitch;
    equip(p, InventorySlot::k_weapon_3, WeaponType::k_chaingun_m);
    p.live.look.view_pitch = pitch;
    EXPECT_TRUE(ballisticTilts(std::vector<PlayerState>{p}, map, freeHeading()).empty());
}

// The drawn barrel and the fired round share the solve: the tilt's aim point for a state is the
// aim point the fire path launches toward from that state with the id its next shot gets.
TEST(BallisticTiltsTest, TheDrawnAimPointIsTheFiredRoundsAimTarget) {
    GameMap const map = wideFlatFloor();
    PlayerState p = mortarHeavy();
    for (std::uint32_t const spawned : {0U, 3U}) {
        p.live.projectiles_spawned = spawned;
        std::vector<PlayerState> const agents{p};
        std::vector<BallisticTilt> const tilts = ballisticTilts(agents, map, freeHeading());
        ASSERT_EQ(tilts.size(), 1U);
        Vec3Point<ExactLength> const plain{30'000 * mm, 0 * mm, 0 * mm};
        Vec3d const fired = asMm(ballisticAimTarget(agents, map, freeHeading(), p,
                                                    p.live.slots.current, plain, nextShotId(p)));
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
    w.rules.constraint = freeHeading();
    w.agents.push_back(heavy);
    auto input = [&](bool fire) {
        PlayerInputState in;
        in.controls.tick = w.tick + k_physics_tick_ns * ns;
        in.controls.view_pitch = heavy.live.look.view_pitch;
        in.controls.aim_target = Vec3Point<ExactLength>{30'000 * mm, 0 * mm, 0 * mm};
        in.controls.fire_held = fire;
        in.intents.fire_pressed = fire;
        WorldInput wi;
        wi.agent_inputs.push_back(AgentInput(in));
        return wi;
    };
    for (int t = 0; t < 3; ++t) w = stepWorld(w, input(false), map, nullptr, nullptr);
    std::vector<BallisticTilt> const tilts = ballisticTilts(w.agents, map, w.rules.constraint);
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

// The drawn large gun points along the fired round: posed in its launch frame, the barrel of a
// still heavy's mortar lies within 3 degrees of the round's direction (the 2 degree barrel rule of
// `k_hold_curves` plus the eye-to-muzzle parallax at 30 m).
TEST(BallisticTiltsTest, TheDrawnLargeBarrelPointsAlongTheFiredRound) {
    GameMap const map = wideFlatFloor();
    PlayerState const heavy = mortarHeavy();
    std::vector<PlayerState> const agents{heavy};
    std::optional<BallisticLaunch> const launch = ballisticLaunch(
        agents, map, freeHeading(), heavy, heavy.live.slots.current, nextShotId(heavy));
    ASSERT_TRUE(launch.has_value());
    Vec3<Length> const aim_point = toLength(launch->aim_point);
    WeaponAim const drawn_aim = withLaunchFrame(weaponAimOf(heavy), heavy, aim_point);
    Vec3<double> const barrel = heldWeaponPose(heavy, drawn_aim).forward;
    WeaponAim const fired_aim = weaponAim(heavy, aim_point, aimDirFromViewAngles(heavy));
    Vec3<double> const round = roundDirection(toLength(launch->muzzle), fired_aim);
    double const cos_angle = std::clamp(dot(barrel, round), -1.0, 1.0);
    EXPECT_LE(std::acos(cos_angle), 3.0 * std::numbers::pi / 180.0);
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
    latched.live.look.guided = false;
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
    latched.live.look.guided = false;
    std::vector<PlayerState> const not_tilting{latched};
    BallisticTiltCache cache;
    TickPoint const t0 = tickFromNanos(0);
    TickPoint const t1 = t0 + k_physics_tick_ns * ns;
    ASSERT_EQ(cache.update(t0, tilting, map, freeHeading()).size(), 1U);
    EXPECT_TRUE(cache.update(t1, not_tilting, map, freeHeading()).empty());
    EXPECT_EQ(cache.update(t0, tilting, map, freeHeading()).size(), 1U);
}

TEST(BallisticTiltCacheTest, CurrentOnlyForTheLastUpdatesTickAndNotAfterReset) {
    GameMap const map = wideFlatFloor();
    std::vector<PlayerState> const agents{mortarHeavy()};
    BallisticTiltCache cache;
    TickPoint const t0 = tickFromNanos(0);
    TickPoint const t1 = t0 + k_physics_tick_ns * ns;
    EXPECT_FALSE(cache.current(t0));
    EXPECT_TRUE(cache.tilts().empty());
    (void)cache.update(t0, agents, map, freeHeading());
    EXPECT_TRUE(cache.current(t0));
    EXPECT_FALSE(cache.current(t1));
    cache.reset();
    EXPECT_FALSE(cache.current(t0));
    EXPECT_TRUE(cache.tilts().empty());
}

TEST(BallisticTiltCacheTest, TiltsIsWhatTheLastUpdateReturned) {
    GameMap const map = wideFlatFloor();
    std::vector<PlayerState> const agents{discLight(), mortarHeavy()};
    BallisticTiltCache cache;
    std::vector<BallisticTilt> const got =
        cache.update(tickFromNanos(0), agents, map, freeHeading());
    ASSERT_EQ(cache.tilts().size(), got.size());
    for (std::size_t i = 0; i < got.size(); ++i) {
        EXPECT_EQ(cache.tilts()[i].agent_id, got[i].agent_id);
        EXPECT_DOUBLE_EQ(cache.tilts()[i].elevation_rad, got[i].elevation_rad);
    }
}

// --- drawnBallisticLaunch and the entry's agent_position_mm ---

TEST(DrawnBallisticLaunchTest, IsTheLaunchOfTheCurrentSlotWithTheNextShotsId) {
    GameMap const map = wideFlatFloor();
    PlayerState p = mortarHeavy();
    p.live.projectiles_spawned = 4;
    std::vector<PlayerState> const agents{p};
    std::optional<BallisticLaunch> const drawn =
        drawnBallisticLaunch(agents, map, freeHeading(), p);
    std::optional<BallisticLaunch> const launch =
        ballisticLaunch(agents, map, freeHeading(), p, p.live.slots.current, nextShotId(p));
    ASSERT_TRUE(drawn.has_value());
    ASSERT_TRUE(launch.has_value());
    EXPECT_EQ(asMm(drawn->aim_point).x, asMm(launch->aim_point).x);
    EXPECT_EQ(asMm(drawn->aim_point).y, asMm(launch->aim_point).y);
    EXPECT_EQ(asMm(drawn->aim_point).z, asMm(launch->aim_point).z);
    EXPECT_DOUBLE_EQ(drawn->elevation_rad, launch->elevation_rad);
    PlayerState latched = p;
    latched.live.look.guided = false;
    EXPECT_FALSE(
        drawnBallisticLaunch(std::vector<PlayerState>{latched}, map, freeHeading(), latched)
            .has_value());
}

TEST(BallisticTiltsTest, TheEntryCarriesTheAgentsFeet) {
    GameMap const map = wideFlatFloor();
    PlayerState p = mortarHeavy();
    p.live.body.position.y = 3'000 * mm;
    p.live.body.prev_position = p.live.body.position;
    std::vector<BallisticTilt> const tilts =
        ballisticTilts(std::vector<PlayerState>{p}, map, freeHeading());
    ASSERT_EQ(tilts.size(), 1U);
    Vec3d const feet = asMm(p.live.body.position);
    EXPECT_DOUBLE_EQ(tilts[0].agent_position_mm.x, feet.x);
    EXPECT_DOUBLE_EQ(tilts[0].agent_position_mm.y, feet.y);
    EXPECT_DOUBLE_EQ(tilts[0].agent_position_mm.z, feet.z);
}

// --- BallisticTiltCache reuse ---

PlayerState shiftedSideways(PlayerState p, std::int64_t dy_mm) {
    p.live.body.position.y = p.live.body.position.y + dy_mm * mm;
    p.live.body.prev_position = p.live.body.position;
    return p;
}

void expectSameSolve(BallisticTilt const& a, BallisticTilt const& b) {
    EXPECT_DOUBLE_EQ(a.aim_point_mm.x, b.aim_point_mm.x);
    EXPECT_DOUBLE_EQ(a.aim_point_mm.y, b.aim_point_mm.y);
    EXPECT_DOUBLE_EQ(a.aim_point_mm.z, b.aim_point_mm.z);
    EXPECT_DOUBLE_EQ(a.elevation_rad, b.elevation_rad);
}

BallisticTilt freshTilt(PlayerState const& p, GameMap const& map) {
    std::vector<BallisticTilt> const t =
        ballisticTilts(std::vector<PlayerState>{p}, map, freeHeading());
    EXPECT_EQ(t.size(), 1U);
    return t.empty() ? BallisticTilt{} : t[0];
}

TEST(BallisticTiltCacheTest, ASmallMoveReusesTheStoredSolveButReportsTheFeetNow) {
    GameMap const map = wideFlatFloor();
    PlayerState const p0 = mortarHeavy();
    PlayerState const p1 = shiftedSideways(p0, 5);  // mark and muzzle move 5 mm
    BallisticTiltCache cache;
    TickPoint const t0 = tickFromNanos(0);
    std::vector<BallisticTilt> const first =
        cache.update(t0, std::vector<PlayerState>{p0}, map, freeHeading());
    ASSERT_EQ(first.size(), 1U);
    ASSERT_NE(freshTilt(p1, map).aim_point_mm.y, first[0].aim_point_mm.y)
        << "fixture: the fresh solve must differ for the reuse to be observable";
    std::vector<BallisticTilt> const second =
        cache.update(t0 + k_physics_tick_ns * ns, std::vector<PlayerState>{p1}, map, freeHeading());
    ASSERT_EQ(second.size(), 1U);
    expectSameSolve(second[0], first[0]);
    EXPECT_DOUBLE_EQ(second[0].agent_position_mm.y, asMm(p1.live.body.position).y);
}

// The reuse check compares tick-start muzzles: a body that moved this tick by a shift halfway
// between the muzzle and the mark tolerance (mark within its tolerance, post-step muzzle beyond
// it) keeps its tick-start muzzle where the stored solve's was, so the stored solve is reused; the
// same shift of a still body moves the tick-start muzzle past the tolerance, so it solves afresh.
constexpr std::int64_t k_between_tolerances_mm =
    static_cast<std::int64_t>((k_tilt_reuse_muzzle_mm + k_tilt_reuse_mark_mm) / 2.0);
static_assert(k_between_tolerances_mm > k_tilt_reuse_muzzle_mm &&
              k_between_tolerances_mm < k_tilt_reuse_mark_mm);

TEST(BallisticTiltCacheTest, AMovingBodyWhoseTickStartMuzzleStayedReusesTheStoredSolve) {
    GameMap const map = wideFlatFloor();
    PlayerState const p0 = mortarHeavy();
    PlayerState p1 = shiftedSideways(p0, k_between_tolerances_mm);
    p1.live.body.prev_position = p0.live.body.position;
    BallisticTiltCache cache;
    TickPoint const t0 = tickFromNanos(0);
    std::vector<BallisticTilt> const first =
        cache.update(t0, std::vector<PlayerState>{p0}, map, freeHeading());
    ASSERT_EQ(first.size(), 1U);
    ASSERT_NE(freshTilt(p1, map).aim_point_mm.y, first[0].aim_point_mm.y)
        << "fixture: the fresh solve must differ for the reuse to be observable";
    std::vector<BallisticTilt> const second =
        cache.update(t0 + k_physics_tick_ns * ns, std::vector<PlayerState>{p1}, map, freeHeading());
    ASSERT_EQ(second.size(), 1U);
    expectSameSolve(second[0], first[0]);
    EXPECT_DOUBLE_EQ(second[0].agent_position_mm.y, asMm(p1.live.body.position).y);
}

TEST(BallisticTiltCacheTest, AStillBodyShiftedPastTheMuzzleToleranceSolvesAfresh) {
    GameMap const map = wideFlatFloor();
    PlayerState const p0 = mortarHeavy();
    PlayerState const p1 = shiftedSideways(p0, k_between_tolerances_mm);
    BallisticTiltCache cache;
    TickPoint const t0 = tickFromNanos(0);
    std::vector<BallisticTilt> const first =
        cache.update(t0, std::vector<PlayerState>{p0}, map, freeHeading());
    ASSERT_EQ(first.size(), 1U);
    BallisticTilt const fresh = freshTilt(p1, map);
    ASSERT_NE(fresh.aim_point_mm.y, first[0].aim_point_mm.y);
    std::vector<BallisticTilt> const second =
        cache.update(t0 + k_physics_tick_ns * ns, std::vector<PlayerState>{p1}, map, freeHeading());
    ASSERT_EQ(second.size(), 1U);
    expectSameSolve(second[0], fresh);
}

TEST(BallisticTiltCacheTest, AMoveBeyondTheTolerancesSolvesAfresh) {
    GameMap const map = wideFlatFloor();
    PlayerState const p0 = mortarHeavy();
    PlayerState const p1 = shiftedSideways(p0, 1000);
    BallisticTiltCache cache;
    TickPoint const t0 = tickFromNanos(0);
    ASSERT_EQ(cache.update(t0, std::vector<PlayerState>{p0}, map, freeHeading()).size(), 1U);
    std::vector<BallisticTilt> const second =
        cache.update(t0 + k_physics_tick_ns * ns, std::vector<PlayerState>{p1}, map, freeHeading());
    ASSERT_EQ(second.size(), 1U);
    expectSameSolve(second[0], freshTilt(p1, map));
}

TEST(BallisticTiltCacheTest, AVelocityChangeBeyondTheToleranceSolvesAfresh) {
    GameMap const map = wideFlatFloor();
    PlayerState const p0 = mortarHeavy();
    PlayerState p1 = p0;
    p1.live.body.velocity.x = 5'000 * mm / s;
    BallisticTiltCache cache;
    TickPoint const t0 = tickFromNanos(0);
    std::vector<BallisticTilt> const first =
        cache.update(t0, std::vector<PlayerState>{p0}, map, freeHeading());
    ASSERT_EQ(first.size(), 1U);
    BallisticTilt const fresh = freshTilt(p1, map);
    ASSERT_NE(fresh.elevation_rad, first[0].elevation_rad)
        << "fixture: the shooter's velocity must change the solve";
    std::vector<BallisticTilt> const second =
        cache.update(t0 + k_physics_tick_ns * ns, std::vector<PlayerState>{p1}, map, freeHeading());
    ASSERT_EQ(second.size(), 1U);
    expectSameSolve(second[0], fresh);
}

TEST(BallisticTiltCacheTest, AnotherWeaponSolvesAfresh) {
    GameMap const map = wideFlatFloor();
    PlayerState const p0 = mortarHeavy();
    PlayerState p1 = p0;
    equip(p1, k_w4, WeaponType::k_grenade_launcher_l);
    BallisticTiltCache cache;
    TickPoint const t0 = tickFromNanos(0);
    ASSERT_EQ(cache.update(t0, std::vector<PlayerState>{p0}, map, freeHeading()).size(), 1U);
    std::vector<BallisticTilt> const second =
        cache.update(t0 + k_physics_tick_ns * ns, std::vector<PlayerState>{p1}, map, freeHeading());
    ASSERT_EQ(second.size(), 1U);
    expectSameSolve(second[0], freshTilt(p1, map));
}

TEST(BallisticTiltCacheTest, ResetForgetsTheStoredSolve) {
    GameMap const map = wideFlatFloor();
    PlayerState const p0 = mortarHeavy();
    PlayerState const p1 = shiftedSideways(p0, 5);
    BallisticTiltCache cache;
    TickPoint const t0 = tickFromNanos(0);
    ASSERT_EQ(cache.update(t0, std::vector<PlayerState>{p0}, map, freeHeading()).size(), 1U);
    cache.reset();
    std::vector<BallisticTilt> const second =
        cache.update(t0, std::vector<PlayerState>{p1}, map, freeHeading());
    ASSERT_EQ(second.size(), 1U);
    expectSameSolve(second[0], freshTilt(p1, map));
}

TEST(BallisticTiltCacheTest, ATickWithoutAMarkDropsTheStoredSolve) {
    GameMap const map = wideFlatFloor();
    PlayerState const p0 = mortarHeavy();
    PlayerState latched = p0;
    latched.live.look.guided = false;
    PlayerState const p2 = shiftedSideways(p0, 5);
    BallisticTiltCache cache;
    TickPoint const t0 = tickFromNanos(0);
    TickPoint const t1 = t0 + k_physics_tick_ns * ns;
    TickPoint const t2 = t1 + k_physics_tick_ns * ns;
    ASSERT_EQ(cache.update(t0, std::vector<PlayerState>{p0}, map, freeHeading()).size(), 1U);
    EXPECT_TRUE(cache.update(t1, std::vector<PlayerState>{latched}, map, freeHeading()).empty());
    std::vector<BallisticTilt> const third =
        cache.update(t2, std::vector<PlayerState>{p2}, map, freeHeading());
    ASSERT_EQ(third.size(), 1U);
    expectSameSolve(third[0], freshTilt(p2, map));
}

// --- the drawn large gun in its launch frame (withLaunchFrame) ---

// The fired origin rounds each component to whole mm, so the posed muzzle lies within half the
// diagonal of a 1 mm cube of it (plus a micrometre for double rounding).
constexpr double k_origin_rounding_mm = 0.8660254037844386 + 1e-3;

// A still heavy with a mortar on its large carrier (placedOn), laser warm, on the floor 30 m
// ahead: the muzzle posed with the launch frame is where the fire path launches the next shot
// from, and the gun tilts up exactly when the launch frame is above the view frame.
TEST(LaunchFrameSmokeTest, TheTiltedMuzzleIsTheFiredOriginAndTheGunTiltsWithTheFrame) {
    GameMap const map = wideFlatFloor();
    PlayerState heavy = agentAt(k_heavy_id, suit::SuitType::k_heavy, 0.0);
    auto const [weapons, slot] = placedOn(suit::SuitType::k_heavy, WeaponType::k_mortar,
                                          weapon::WeaponCategoryType::k_large);
    for (std::size_t i = 0; i < weapons.size(); ++i) {
        if (weapons[i] != WeaponType::k_none)
            equip(heavy, static_cast<InventorySlot>(i), weapons[i]);
    }
    heavy.live.slots.current = static_cast<std::uint8_t>(slot);
    heavy.live.look.view_pitch = pitchOnFloorAhead(heavy, 30'000.0);
    std::vector<PlayerState> const agents{heavy};
    std::optional<BallisticLaunch> const launch =
        drawnBallisticLaunch(agents, map, freeHeading(), heavy);
    ASSERT_TRUE(launch.has_value());
    WeaponAim const view = weaponAimOf(heavy);
    WeaponAim const tilted = withLaunchFrame(view, heavy, toLength(launch->aim_point));
    ASSERT_TRUE(tilted.launch_frame.has_value());

    Vec3<Length> const fired =
        toLength(fireLaunchBasis(heavy, launch->aim_point, nextShotId(heavy)).origin);
    Vec3<Length> const drawn = muzzlePoint(heavy, tilted, heavy.live.projectiles_spawned);
    EXPECT_LE(magnitude(drawn - fired), k_origin_rounding_mm * mm);

    auto elevation = [](Vec3<double> const& v) { return std::asin(std::clamp(v.z, -1.0, 1.0)); };
    bool const frame_up = elevation(*tilted.launch_frame) > elevation(view.frame);
    bool const gun_up = elevation(heldWeaponPose(heavy, tilted).forward) >
                        elevation(heldWeaponPose(heavy, view).forward);
    EXPECT_EQ(gun_up, frame_up);
}

// The arm slot's half of the same promise: on every suit, a still agent whose arm fires grenade
// launcher S, guided and warm, the arm slot current, laser on the floor 30 m ahead, gets a drawn
// launch (so it tilts) and its arm muzzle posed with the launch frame is where the fire path
// launches the next shot from.
TEST(LaunchFrameSmokeTest, TheArmSlotsTiltedMuzzleIsTheFiredOriginOnEverySuit) {
    GameMap const map = wideFlatFloor();
    for (suit::SuitType const suit :
         {suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy}) {
        PlayerState p = agentAt(k_light_id, suit, 0.0);
        equip(p, InventorySlot::k_arm, WeaponType::k_grenade_launcher_s);
        p.live.arm.item = ArmItem::k_weapon;
        p.live.look.view_pitch = pitchOnFloorAhead(p, 30'000.0);
        std::vector<PlayerState> const agents{p};
        std::optional<BallisticLaunch> const launch =
            drawnBallisticLaunch(agents, map, freeHeading(), p);
        ASSERT_TRUE(launch.has_value()) << suit::name(suit);
        std::vector<BallisticTilt> const tilts = ballisticTilts(agents, map, freeHeading());
        ASSERT_EQ(tilts.size(), 1U) << suit::name(suit);
        EXPECT_DOUBLE_EQ(tilts[0].elevation_rad, launch->elevation_rad);

        WeaponAim const tilted = withLaunchFrame(weaponAimOf(p), p, toLength(launch->aim_point));
        Vec3<Length> const fired =
            toLength(fireLaunchBasis(p, launch->aim_point, nextShotId(p)).origin);
        Vec3<Length> const drawn = muzzlePoint(p, tilted, p.live.projectiles_spawned);
        EXPECT_LE(magnitude(drawn - fired), k_origin_rounding_mm * mm) << suit::name(suit);
    }
}

// --- crosshairOwner ---

TEST(CrosshairOwnerTest, FirstPersonFollowOwnsThirdPersonFollowHasNone) {
    FrameScene scene;
    scene.ego.spawn.agent_id = 1;
    scene.ego_has_body = true;
    scene.follow_state.spawn.agent_id = 2;
    scene.follow_active = true;
    scene.follow_first_person = true;
    EXPECT_EQ(crosshairOwner(scene), std::optional<std::uint64_t>{2U});
    scene.follow_first_person = false;
    EXPECT_FALSE(crosshairOwner(scene).has_value());
}

TEST(CrosshairOwnerTest, WithoutAFollowTheEgoOwnsItOnlyWithABody) {
    FrameScene scene;
    scene.ego.spawn.agent_id = 1;
    scene.follow_state.spawn.agent_id = 2;
    scene.follow_first_person = true;
    scene.ego_has_body = true;
    EXPECT_EQ(crosshairOwner(scene), std::optional<std::uint64_t>{1U});
    scene.ego_has_body = false;
    EXPECT_FALSE(crosshairOwner(scene).has_value());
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

// --- reaches ---

// A floor wide enough that a laser can land past the grenade launcher L's reach.
GameMap veryWideFlatFloor() {
    constexpr std::uint32_t k_n = 401;
    constexpr double k_cell = 2000.0;
    GameMap map;
    map_fixtures_detail::initExtent(&map, k_n, k_n, k_cell);
    map.layers.push_back(
        map_fixtures_detail::buildLayer(k_n, k_n, k_cell, [](double, double) { return 0.0; }));
    buildRegionIndex(&map);
    return map;
}

PlayerState grenadeHeavyLookingAt(double ahead_mm) {
    PlayerState p = agentAt(k_heavy_id, suit::SuitType::k_heavy, 0.0);
    equip(p, k_w4, WeaponType::k_grenade_launcher_l);
    p.live.look.view_pitch = pitchOnFloorAhead(p, ahead_mm);
    return p;
}

TEST(BallisticTiltsTest, AMarkInReachGivesAnEntryThatReaches) {
    GameMap const map = wideFlatFloor();
    std::vector<PlayerState> const agents{mortarHeavy()};
    std::vector<BallisticTilt> const tilts = ballisticTilts(agents, map, freeHeading());
    ASSERT_EQ(tilts.size(), 1U);
    EXPECT_TRUE(tilts[0].reaches);
}

TEST(BallisticTiltsTest, AMarkOutOfReachGivesAnEntryThatDoesNotReachAndTheCacheCopiesIt) {
    GameMap const map = veryWideFlatFloor();
    std::vector<PlayerState> const agents{grenadeHeavyLookingAt(350'000.0)};
    std::optional<BallisticLaunch> const launch =
        drawnBallisticLaunch(agents, map, freeHeading(), agents[0]);
    ASSERT_TRUE(launch.has_value());
    ASSERT_FALSE(launch->reaches);  // premise: 350 m is past the grenade launcher L's reach
    std::vector<BallisticTilt> const tilts = ballisticTilts(agents, map, freeHeading());
    ASSERT_EQ(tilts.size(), 1U);
    EXPECT_FALSE(tilts[0].reaches);
    BallisticTiltCache cache;
    std::vector<BallisticTilt> const& cached =
        cache.update(TickPoint{}, agents, map, freeHeading());
    ASSERT_EQ(cached.size(), 1U);
    EXPECT_FALSE(cached[0].reaches);
}

TEST(BallisticTiltsTest, TheSameGrenadeLauncherReachesANearMark) {
    GameMap const map = veryWideFlatFloor();
    std::vector<PlayerState> const agents{grenadeHeavyLookingAt(40'000.0)};
    std::vector<BallisticTilt> const tilts = ballisticTilts(agents, map, freeHeading());
    ASSERT_EQ(tilts.size(), 1U);
    EXPECT_TRUE(tilts[0].reaches);
}

// --- crosshairOutOfReach ---

BallisticTilt tiltOfAgent(std::uint64_t id, bool reaches) {
    BallisticTilt t;
    t.agent_id = id;
    t.reaches = reaches;
    return t;
}

TEST(CrosshairOutOfReachTest, FalseWithoutAnOwnerOrWithoutItsEntry) {
    std::vector<BallisticTilt> const tilts{tiltOfAgent(1, false)};
    EXPECT_FALSE(crosshairOutOfReach(tilts, std::nullopt));
    EXPECT_FALSE(crosshairOutOfReach(tilts, 2U));
    EXPECT_FALSE(crosshairOutOfReach({}, 1U));
}

TEST(CrosshairOutOfReachTest, FollowsTheOwnersReaches) {
    EXPECT_TRUE(crosshairOutOfReach(std::vector<BallisticTilt>{tiltOfAgent(1, false)}, 1U));
    EXPECT_FALSE(crosshairOutOfReach(std::vector<BallisticTilt>{tiltOfAgent(1, true)}, 1U));
}

TEST(CrosshairOutOfReachTest, TheFirstMatchingEntryWins) {
    std::vector<BallisticTilt> const out_first{tiltOfAgent(3, true), tiltOfAgent(1, false),
                                               tiltOfAgent(1, true)};
    EXPECT_TRUE(crosshairOutOfReach(out_first, 1U));
    std::vector<BallisticTilt> const in_first{tiltOfAgent(1, true), tiltOfAgent(1, false)};
    EXPECT_FALSE(crosshairOutOfReach(in_first, 1U));
}

// --- MaxRangeElevationCache ---

TEST(MaxRangeElevationCacheTest, AWeaponWithoutBallisticAimGivesNullopt) {
    MaxRangeElevationCache cache;
    for (WeaponType const w : {WeaponType::k_none, WeaponType::k_sword, WeaponType::k_railgun}) {
        ASSERT_FALSE(hasBallisticAim(w));
        EXPECT_FALSE(cache.elevation(w).has_value()) << static_cast<int>(w);
    }
}

TEST(MaxRangeElevationCacheTest, ABallisticWeaponGivesItsLevelMaxRangeElevationWithEqualBits) {
    MaxRangeElevationCache cache;
    for (WeaponType const w : {WeaponType::k_mortar, WeaponType::k_grenade_launcher_l}) {
        ASSERT_TRUE(hasBallisticAim(w));
        std::optional<double> const first = cache.elevation(w);
        ASSERT_TRUE(first.has_value());
        EXPECT_EQ(*first, levelMaxRangeElevation(w));
        std::optional<double> const second = cache.elevation(w);
        ASSERT_TRUE(second.has_value());
        EXPECT_EQ(std::bit_cast<std::uint64_t>(*second), std::bit_cast<std::uint64_t>(*first));
    }
}

// --- crosshairMaxRangeElevation ---

FrameScene sceneWithMortarEgo() {
    FrameScene scene;
    scene.ego = mortarHeavy();
    scene.ego_has_body = true;
    return scene;
}

TEST(CrosshairMaxRangeElevationTest, TheEgoWithABodyReadsItsWeapon) {
    FrameScene const scene = sceneWithMortarEgo();
    MaxRangeElevationCache cache;
    std::optional<double> const e = crosshairMaxRangeElevation(scene, cache);
    ASSERT_TRUE(e.has_value());
    EXPECT_EQ(*e, levelMaxRangeElevation(WeaponType::k_mortar));
}

TEST(CrosshairMaxRangeElevationTest, NoBodyAndNoFollowGivesNullopt) {
    FrameScene scene = sceneWithMortarEgo();
    scene.ego_has_body = false;
    MaxRangeElevationCache cache;
    EXPECT_FALSE(crosshairMaxRangeElevation(scene, cache).has_value());
}

TEST(CrosshairMaxRangeElevationTest, AFirstPersonFollowReadsTheFollowedAgentsWeapon) {
    FrameScene scene = sceneWithMortarEgo();
    scene.follow_state = grenadeHeavyLookingAt(30'000.0);
    scene.follow_state.spawn.agent_id = k_light_id;
    scene.follow_active = true;
    scene.follow_first_person = true;
    MaxRangeElevationCache cache;
    std::optional<double> const e = crosshairMaxRangeElevation(scene, cache);
    ASSERT_TRUE(e.has_value());
    EXPECT_EQ(*e, levelMaxRangeElevation(WeaponType::k_grenade_launcher_l));
}

TEST(CrosshairMaxRangeElevationTest, AThirdPersonFollowGivesNulloptEvenWithAnEgoBody) {
    FrameScene scene = sceneWithMortarEgo();
    scene.follow_state = grenadeHeavyLookingAt(30'000.0);
    scene.follow_active = true;
    scene.follow_first_person = false;
    MaxRangeElevationCache cache;
    EXPECT_FALSE(crosshairMaxRangeElevation(scene, cache).has_value());
}

TEST(CrosshairMaxRangeElevationTest, AMeleeSwingShowsTheMeleeWeaponsCrosshairWhichHasNoShaft) {
    FrameScene scene = sceneWithMortarEgo();
    scene.ego.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_melee)] =
        WeaponType::k_sword;
    scene.ego.live.melee.swing_remaining_ns = 100'000'000 * ns;
    MaxRangeElevationCache cache;
    EXPECT_FALSE(crosshairMaxRangeElevation(scene, cache).has_value());
}

TEST(CrosshairMaxRangeElevationTest, ARaisedBucklerKeepsTheCurrentGunsShaftEvenMidSwing) {
    FrameScene scene = sceneWithMortarEgo();
    scene.ego.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_melee)] =
        WeaponType::k_buckler;
    scene.ego.live.melee.deployed = true;
    scene.ego.live.melee.swing_remaining_ns = 100'000'000 * ns;
    MaxRangeElevationCache cache;
    std::optional<double> const e = crosshairMaxRangeElevation(scene, cache);
    ASSERT_TRUE(e.has_value());
    EXPECT_EQ(*e, levelMaxRangeElevation(WeaponType::k_mortar));
}

}  // namespace
}  // namespace unbound::app
