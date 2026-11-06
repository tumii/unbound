#include "src/unbound/physics/projectile.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <numbers>
#include <optional>
#include <span>
#include <type_traits>
#include <utility>

#include "src/unbound/physics/action_gate.hpp"
#include "src/unbound/physics/collision.hpp"
#include "src/unbound/physics/constants.hpp"
#include "src/unbound/physics/physics_world.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/world/structure_contains.hpp"
#include "unbound/common/angle.hpp"
#include "unbound/common/extension.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/weapon/explosion.hpp"
#include "unbound/game/arm.hpp"
#include "unbound/game/damage.hpp"
#include "unbound/game/direct_hit.hpp"
#include "unbound/game/shield.hpp"
#include "unbound/game/shock.hpp"
#include "unbound/game/weapon_rating.hpp"
#include "unbound/kinematics/suit.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/modelling/frame_offset.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

namespace unbound {
namespace {

// A default-constructed agent with the Light suit's own energy/armor maxima and a full arm pouch
// -- what a spawn factory gives a fresh body (PlayerState itself defaults all three to 0).
PlayerState freshAgent() {
    PlayerState state;
    state.live.vitals.energy = suit::describe(state.spawn.suit_type).energy;
    state.live.vitals.armor = suit::describe(state.spawn.suit_type).armor;
    state.live.arm.items_ready = suit::describe(state.spawn.suit_type).grenades;
    return state;
}

// The tick a direct spawn call below stamps as the round's spawn_timestamp.
constexpr TickPoint k_spawn_tick = tickFromNanos(0);

using namespace mp_units::si::unit_symbols;

GameMap makeFlatGroundMap() {
    GameMap map;
    map.width_m = 200.0;
    map.depth_m = 200.0;
    map.cell_size_m = 100.0;
    MapLayer layer;
    layer.grid_width = 2;
    layer.grid_height = 2;
    layer.heights_m = {0.0f, 0.0f, 0.0f, 0.0f};
    layer.normals_xyz_m = {0, 0, 1, 0, 0, 1, 0, 0, 1, 0, 0, 1};
    map.layers.push_back(layer);
    return map;
}

// The ramp geometry slopedFloorAndCeiling() bakes, named so a test computing its own analytic
// sphere-vs-plane crossing can reference the same numbers instead of duplicating them. The slope
// is deliberately shallow (~1.7 deg): at this angle, a crossing computed as a plain vertical
// offset (surface height + radius) and one computed via the fully perpendicular sphere-to-plane
// distance agree to a small fraction of a millimetre, so a test against this fixture does not have
// to commit to which of the two a resting sphere's contact height actually uses.
constexpr double k_sloped_fixture_slope = 0.03;
// The vertical gap slopedFloorAndCeiling()'s tilted ceiling keeps above its tilted floor, at every
// x -- see k_sloped_fixture_slope's own comment.
constexpr double k_sloped_fixture_gap_mm = 6000.0;

// A uniformly tilted floor/ceiling pair: 9x9 cells, 2000 mm apart (16 m x 16 m, centered on the
// origin), floor height k_sloped_fixture_slope * x_mm (a matching tilted baked normal via
// map_fixtures's buildTiltedLayer) and a ceiling running the identical tilt exactly
// k_sloped_fixture_gap_mm above it. No regions -- layer parity alone gives an open cavern between
// the two. Built from testing::map_fixtures_detail's own grid builder (the same one every named
// fixture there uses) rather than a new one of its own, since a real analytic plane -- not an
// undulating surface like hillyGroundWithRoundShaft -- is what gives the ground-crossing tests
// below a closed-form crossing point to compare against.
GameMap slopedFloorAndCeiling() {
    constexpr std::uint32_t k_n = 9;
    constexpr double k_cell = 2000.0;
    GameMap map;
    map_fixtures_detail::initExtent(&map, k_n, k_n, k_cell);
    auto const floor_height_mm = [](double x_mm, double) { return k_sloped_fixture_slope * x_mm; };
    map.layers.push_back(map_fixtures_detail::buildTiltedLayer(
        k_n, k_n, k_cell, k_sloped_fixture_slope, 0.0, floor_height_mm));
    map.layers.push_back(map_fixtures_detail::buildTiltedLayer(
        k_n, k_n, k_cell, k_sloped_fixture_slope, 0.0,
        [&floor_height_mm](double x_mm, double y_mm) {
            return floor_height_mm(x_mm, y_mm) + k_sloped_fixture_gap_mm;
        }));
    buildRegionIndex(&map);
    return map;
}

// Raw mm value of a typed dimension, for the fixed-point placement math below.
double asMm(MilliMeterF64 v) { return v.numerical_value_in(mm); }

double speed(Vec3<ExactSpeed> const& v) {
    double const x = static_cast<double>(v.x.numerical_value_in(mm / s));
    double const y = static_cast<double>(v.y.numerical_value_in(mm / s));
    double const z = static_cast<double>(v.z.numerical_value_in(mm / s));
    return std::sqrt(x * x + y * y + z * z);
}

// Convenience for the single-ego tests: resolve one (stationary this tick)
// ego against the projectiles. Sets prev_position = position (the ego isn't
// moving in these unit tests), wraps it in a one-element agents list for the
// multi-agent resolveProjectileCollisions, and writes the mutated ego back.
void resolveEgoCollisions(PlayerState& ego, TickPoint now,
                          std::vector<ProjectileState>& projectiles) {
    ego.live.body.prev_position = ego.live.body.position;
    std::vector<PlayerState> agents = {ego};
    resolveProjectileCollisions(&agents, now, &projectiles);
    ego = agents[0];
}

}  // namespace

// --- stepProjectile ---
// Most of these exercise k_ball (the default ProjectileSpawn::weapon body),
// whose behavior doesn't depend on now at all, so 0 is used throughout
// unless a test is specifically about time-gated weapon behavior below.

TEST(StepProjectileTest, FreeFallAcceleratesFromRest) {
    GameMap const map = makeFlatGroundMap();
    ProjectileState state;
    state.live.position =
        Vec3Point<ExactLength>{0 * mm, 0 * mm, 5000 * mm};  // 5m up, clear of the ground

    for (int i = 0; i < 5; ++i) {
        state = stepProjectile(state, map, tickFromNanos(0));
    }

    // 5 ticks of ~-98.1 mm/s each ~= -490 mm/s; generous margin for drag.
    EXPECT_LT(state.live.velocity.z, -300 * mm / s);
}

// Regression test: id is the projectile's stable identity across ticks
// (e.g. for per-ball trail rendering) -- it must survive repeated
// stepProjectile calls, not silently reset to the default-constructed
// 0 after the first tick.
TEST(StepProjectileTest, PreservesIdAcrossTicks) {
    GameMap const map = makeFlatGroundMap();
    ProjectileState state;
    state.spawn.id = 42;
    state.live.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 5000 * mm};

    for (int i = 0; i < 3; ++i) {
        state = stepProjectile(state, map, tickFromNanos(0));
        EXPECT_EQ(state.spawn.id, 42u) << "tick " << i;
    }
}

// Regression: owner (the firer's stable agent id) must survive stepping too --
// the owner self-collision grace depends on it, and a dropped owner is
// masked whenever the sole firer is the ego (id 0).
TEST(StepProjectileTest, PreservesOwnerAcrossTicks) {
    GameMap const map = makeFlatGroundMap();
    ProjectileState state;
    state.spawn.owner = 7;
    state.live.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 5000 * mm};

    for (int i = 0; i < 3; ++i) {
        state = stepProjectile(state, map, tickFromNanos(0));
        EXPECT_EQ(state.spawn.owner, 7u) << "tick " << i;
    }
}

// Regression: owner_team (stamped once at spawn from the firer's AgentSpawn::team_id -- see
// ProjectileSpawn::owner_team's own comment) must likewise survive stepping unchanged --
// applyExplosionForce reads it directly off the projectile rather than looking the firer's team up
// live, precisely so a dead firer's splash still resolves the right friendly-fire team.
TEST(StepProjectileTest, PreservesOwnerTeamAcrossTicks) {
    GameMap const map = makeFlatGroundMap();
    ProjectileState state;
    state.spawn.owner_team = 3;
    state.live.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 5000 * mm};

    for (int i = 0; i < 3; ++i) {
        state = stepProjectile(state, map, tickFromNanos(0));
        EXPECT_EQ(state.spawn.owner_team, 3) << "tick " << i;
    }
}

// Regression test: prev_position must track where the ball *was*
// before this tick (the other end of this tick's swept path), not its
// spawn point or its own post-step position.
TEST(StepProjectileTest, PrevPositionTracksWhereItWasBeforeThisTick) {
    GameMap const map = makeFlatGroundMap();
    ProjectileState state;
    state.live.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 5000 * mm};

    ProjectileState const after_first_tick = stepProjectile(state, map, tickFromNanos(0));
    EXPECT_EQ(after_first_tick.live.prev_position.x, state.live.position.x);
    EXPECT_EQ(after_first_tick.live.prev_position.y, state.live.position.y);
    EXPECT_EQ(after_first_tick.live.prev_position.z, state.live.position.z);

    ProjectileState const after_second_tick =
        stepProjectile(after_first_tick, map, tickFromNanos(0));
    EXPECT_EQ(after_second_tick.live.prev_position.z, after_first_tick.live.position.z);
}

TEST(StepProjectileTest, RestsCloseToGroundHeightPlusRadius) {
    // Starting already at rest exactly on the surface: a bouncy ball
    // never perfectly stops on perfectly flat ground (each tick's
    // gravity nudge re-triggers a tiny bounce -- a real, if oddly
    // perpetual, consequence of high restitution + discrete ticks, not
    // a bug), but it should stay within a small band of the resting
    // height throughout, never sinking through the floor or flying away.
    GameMap const map = makeFlatGroundMap();
    TestBall const ball;
    double const radius_mm = asMm(ball.collisionVolume().radius_mm);
    ProjectileState state;
    state.live.position =
        Vec3Point<ExactLength>{0 * mm, 0 * mm, static_cast<Millimeters>(radius_mm) * mm};

    for (int i = 0; i < 50; ++i) {
        state = stepProjectile(state, map, tickFromNanos(0));
        EXPECT_QUANTITY_NEAR(radius_mm * mm, state.live.position.z, 50.0 * mm) << "tick " << i;
    }
}

TEST(StepProjectileTest, GroundBounceMatchesRestitutionForHeadOnImpact) {
    GameMap const map = makeFlatGroundMap();
    TestBall const ball;
    ProjectileState state;
    state.live.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 5000 * mm};

    for (int i = 0; i < 200; ++i) {
        ProjectileState const next = stepProjectile(state, map, tickFromNanos(0));
        if (state.live.velocity.z < 0 * mm / s && next.live.velocity.z > 0 * mm / s) {
            // This tick's clamp+bounce just fired: a purely vertical
            // drop on flat ground is a head-on hit (no tangential
            // component to redirect into), so the formula reduces to an
            // exact reflection scaled by the ball's restitution.
            double const ratio =
                static_cast<double>(next.live.velocity.z.numerical_value_in(mm / s)) /
                -static_cast<double>(state.live.velocity.z.numerical_value_in(mm / s));
            EXPECT_NEAR(ratio, ball.restitution(), 0.05);
            return;
        }
        state = next;
    }
    FAIL() << "ball never bounced off the ground";
}

namespace {
StructurePrimitive wallBox(double cx, double cy, double cz, double hx, double hy, double hz) {
    StructurePrimitive s;
    s.kind = StructureKind::k_box;
    s.center_x_mm = cx;
    s.center_y_mm = cy;
    s.center_z_mm = cz;
    s.half_x_mm = hx;
    s.half_y_mm = hy;
    s.half_z_mm = hz;
    return s;
}
}  // namespace

TEST(StepProjectileTest, WallBounceMatchesRestitution) {
    GameMap map = makeFlatGroundMap();
    map.structures.push_back(wallBox(60'500, 0, 1000, 500, 2000, 2000));  // face at x=60000mm
    TestBall const ball;
    ProjectileState state;
    state.live.position = Vec3Point<ExactLength>{
        59000 * mm, 0 * mm, static_cast<Millimeters>(asMm(ball.collisionVolume().radius_mm)) * mm};
    state.live.velocity =
        Vec3<ExactSpeed>{5000 * mm / s, 0 * mm / s, 0 * mm / s};  // heading toward the +x wall

    for (int i = 0; i < 50; ++i) {
        ProjectileState const next = stepProjectile(state, map, tickFromNanos(0));
        if (state.live.velocity.x > 0 * mm / s && next.live.velocity.x < 0 * mm / s) {
            double const ratio =
                static_cast<double>(next.live.velocity.x.numerical_value_in(mm / s)) /
                -static_cast<double>(state.live.velocity.x.numerical_value_in(mm / s));
            EXPECT_NEAR(ratio, ball.restitution(), 0.05);
            return;
        }
        state = next;
    }
    FAIL() << "ball never bounced off the wall";
}

// --- stepProjectile: a frustum and a sphere are structures like a box ---

namespace {
StructurePrimitive testFrustum() {
    StructurePrimitive s;
    s.kind = StructureKind::k_frustum;
    s.center_x_mm = 5000.0;
    s.center_z_mm = 1500.0;
    s.half_z_mm = 1500.0;
    s.radius_mm = 2000.0;
    s.top_radius_mm = 1200.0;
    return s;
}

StructurePrimitive testSphere() {
    StructurePrimitive s;
    s.kind = StructureKind::k_sphere;
    s.center_x_mm = 5000.0;
    s.center_z_mm = 1500.0;
    s.radius_mm = 1500.0;
    return s;
}

// Flies `state` at the only structure of `map` until the first tick with a structure contact.
// Returns that tick's result, or nullopt if none within 60 ticks.
std::optional<std::pair<ProjectileState, ProjectileState>> firstStructureContact(
    GameMap const& map, ProjectileState state) {
    for (int i = 0; i < 60; ++i) {
        ProjectileState const next =
            stepProjectile(state, map, tickFromNanos(0), freeHeading(), std::span{map.structures});
        if (next.scratch.impact_solid >= 0) return std::pair{state, next};
        if (next.live.should_despawn) return std::nullopt;
        state = next;
    }
    return std::nullopt;
}

ProjectileState roundAtStructureHeight(double speed_mm_s) {
    ProjectileState state;
    state.live.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 1500 * mm};
    state.live.prev_position = state.live.position;
    state.live.velocity =
        Vec3<ExactSpeed>{static_cast<Millimeters>(speed_mm_s) * mm / s, 0 * mm / s, 0 * mm / s};
    return state;
}

double centreMm(ExactLength v) { return static_cast<double>(v.numerical_value_in(mm)); }
}  // namespace

TEST(StepProjectileTest, BallBouncesOffAFrustumAndASphereAndNeverEndsInsideThem) {
    for (StructurePrimitive const& solid : {testFrustum(), testSphere()}) {
        GameMap map = makeFlatGroundMap();
        map.structures.push_back(solid);
        auto const hit = firstStructureContact(map, roundAtStructureHeight(20000.0));
        ASSERT_TRUE(hit.has_value()) << static_cast<int>(solid.kind);
        auto const& [before, after] = *hit;
        EXPECT_EQ(after.scratch.impact_solid, 0) << static_cast<int>(solid.kind);
        EXPECT_FALSE(after.live.should_despawn);
        EXPECT_GT(before.live.velocity.x, 0 * mm / s);
        EXPECT_LT(after.live.velocity.x, 0 * mm / s) << "no reflection off " << int(solid.kind);
        Vec3<double> const c{centreMm(after.live.position.x), centreMm(after.live.position.y),
                             centreMm(after.live.position.z)};
        EXPECT_FALSE(structureContainsPoint(solid, c)) << static_cast<int>(solid.kind);
        // The contact registers at the surface, not somewhere short of it.
        EXPECT_GT(c.x, solid.center_x_mm - std::max(solid.radius_mm, solid.top_radius_mm) -
                           2.0 * asMm(TestBall{}.collisionVolume().radius_mm) - 100.0);
    }
}

TEST(StepProjectileTest, ChaingunRoundDespawnsOnAFrustumAndOnASphere) {
    for (StructurePrimitive const& solid : {testFrustum(), testSphere()}) {
        GameMap map = makeFlatGroundMap();
        map.structures.push_back(solid);
        ProjectileState round = roundAtStructureHeight(60000.0);
        round.spawn.weapon = referenceWeapon(weapon::ProjectileType::k_bullet_light);
        auto const hit = firstStructureContact(map, round);
        ASSERT_TRUE(hit.has_value()) << static_cast<int>(solid.kind);
        EXPECT_EQ(hit->second.scratch.impact_solid, 0);
        EXPECT_TRUE(hit->second.live.should_despawn);
    }
}

// --- stepProjectile: play_bounds confines suits only, never a projectile ----
// Projectiles keep clamping at the map's own extent
// and never see GameMap::play_bounds.

TEST(StepProjectileTest, PlayBoundsNeverClampsAProjectileInFlight) {
    GameMap map = makeFlatGroundMap();  // 200m wide: the true wall is at x=+-100000mm
    map.play_bounds = PlayBoundsMm{-20000.0, 20000.0, -20000.0, 20000.0};
    TestBall const ball;
    ProjectileState state;
    state.live.position = Vec3Point<ExactLength>{
        19000 * mm, 0 * mm, static_cast<Millimeters>(asMm(ball.collisionVolume().radius_mm)) * mm};
    // 150 m/s: crosses the +-20000mm inset bound within this one tick.
    state.live.velocity = Vec3<ExactSpeed>{150'000 * mm / s, 0 * mm / s, 0 * mm / s};

    ProjectileState const next = stepProjectile(state, map, tickFromNanos(0));

    EXPECT_GT(next.live.position.x, 20000 * mm);  // sailed straight through the inset boundary
    EXPECT_GT(next.live.velocity.x, 0 * mm / s);  // no bounce -- the inset bound is invisible to it
}

TEST(StepProjectileTest, PlayBoundsSetStillLetsTheRealMapExtentStampIt) {
    GameMap map = makeFlatGroundMap();
    map.play_bounds = PlayBoundsMm{-20000.0, 20000.0, -20000.0, 20000.0};  // far inside the extent
    Length const half_width = map.width_m * 1000.0 / 2.0 * mm;
    TestBall const ball;
    ProjectileState state;
    state.live.position = Vec3Point<ExactLength>{
        99000 * mm, 0 * mm, static_cast<Millimeters>(asMm(ball.collisionVolume().radius_mm)) * mm};
    state.live.velocity = Vec3<ExactSpeed>{5000 * mm / s, 0 * mm / s, 0 * mm / s};

    for (int i = 0; i < 50; ++i) {
        ProjectileState const next = stepProjectile(state, map, tickFromNanos(0));
        if (next.live.left_map_at.has_value()) {
            EXPECT_GE(Length{next.live.position.x}, half_width);
            EXPECT_FALSE(next.live.should_despawn);
            return;
        }
        EXPECT_LE(Length{next.live.position.x}, half_width);
        state = next;
    }
    FAIL() << "ball never left the true map extent";
}

// --- stepProjectile: non-bouncing weapons despawn on impact instead ---

TEST(StepProjectileTest, ChaingunRoundDespawnsWithoutBouncingOnGroundImpact) {
    GameMap const map = makeFlatGroundMap();
    ProjectileState state;
    state.spawn.weapon = referenceWeapon(weapon::ProjectileType::k_bullet_light);
    state.live.position =
        Vec3Point<ExactLength>{0 * mm, 0 * mm, 100 * mm};  // about to hit the ground next tick
    state.live.velocity = Vec3<ExactSpeed>{0 * mm / s, 0 * mm / s, -50'000 * mm / s};

    ProjectileState const next = stepProjectile(state, map, tickFromNanos(0));

    EXPECT_TRUE(next.live.should_despawn);
    // Unlike a bouncing weapon, velocity isn't reflected -- it's left as
    // whatever the gravity/drag integration produced (don't care about
    // its exact sign, just that it wasn't bounced back positive the way
    // GroundBounceMatchesRestitutionForHeadOnImpact's TestBall is).
    EXPECT_LE(next.live.velocity.z, 0 * mm / s);
}

TEST(StepProjectileTest, DiscLauncherDespawnsOnFirstImpact) {
    GameMap const map = makeFlatGroundMap();
    ProjectileState state;
    state.spawn.weapon = referenceWeapon(weapon::ProjectileType::k_disc);
    state.live.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 100 * mm};
    state.live.velocity = Vec3<ExactSpeed>{0 * mm / s, 0 * mm / s, -50'000 * mm / s};

    ProjectileState const next = stepProjectile(state, map, tickFromNanos(0));

    EXPECT_TRUE(next.live.should_despawn);
}

// Like the disc/chaingun round, a non-bouncing weapon (the shuriken's
// contact rule does not bounce) despawns on its first terrain contact instead of reflecting.
TEST(StepProjectileTest, ShurikenDespawnsWithoutBouncingOnGroundImpact) {
    GameMap const map = makeFlatGroundMap();
    ProjectileState state;
    state.spawn.weapon = weapon::WeaponType::k_shuriken_launcher_s;
    ASSERT_FALSE(contactRule(state, tickFromNanos(0)).bounces);
    state.live.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 100 * mm};
    state.live.velocity = Vec3<ExactSpeed>{0 * mm / s, 0 * mm / s, -50'000 * mm / s};

    ProjectileState const next = stepProjectile(state, map, tickFromNanos(0));

    EXPECT_TRUE(next.live.should_despawn);
    // Unlike a bouncing weapon, velocity isn't reflected -- it stays whatever the gravity/drag
    // integration produced (still descending), never flipped back positive.
    EXPECT_LE(next.live.velocity.z, 0 * mm / s);
}

// Discs are self-propelled: gravity never bends their trajectory (unique to
// the disc), while every ballistic kind still drops.
TEST(StepProjectileTest, DiscIgnoresGravityBallisticKindsDrop) {
    GameMap const map = makeFlatGroundMap();
    ProjectileState disc;
    disc.spawn.weapon = referenceWeapon(weapon::ProjectileType::k_disc);
    disc.live.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 10'000 * mm};
    disc.live.velocity = Vec3<ExactSpeed>{30'000 * mm / s, 0 * mm / s, 0 * mm / s};
    ProjectileState const disc_next = stepProjectile(disc, map, tickFromNanos(0));
    EXPECT_EQ(disc_next.live.velocity.z, 0 * mm / s);
    EXPECT_EQ(toMillimeters(disc_next.live.position.z), 10'000);

    ProjectileState grenade = disc;
    grenade.spawn.weapon = referenceWeapon(weapon::ProjectileType::k_grenade);
    ProjectileState const grenade_next = stepProjectile(grenade, map, tickFromNanos(0));
    EXPECT_LT(grenade_next.live.velocity.z, 0 * mm / s);
}

// The bolt is ballistic -- unlike the disc/shuriken above, gravity
// bends its trajectory over a real flight, dropping it below its own launch height over 100 ticks
// at zero pitch (a horizontal launch).
TEST(StepProjectileTest, BoltDropsUnderGravityOver100TicksAtZeroPitch) {
    GameMap const map = makeFlatGroundMap();
    ProjectileState state;
    state.spawn.weapon = referenceWeapon(weapon::ProjectileType::k_bolt);
    // High up and moving fast horizontally, so it neither hits the ground nor leaves the map over
    // the whole run -- this test is purely about the z-axis actually dropping.
    state.live.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 50'000 * mm};
    state.live.velocity = Vec3<ExactSpeed>{50'000 * mm / s, 0 * mm / s, 0 * mm / s};

    for (int i = 0; i < 100; ++i) {
        state = stepProjectile(state, map, tickFromNanos(0));
        ASSERT_FALSE(state.live.should_despawn) << "tick " << i;
    }
    EXPECT_LT(toMillimeters(state.live.position.z), 50'000);
    EXPECT_LT(state.live.velocity.z, 0 * mm / s);
}

// Flies exactly like the disc -- self-propelled, gravity never bends its
// trajectory -- over a long flight (200 ticks), not just the one tick
// DiscIgnoresGravityBallisticKindsDrop checks above.
TEST(StepProjectileTest, ShurikenIgnoresGravityOver200Ticks) {
    GameMap const map = makeFlatGroundMap();
    ProjectileState state;
    state.spawn.weapon = weapon::WeaponType::k_shuriken_launcher_s;
    // High up and drifting only slowly sideways, so it neither hits the ground nor leaves the map
    // over the whole 200-tick run -- this test is purely about the z-axis staying untouched.
    state.live.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 50'000 * mm};
    state.live.velocity = Vec3<ExactSpeed>{1000 * mm / s, 0 * mm / s, 0 * mm / s};

    for (int i = 0; i < 200; ++i) {
        state = stepProjectile(state, map, tickFromNanos(0));
        ASSERT_FALSE(state.live.should_despawn) << "tick " << i;
        EXPECT_EQ(state.live.velocity.z, 0 * mm / s) << "tick " << i;
    }
    EXPECT_EQ(toMillimeters(state.live.position.z), 50'000);
}

// --- stepProjectile: grenade fuse/bounce-window ---

TEST(StepProjectileTest, GrenadeBouncesNormallyBeforeBounceWindowElapses) {
    GameMap const map = makeFlatGroundMap();
    ProjectileState state;
    state.spawn.weapon = referenceWeapon(weapon::ProjectileType::k_grenade);
    state.spawn.spawn_timestamp = tickFromNanos(0);
    state.live.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 100 * mm};
    state.live.velocity = Vec3<ExactSpeed>{0 * mm / s, 0 * mm / s, -50'000 * mm / s};

    TickPoint const now = tickFromNanos(500'000'000);  // 0.5s -- still within the 1s bounce window
    ProjectileState const next = stepProjectile(state, map, now);

    EXPECT_FALSE(next.live.should_despawn);
    EXPECT_GT(next.live.velocity.z, 0 * mm / s);  // bounced back up
}

TEST(StepProjectileTest, GrenadeDespawnsWithoutBouncingOnImpactAfterBounceWindow) {
    GameMap const map = makeFlatGroundMap();
    ProjectileState state;
    state.spawn.weapon = referenceWeapon(weapon::ProjectileType::k_grenade);
    state.spawn.spawn_timestamp = tickFromNanos(0);
    state.live.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 100 * mm};
    state.live.velocity = Vec3<ExactSpeed>{0 * mm / s, 0 * mm / s, -50'000 * mm / s};

    TickPoint const now = tickFromNanos(1'500'000'000);  // 1.5s -- past the 1s bounce window
    ProjectileState const next = stepProjectile(state, map, now);

    EXPECT_TRUE(next.live.should_despawn);
}

TEST(StepProjectileTest, GrenadeHardFuseFiresMidAirWithNoImpactAtAll) {
    GameMap const map = makeFlatGroundMap();
    ProjectileState state;
    state.spawn.weapon = referenceWeapon(weapon::ProjectileType::k_grenade);
    state.spawn.spawn_timestamp = tickFromNanos(0);
    state.live.position = Vec3Point<ExactLength>{
        0 * mm, 0 * mm, 50'000 * mm};  // high in the air, nowhere near the ground
    state.live.velocity = Vec3<ExactSpeed>{1000 * mm / s, 0 * mm / s, 0 * mm / s};

    TickPoint const now = tickFromNanos(2'000'000'000);  // exactly the 2s hard fuse
    ProjectileState const next = stepProjectile(state, map, now);

    EXPECT_TRUE(next.live.should_despawn);
}

// --- isProjectileExpired ---

TEST(IsProjectileExpiredTest, FalseBeforeLifetimeElapsed) {
    TestBall const ball;
    ProjectileState p;
    p.spawn.spawn_timestamp = tickFromNanos(1'000'000'000);
    EXPECT_FALSE(isProjectileExpired(p, p.spawn.spawn_timestamp + ball.lifetime() - 1 * ns));
}

TEST(IsProjectileExpiredTest, TrueAfterLifetimeElapsed) {
    TestBall const ball;
    ProjectileState p;
    p.spawn.spawn_timestamp = tickFromNanos(1'000'000'000);
    EXPECT_TRUE(isProjectileExpired(p, p.spawn.spawn_timestamp + ball.lifetime()));
}

// "shatters after 5[s] travel time" -- data-only kind (no dedicated C++
// entity class), so the lifetime comes straight off yieldPropertiesForWeapon rather than a
// class method. Alive one tick short of it, gone exactly at it (4.99s / 5.00s at the documented
// 5s lifetime).
TEST(IsProjectileExpiredTest, ShurikenAliveOneNanosecondBeforeLifetimeGoneExactlyAtIt) {
    NanosecondI64 const lifetime =
        yieldPropertiesForWeapon(weapon::WeaponType::k_shuriken_launcher_s).lifetime;
    ProjectileState p;
    p.spawn.weapon = weapon::WeaponType::k_shuriken_launcher_s;
    p.spawn.spawn_timestamp = tickFromNanos(1'000'000'000);
    EXPECT_FALSE(isProjectileExpired(p, p.spawn.spawn_timestamp + lifetime - 1 * ns));
    EXPECT_TRUE(isProjectileExpired(p, p.spawn.spawn_timestamp + lifetime));
}

// --- resolveProjectileCollisions ---

TEST(ResolveProjectileCollisionsTest, BallVsBallConservesMomentumAndSeparatesThem) {
    std::vector<ProjectileState> balls(2);
    balls[0].live.position = Vec3Point<ExactLength>{-100 * mm, 0 * mm, 1000 * mm};
    balls[0].live.prev_position = balls[0].live.position;  // already overlapping at the start
    balls[0].live.velocity =
        Vec3<ExactSpeed>{3000 * mm / s, 0 * mm / s, 0 * mm / s};  // approaching +x
    balls[1].live.position = Vec3Point<ExactLength>{100 * mm, 0 * mm, 1000 * mm};
    balls[1].live.prev_position = balls[1].live.position;
    balls[1].live.velocity =
        Vec3<ExactSpeed>{-1000 * mm / s, 0 * mm / s, 0 * mm / s};  // approaching -x

    PlayerState ego = freshAgent();
    ego.live.body.position =
        Vec3Point<ExactLength>{1'000'000 * mm, 0 * mm, 0 * mm};  // far away, uninvolved

    double const momentum_before =
        static_cast<double>(balls[0].live.velocity.x.numerical_value_in(mm / s)) +
        static_cast<double>(balls[1].live.velocity.x.numerical_value_in(mm / s));

    // Same position for "prev" and "current" -- already overlapping at
    // both ends of a zero-length sweep, exactly like the un-swept case.
    resolveEgoCollisions(ego, tickFromNanos(0), balls);

    double const momentum_after =
        static_cast<double>(balls[0].live.velocity.x.numerical_value_in(mm / s)) +
        static_cast<double>(balls[1].live.velocity.x.numerical_value_in(mm / s));
    EXPECT_NEAR(momentum_before, momentum_after, 5.0);  // mm/s, rounding tolerance
    // No longer approaching: ball 0 should now be moving slower/away in
    // +x than ball 1, i.e. they're separating along the contact normal.
    EXPECT_GT(balls[1].live.velocity.x - balls[0].live.velocity.x, -1.0 * mm / s);
}

// The direct verification that dropping the Projectile template
// parameter actually works per-pair: a chaingun round and a grenade
// (different radius/mass/restitution) overlapping in the *same* vector
// must each use their own properties, not one cached/shared value.
// A grenade (has_explosion) is not a fit fixture for "two different projectiles bounce off
// each other" -- the pair rule detonates any small-vs-explosive hit instead of
// bouncing it (see the dedicated Bullet*Explosive tests below). Uses a chaingun round against a
// non-exploding TestBall instead, which still exercises the same "each element's own
// radius/mass/restitution, not a shared value" contract this test is actually about.
TEST(ResolveProjectileCollisionsTest, BallVsBallLooksUpEachElementsOwnPropertiesIndependently) {
    ChaingunRound const round;
    TestBall const ball;
    double const combined_radius =
        asMm(round.collisionVolume().radius_mm + ball.collisionVolume().radius_mm);

    std::vector<ProjectileState> projectiles(2);
    projectiles[0].spawn.weapon = referenceWeapon(weapon::ProjectileType::k_bullet_light);
    projectiles[0].live.position = Vec3Point<ExactLength>{
        static_cast<Millimeters>(-combined_radius / 2.0 + 5.0) * mm, 0 * mm, 1000 * mm};
    projectiles[0].live.prev_position = projectiles[0].live.position;
    projectiles[0].live.velocity = Vec3<ExactSpeed>{2000 * mm / s, 0 * mm / s, 0 * mm / s};
    projectiles[1].spawn.weapon = referenceWeapon(weapon::ProjectileType::k_ball);
    projectiles[1].live.position = Vec3Point<ExactLength>{
        static_cast<Millimeters>(combined_radius / 2.0 - 5.0) * mm, 0 * mm, 1000 * mm};
    projectiles[1].live.prev_position = projectiles[1].live.position;
    projectiles[1].live.velocity = Vec3<ExactSpeed>{-2000 * mm / s, 0 * mm / s, 0 * mm / s};

    PlayerState ego = freshAgent();
    ego.live.body.position =
        Vec3Point<ExactLength>{1'000'000 * mm, 0 * mm, 0 * mm};  // far away, uninvolved

    resolveEgoCollisions(ego, tickFromNanos(0), projectiles);

    // The round triggers on the contact (it despawns), the ball
    // continues and takes the perfectly inelastic share of the round's momentum along the normal.
    // With each element's own mass the lighter round moves the heavier ball by less than half the
    // closing speed (a shared mass would split it exactly in half); the overlap itself is only
    // found with each element's own radius.
    ASSERT_TRUE(projectiles[0].live.should_despawn);
    EXPECT_FALSE(projectiles[1].live.should_despawn);
    double const closing_speed = 4000.0;
    double const ball_velocity_change =
        static_cast<double>(projectiles[1].live.velocity.x.numerical_value_in(mm / s)) - (-2000.0);
    EXPECT_GT(ball_velocity_change, 0.0);
    EXPECT_LT(ball_velocity_change, closing_speed / 2.0);
}

// --- The bullet-detonates-explosive pair rule ---

// A chaingun round (isSmall) sweeping through a grenade (has_explosion) detonates it: both
// despawn, no velocity exchange -- the general "a bullet detonates an explosive projectile" rule,
// not special-cased to the protector turret.
TEST(ResolveProjectileCollisionsTest, BulletSweepingThroughAnExplosiveDetonatesBoth) {
    ChaingunRound const round;
    GrenadeProjectile const grenade;
    double const combined_radius =
        asMm(round.collisionVolume().radius_mm + grenade.collisionVolume().radius_mm);

    std::vector<ProjectileState> projectiles(2);
    projectiles[0].spawn.weapon = referenceWeapon(weapon::ProjectileType::k_bullet_light);
    projectiles[0].live.position = Vec3Point<ExactLength>{
        static_cast<Millimeters>(-combined_radius / 2.0 + 5.0) * mm, 0 * mm, 1000 * mm};
    projectiles[0].live.prev_position = projectiles[0].live.position;
    projectiles[0].live.velocity = Vec3<ExactSpeed>{2000 * mm / s, 0 * mm / s, 0 * mm / s};
    projectiles[1].spawn.weapon = weapon::WeaponType::k_grenade_bouncy_explosive;
    projectiles[1].live.position = Vec3Point<ExactLength>{
        static_cast<Millimeters>(combined_radius / 2.0 - 5.0) * mm, 0 * mm, 1000 * mm};
    projectiles[1].live.prev_position = projectiles[1].live.position;
    projectiles[1].live.velocity = Vec3<ExactSpeed>{-2000 * mm / s, 0 * mm / s, 0 * mm / s};

    PlayerState ego = freshAgent();
    ego.live.body.position =
        Vec3Point<ExactLength>{1'000'000 * mm, 0 * mm, 0 * mm};  // far away, uninvolved

    resolveEgoCollisions(ego, tickFromNanos(0), projectiles);

    EXPECT_TRUE(projectiles[0].live.should_despawn);
    EXPECT_TRUE(projectiles[1].live.should_despawn);
}

// A chaingun round sweeping through a non-exploding large (a TestBall) does not detonate it --
// only an explosive kind is detonated by a bullet hit. The round ends at the contact (it triggers)
// and the ball flies on, pushed.
TEST(ResolveProjectileCollisionsTest, BulletSweepingThroughANonExplosiveLargePushesItOn) {
    ChaingunRound const round;
    TestBall const ball;
    double const combined_radius =
        asMm(round.collisionVolume().radius_mm + ball.collisionVolume().radius_mm);

    std::vector<ProjectileState> projectiles(2);
    projectiles[0].spawn.weapon = referenceWeapon(weapon::ProjectileType::k_bullet_light);
    projectiles[0].live.position = Vec3Point<ExactLength>{
        static_cast<Millimeters>(-combined_radius / 2.0 + 5.0) * mm, 0 * mm, 1000 * mm};
    projectiles[0].live.prev_position = projectiles[0].live.position;
    projectiles[0].live.velocity = Vec3<ExactSpeed>{2000 * mm / s, 0 * mm / s, 0 * mm / s};
    projectiles[1].spawn.weapon = referenceWeapon(weapon::ProjectileType::k_ball);
    projectiles[1].live.position = Vec3Point<ExactLength>{
        static_cast<Millimeters>(combined_radius / 2.0 - 5.0) * mm, 0 * mm, 1000 * mm};
    projectiles[1].live.prev_position = projectiles[1].live.position;
    projectiles[1].live.velocity = Vec3<ExactSpeed>{-500 * mm / s, 0 * mm / s, 0 * mm / s};

    PlayerState ego = freshAgent();
    ego.live.body.position =
        Vec3Point<ExactLength>{1'000'000 * mm, 0 * mm, 0 * mm};  // far away, uninvolved

    Vec3Point<ExactLength> const ball_before = projectiles[1].live.position;
    resolveEgoCollisions(ego, tickFromNanos(0), projectiles);

    EXPECT_TRUE(projectiles[0].live.should_despawn);
    EXPECT_FALSE(projectiles[1].live.should_despawn);
    EXPECT_GT(projectiles[1].live.velocity.x, -500 * mm / s);  // pushed along the bullet's +x
    EXPECT_QUANTITY_EQ(ball_before.x, projectiles[1].live.position.x);  // never set back
    EXPECT_QUANTITY_EQ(ball_before.z, projectiles[1].live.position.z);
}

// The shuriken has no explosion
// (yieldPropertiesForWeapon(referenceWeapon(the shuriken)).has_explosion is false), so the
// small-vs-exploding-large rule does not apply to it. Both the
// chaingun round and the shuriken trigger on a projectile contact (neither bounces), so both end
// at the contact and neither velocity changes.
TEST(ResolveProjectileCollisionsTest, BulletSweepingThroughAShurikenEndsBothAtTheContact) {
    ASSERT_FALSE(yieldPropertiesForWeapon(weapon::WeaponType::k_shuriken_launcher_s).has_explosion);
    ChaingunRound const round;
    MilliMeterF64 const shuriken_radius = weapon::describe(weapon::ProjectileType::k_disc).radius;
    double const combined_radius = asMm(round.collisionVolume().radius_mm + shuriken_radius);

    std::vector<ProjectileState> projectiles(2);
    projectiles[0].spawn.weapon = referenceWeapon(weapon::ProjectileType::k_bullet_light);
    projectiles[0].live.position = Vec3Point<ExactLength>{
        static_cast<Millimeters>(-combined_radius / 2.0 + 5.0) * mm, 0 * mm, 1000 * mm};
    projectiles[0].live.prev_position = projectiles[0].live.position;
    projectiles[0].live.velocity = Vec3<ExactSpeed>{2000 * mm / s, 0 * mm / s, 0 * mm / s};
    projectiles[1].spawn.weapon = weapon::WeaponType::k_shuriken_launcher_s;
    projectiles[1].live.position = Vec3Point<ExactLength>{
        static_cast<Millimeters>(combined_radius / 2.0 - 5.0) * mm, 0 * mm, 1000 * mm};
    projectiles[1].live.prev_position = projectiles[1].live.position;
    projectiles[1].live.velocity = Vec3<ExactSpeed>{-500 * mm / s, 0 * mm / s, 0 * mm / s};

    PlayerState ego = freshAgent();
    ego.live.body.position =
        Vec3Point<ExactLength>{1'000'000 * mm, 0 * mm, 0 * mm};  // far away, uninvolved

    ASSERT_TRUE(triggersOnProjectileContact(projectiles[0], tickFromNanos(0)));
    ASSERT_TRUE(triggersOnProjectileContact(projectiles[1], tickFromNanos(0)));
    resolveEgoCollisions(ego, tickFromNanos(0), projectiles);

    EXPECT_TRUE(projectiles[0].live.should_despawn);
    EXPECT_TRUE(projectiles[1].live.should_despawn);
    EXPECT_EQ(projectiles[1].live.velocity.x, -500 * mm / s);
}

// Two small rounds (chaingun) on a head-on collision course pass straight
// through each other -- the small-small cut (see isSmall / the pair loop):
// velocities and positions come out exactly as they went in, no deflection.
TEST(ResolveProjectileCollisionsTest, TwoSmallRoundsPassThroughEachOther) {
    ChaingunRound const round;
    double const combined = 2.0 * asMm(round.collisionVolume().radius_mm);

    std::vector<ProjectileState> rounds(2);
    rounds[0].spawn.weapon = referenceWeapon(weapon::ProjectileType::k_bullet_light);
    rounds[0].live.position = Vec3Point<ExactLength>{
        static_cast<Millimeters>(-combined / 2.0 + 5.0) * mm, 0 * mm, 1000 * mm};
    rounds[0].live.prev_position =
        rounds[0].live.position;  // already overlapping, zero-length sweep
    rounds[0].live.velocity = Vec3<ExactSpeed>{2000 * mm / s, 0 * mm / s, 0 * mm / s};
    rounds[1].spawn.weapon = referenceWeapon(weapon::ProjectileType::k_bullet_light);
    rounds[1].live.position = Vec3Point<ExactLength>{
        static_cast<Millimeters>(combined / 2.0 - 5.0) * mm, 0 * mm, 1000 * mm};
    rounds[1].live.prev_position = rounds[1].live.position;
    rounds[1].live.velocity = Vec3<ExactSpeed>{-2000 * mm / s, 0 * mm / s, 0 * mm / s};

    PlayerState ego = freshAgent();
    ego.live.body.position =
        Vec3Point<ExactLength>{1'000'000 * mm, 0 * mm, 0 * mm};  // far away, uninvolved
    resolveEgoCollisions(ego, tickFromNanos(0), rounds);

    EXPECT_EQ(rounds[0].live.velocity.x, 2000 * mm / s);  // untouched -- passed through
    EXPECT_EQ(rounds[1].live.velocity.x, -2000 * mm / s);
    EXPECT_FALSE(rounds[0].live.should_despawn);
    EXPECT_FALSE(rounds[1].live.should_despawn);
}

// The cut is small-small ONLY: a small round overlapping a large ball still
// interacts with it -- the round ends at the contact and the ball is pushed along the round's
// direction.
TEST(ResolveProjectileCollisionsTest, SmallRoundStillPushesALargeBall) {
    ChaingunRound const round;
    TestBall const ball;
    double const combined =
        asMm(round.collisionVolume().radius_mm + ball.collisionVolume().radius_mm);

    std::vector<ProjectileState> projectiles(2);
    projectiles[0].spawn.weapon = referenceWeapon(weapon::ProjectileType::k_bullet_light);
    projectiles[0].live.position = Vec3Point<ExactLength>{
        static_cast<Millimeters>(-combined / 2.0 + 5.0) * mm, 0 * mm, 1000 * mm};
    projectiles[0].live.prev_position = projectiles[0].live.position;
    projectiles[0].live.velocity = Vec3<ExactSpeed>{2000 * mm / s, 0 * mm / s, 0 * mm / s};
    projectiles[1].spawn.weapon = referenceWeapon(weapon::ProjectileType::k_ball);
    projectiles[1].live.position = Vec3Point<ExactLength>{
        static_cast<Millimeters>(combined / 2.0 - 5.0) * mm, 0 * mm, 1000 * mm};
    projectiles[1].live.prev_position = projectiles[1].live.position;
    projectiles[1].live.velocity = Vec3<ExactSpeed>{-500 * mm / s, 0 * mm / s, 0 * mm / s};

    PlayerState ego = freshAgent();
    ego.live.body.position =
        Vec3Point<ExactLength>{1'000'000 * mm, 0 * mm, 0 * mm};  // far away, uninvolved
    Vec3Point<ExactLength> const ball_before = projectiles[1].live.position;
    resolveEgoCollisions(ego, tickFromNanos(0), projectiles);

    EXPECT_TRUE(projectiles[0].live.should_despawn);
    EXPECT_GT(projectiles[1].live.velocity.x, -500 * mm / s);
    EXPECT_QUANTITY_EQ(ball_before.x, projectiles[1].live.position.x);  // keeps its input position
    EXPECT_QUANTITY_EQ(ball_before.z, projectiles[1].live.position.z);
}

TEST(ResolveProjectileCollisionsTest, BallHittingEgoBarelyMovesTheHeavierEgo) {
    suit::SuitType const suit = suit::SuitType::k_light;
    TestBall const ball;
    std::vector<ProjectileState> balls(1);
    // Ego capsule spans z=[0, suit::describe(suit).height]; place the ball
    // overlapping its midsection, approaching from +x.
    balls[0].live.position = Vec3Point<ExactLength>{
        static_cast<Millimeters>(
            asMm(suit::describe(suit).radius + ball.collisionVolume().radius_mm) - 50.0) *
            mm,
        0 * mm, static_cast<Millimeters>(asMm(suit::describe(suit).height) / 2.0) * mm};
    balls[0].live.prev_position = balls[0].live.position;
    balls[0].live.velocity = Vec3<ExactSpeed>{-10000 * mm / s, 0 * mm / s, 0 * mm / s};

    PlayerState ego = freshAgent();
    ego.live.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    ego.live.body.velocity = Vec3<ExactSpeed>{0 * mm / s, 0 * mm / s, 0 * mm / s};

    resolveEgoCollisions(ego, tickFromNanos(0), balls);

    EXPECT_LT(speed(ego.live.body.velocity),
              speed(Vec3<ExactSpeed>{10000 * mm / s, 0 * mm / s, 0 * mm / s}) * 0.2);
    EXPECT_GT(speed(ego.live.body.velocity), 0.0);
    EXPECT_LT(speed(balls[0].live.velocity), 10000.0);  // ball slowed/reversed by the impact
    // Direct-hit damage applies on the bounce path too, not just despawn.
    EXPECT_LT(ego.live.vitals.shield, k_shield_max_hitpoints);
}

// A non-bouncing weapon hitting the ego despawns instead of bouncing; its push is the penetrating
// hit's projectileHitImpulse over the suit mass, not a bounce.
TEST(ResolveProjectileCollisionsTest, ChaingunRoundDespawnsOnEgoContactInsteadOfBouncing) {
    suit::SuitType const suit = suit::SuitType::k_light;
    ChaingunRound const round;
    std::vector<ProjectileState> rounds(1);
    rounds[0].spawn.weapon = referenceWeapon(weapon::ProjectileType::k_bullet_light);
    rounds[0].live.position = Vec3Point<ExactLength>{
        static_cast<Millimeters>(
            asMm(suit::describe(suit).radius + round.collisionVolume().radius_mm) - 10.0) *
            mm,
        0 * mm, static_cast<Millimeters>(asMm(suit::describe(suit).height) / 2.0) * mm};
    rounds[0].live.prev_position = rounds[0].live.position;
    rounds[0].live.velocity = Vec3<ExactSpeed>{-50000 * mm / s, 0 * mm / s, 0 * mm / s};

    PlayerState ego = freshAgent();
    ego.live.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    ego.live.body.velocity = Vec3<ExactSpeed>{0 * mm / s, 0 * mm / s, 0 * mm / s};

    // Past the owner self-collision grace (a round contacting the ego
    // within the first ~0.1s after firing is ignored -- see
    // k_owner_collision_grace); this test is about the despawn-on-contact
    // *mechanics*, so it runs well after that window (round spawned at t=0).
    TickPoint const now = tickFromNanos(200'000'000);  // 0.2s > owner grace
    Vec3<MomentumF64> const hit =
        projectileHitImpulse(rounds[0], Vec3<Speed>{rounds[0].live.velocity});
    Speed const expected_vx{hit.x / suit::describe(suit).mass};
    resolveEgoCollisions(ego, now, rounds);

    EXPECT_TRUE(rounds[0].live.should_despawn);
    EXPECT_QUANTITY_NEAR(expected_vx, Speed{ego.live.body.velocity.x}, 1.0 * mm / s);
    // Direct-hit damage applies to shield even though this kind never explodes.
    EXPECT_LT(ego.live.vitals.shield, k_shield_max_hitpoints);
    EXPECT_EQ(ego.live.vitals.last_damage, now);
}

// A direct hit reports a DamageEvent {projectile owner, agent id, hitpoints
// removed} into the optional out-vector -- the attribution the server turns
// into stats. Owner (7) differs from the target (2), so no owner grace applies.
TEST(ResolveProjectileCollisionsTest, DirectHitEmitsAttributedDamageEvent) {
    suit::SuitType const suit = suit::SuitType::k_light;
    ChaingunRound const round;
    std::vector<ProjectileState> rounds(1);
    rounds[0].spawn.weapon = referenceWeapon(weapon::ProjectileType::k_bullet_light);
    rounds[0].spawn.owner = 7;
    rounds[0].live.position = Vec3Point<ExactLength>{
        static_cast<Millimeters>(
            asMm(suit::describe(suit).radius + round.collisionVolume().radius_mm) - 10.0) *
            mm,
        0 * mm, static_cast<Millimeters>(asMm(suit::describe(suit).height) / 2.0) * mm};
    rounds[0].live.prev_position = rounds[0].live.position;
    rounds[0].live.velocity = Vec3<ExactSpeed>{-50000 * mm / s, 0 * mm / s, 0 * mm / s};

    std::vector<PlayerState> agents(1, freshAgent());
    agents[0].spawn.agent_id = 2;
    agents[0].live.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    agents[0].live.body.prev_position = agents[0].live.body.position;

    std::vector<DamageEvent> damage;
    resolveProjectileCollisions(&agents, tickFromNanos(200'000'000), &rounds, &damage);

    ASSERT_EQ(damage.size(), 1u);
    EXPECT_EQ(damage[0].source_owner, 7u);
    EXPECT_EQ(damage[0].target_agent, 2u);
    EXPECT_GT(damage[0].amount, 0);
    EXPECT_EQ(damage[0].amount,
              k_shield_max_hitpoints - agents[0].live.vitals.shield);  // matches health lost
}

// A direct hit records last_damage_yaw toward where the round flew in FROM (the
// opposite of its own flight direction), not toward the impact point on the capsule. Here the
// round flies from +x toward -x, so the recorded bearing is +x (yaw 0).
TEST(ResolveProjectileCollisionsTest, DirectHitRecordsLastDamageYawTowardWhereTheRoundFlewInFrom) {
    suit::SuitType const suit = suit::SuitType::k_light;
    ChaingunRound const round;
    std::vector<ProjectileState> rounds(1);
    rounds[0].spawn.weapon = referenceWeapon(weapon::ProjectileType::k_bullet_light);
    rounds[0].spawn.owner = 7;
    rounds[0].live.position = Vec3Point<ExactLength>{
        static_cast<Millimeters>(
            asMm(suit::describe(suit).radius + round.collisionVolume().radius_mm) - 10.0) *
            mm,
        0 * mm, static_cast<Millimeters>(asMm(suit::describe(suit).height) / 2.0) * mm};
    rounds[0].live.prev_position = rounds[0].live.position;
    rounds[0].live.velocity = Vec3<ExactSpeed>{-50000 * mm / s, 0 * mm / s, 0 * mm / s};

    std::vector<PlayerState> agents(1, freshAgent());
    agents[0].spawn.agent_id = 2;
    agents[0].live.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    agents[0].live.body.prev_position = agents[0].live.body.position;

    std::vector<DamageEvent> damage;
    resolveProjectileCollisions(&agents, tickFromNanos(200'000'000), &rounds, &damage);

    ASSERT_TRUE(agents[0].live.vitals.last_damage.has_value());
    ASSERT_EQ(damage.size(), 1u);
    ASSERT_TRUE(damage[0].source_yaw.has_value());
    int const diff = static_cast<int>(*damage[0].source_yaw) - static_cast<int>(yawToQuantum(0.0));
    EXPECT_LE(std::abs(diff), 1);
}

// events.hpp's DamageEvent::position/velocity: for a direct hit, position is the projectile's own
// impact point and velocity is the impacting projectile's own velocity at the moment of the hit.
TEST(ResolveProjectileCollisionsTest,
     DirectHitDamageEventCarriesTheProjectilesImpactPointAndVelocity) {
    suit::SuitType const suit = suit::SuitType::k_light;
    ChaingunRound const round;
    std::vector<ProjectileState> rounds(1);
    rounds[0].spawn.weapon = referenceWeapon(weapon::ProjectileType::k_bullet_light);
    rounds[0].spawn.owner = 7;
    rounds[0].live.position = Vec3Point<ExactLength>{
        static_cast<Millimeters>(
            asMm(suit::describe(suit).radius + round.collisionVolume().radius_mm) - 10.0) *
            mm,
        0 * mm, static_cast<Millimeters>(asMm(suit::describe(suit).height) / 2.0) * mm};
    rounds[0].live.prev_position = rounds[0].live.position;
    rounds[0].live.velocity = Vec3<ExactSpeed>{-50000 * mm / s, 0 * mm / s, 0 * mm / s};
    Vec3Point<ExactLength> const impact_point = rounds[0].live.position;
    Vec3<ExactSpeed> const impact_velocity = rounds[0].live.velocity;

    std::vector<PlayerState> agents(1, freshAgent());
    agents[0].spawn.agent_id = 2;
    agents[0].live.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    agents[0].live.body.prev_position = agents[0].live.body.position;

    std::vector<DamageEvent> damage;
    resolveProjectileCollisions(&agents, tickFromNanos(200'000'000), &rounds, &damage);

    ASSERT_EQ(damage.size(), 1u);
    EXPECT_QUANTITY_EQ(impact_point.x, damage[0].position.x);
    EXPECT_QUANTITY_EQ(impact_point.y, damage[0].position.y);
    EXPECT_QUANTITY_EQ(impact_point.z, damage[0].position.z);
    EXPECT_QUANTITY_EQ(impact_velocity.x, damage[0].velocity.x);
    EXPECT_QUANTITY_EQ(impact_velocity.y, damage[0].velocity.y);
    EXPECT_QUANTITY_EQ(impact_velocity.z, damage[0].velocity.z);
}

// --- Shock/kinetic payload direct hits + FlagDropKind ---

namespace {

// A k_grenade round (k_impact chassis, so no bounce-window/proximity gating can muddy the direct-
// hit sweep) overlapping the target's capsule surface, ready to resolve a direct hit -- mirrors the
// chaingun-round-overlapping-a-suit setup used throughout this file, just with a grenade instead.
// weapon is an arm throwable
// since every test using this fixture exercises the arm's own kinetic/shock throw, never a fired
// round.
ProjectileState grenadeOverlappingSuit(weapon::PayloadType payload, std::uint64_t owner) {
    suit::SuitType const suit = suit::SuitType::k_light;
    GrenadeProjectile const grenade;
    ProjectileState round;
    round.spawn.weapon = weapon::armThrowWeapon(weapon::ImpactBehavior::k_impact, payload);
    round.spawn.owner = owner;
    round.spawn.spawn_timestamp = tickFromNanos(0);
    round.live.position = Vec3Point<ExactLength>{
        static_cast<Millimeters>(
            asMm(suit::describe(suit).radius + grenade.collisionVolume().radius_mm) - 10.0) *
            mm,
        0 * mm, static_cast<Millimeters>(asMm(suit::describe(suit).height) / 2.0) * mm};
    round.live.prev_position = round.live.position;
    round.live.velocity = Vec3<ExactSpeed>{-20'000 * mm / s, 0 * mm / s, 0 * mm / s};
    return round;
}

}  // namespace

// A shock direct hit replaces the ordinary kinetic-energy damage with shockHitpoints(energy, 1.0)
// (a direct/centre hit) and raises overcharge_remaining_ns to the documented window.
TEST(ResolveProjectileCollisionsTest, ShockDirectHitDealsShockHitpointsAndOverchargesTheTarget) {
    std::vector<ProjectileState> rounds = {grenadeOverlappingSuit(weapon::PayloadType::k_shock, 7)};

    std::vector<PlayerState> agents(1, freshAgent());
    agents[0].spawn.agent_id = 2;
    agents[0].live.vitals.energy = 1000;
    agents[0].live.vitals.shield =
        0;  // drained, so the hit lands on armor where this test can see it
    agents[0].live.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    agents[0].live.body.prev_position = agents[0].live.body.position;

    std::vector<DamageEvent> damage;
    resolveProjectileCollisions(&agents, tickFromNanos(200'000'000), &rounds, &damage);

    ASSERT_EQ(damage.size(), 1u);
    suit::SuitDescription const& light = suit::describe(suit::SuitType::k_light);
    std::int32_t const removed = shockHitpoints(1000, 1.0) - light.armor_damage_reduction;
    EXPECT_EQ(damage[0].amount, removed);
    EXPECT_EQ(light.armor - agents[0].live.vitals.armor, removed);
    EXPECT_EQ(agents[0].live.vitals.overcharge_remaining_ns, k_overcharge_ns);
}

// Even a target with no energy at all -- 0 computed hitpoints -- still gets a DamageEvent: the
// rewritten contract emits whenever `removed > 0` OR `flag_drop != k_none`, and a landing shock
// direct hit's flag_drop (k_in_place) carries no energy floor, so the event (amount 0, flag_drop
// k_in_place) must still land for `applyForcedFlagDrops` to force the drop. The target is still
// overcharged too.
TEST(ResolveProjectileCollisionsTest,
     ShockDirectHitAtZeroEnergyDealsNoDamageButStillEmitsAnInPlaceFlagDropEvent) {
    std::vector<ProjectileState> rounds = {grenadeOverlappingSuit(weapon::PayloadType::k_shock, 7)};

    std::vector<PlayerState> agents(1, freshAgent());
    agents[0].spawn.agent_id = 2;
    agents[0].live.vitals.energy = 0;
    agents[0].live.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    agents[0].live.body.prev_position = agents[0].live.body.position;

    std::vector<DamageEvent> damage;
    resolveProjectileCollisions(&agents, tickFromNanos(200'000'000), &rounds, &damage);

    ASSERT_EQ(damage.size(), 1u)
        << "a landing shock hit's flag_drop must still emit an event, even at removed == 0";
    EXPECT_EQ(damage[0].amount, 0);
    EXPECT_EQ(damage[0].flag_drop, FlagDropKind::k_in_place);
    EXPECT_EQ(agents[0].live.vitals.armor, suit::describe(suit::SuitType::k_light).armor);
    EXPECT_EQ(agents[0].live.vitals.overcharge_remaining_ns, k_overcharge_ns);
}

// A kinetic or shock direct hit on a spawn-held carrier (materialising, invulnerable) emits
// nothing at all: applyDamage no-ops entirely while spawn_hold_remaining_ns > 0 (removed == 0),
// and the rewritten flag_drop rule explicitly excludes a spawn-held target (flag_drop == k_none)
// -- so neither emission condition holds.
TEST(ResolveProjectileCollisionsTest, KineticOrShockHitOnASpawnHeldTargetEmitsNothing) {
    for (weapon::PayloadType const payload :
         {weapon::PayloadType::k_impulse, weapon::PayloadType::k_shock}) {
        std::vector<ProjectileState> rounds = {grenadeOverlappingSuit(payload, 7)};

        std::vector<PlayerState> agents(1, freshAgent());
        agents[0].spawn.agent_id = 2;
        agents[0].live.vitals.spawn_hold_remaining_ns = 1'000'000'000 * ns;  // still materialising
        agents[0].live.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
        agents[0].live.body.prev_position = agents[0].live.body.position;

        std::vector<DamageEvent> damage;
        resolveProjectileCollisions(&agents, tickFromNanos(200'000'000), &rounds, &damage);

        EXPECT_TRUE(damage.empty()) << "payload " << static_cast<int>(payload);
        EXPECT_EQ(agents[0].live.vitals.armor, suit::describe(suit::SuitType::k_light).armor)
            << "payload " << static_cast<int>(payload);
    }
}

TEST(ResolveProjectileCollisionsTest, KineticDirectHitSetsFlagDropConc) {
    std::vector<ProjectileState> rounds = {
        grenadeOverlappingSuit(weapon::PayloadType::k_impulse, 7)};

    std::vector<PlayerState> agents(1, freshAgent());
    agents[0].spawn.agent_id = 2;
    agents[0].live.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    agents[0].live.body.prev_position = agents[0].live.body.position;

    std::vector<DamageEvent> damage;
    resolveProjectileCollisions(&agents, tickFromNanos(200'000'000), &rounds, &damage);

    ASSERT_EQ(damage.size(), 1u);
    EXPECT_EQ(damage[0].flag_drop, FlagDropKind::k_conc);
}

TEST(ResolveProjectileCollisionsTest, ShockDirectHitSetsFlagDropInPlace) {
    std::vector<ProjectileState> rounds = {grenadeOverlappingSuit(weapon::PayloadType::k_shock, 7)};

    std::vector<PlayerState> agents(1, freshAgent());
    agents[0].spawn.agent_id = 2;
    agents[0].live.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    agents[0].live.body.prev_position = agents[0].live.body.position;

    std::vector<DamageEvent> damage;
    resolveProjectileCollisions(&agents, tickFromNanos(200'000'000), &rounds, &damage);

    ASSERT_EQ(damage.size(), 1u);
    EXPECT_EQ(damage[0].flag_drop, FlagDropKind::k_in_place);
}

TEST(ResolveProjectileCollisionsTest, ExplosivePayloadDirectHitNeverSetsFlagDrop) {
    std::vector<ProjectileState> rounds = {
        grenadeOverlappingSuit(weapon::PayloadType::k_explosive, 7)};

    std::vector<PlayerState> agents(1, freshAgent());
    agents[0].spawn.agent_id = 2;
    agents[0].live.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    agents[0].live.body.prev_position = agents[0].live.body.position;

    std::vector<DamageEvent> damage;
    resolveProjectileCollisions(&agents, tickFromNanos(200'000'000), &rounds, &damage);

    ASSERT_EQ(damage.size(), 1u);
    EXPECT_EQ(damage[0].flag_drop, FlagDropKind::k_none);
}

// A non-grenade direct hit (a chaingun round) never sets flag_drop, even though the hit lands
// normally.
TEST(ResolveProjectileCollisionsTest, NonGrenadeDirectHitNeverSetsFlagDrop) {
    suit::SuitType const suit = suit::SuitType::k_light;
    ChaingunRound const round;
    std::vector<ProjectileState> rounds(1);
    rounds[0].spawn.weapon = referenceWeapon(weapon::ProjectileType::k_bullet_light);
    rounds[0].spawn.owner = 7;
    rounds[0].live.position = Vec3Point<ExactLength>{
        static_cast<Millimeters>(
            asMm(suit::describe(suit).radius + round.collisionVolume().radius_mm) - 10.0) *
            mm,
        0 * mm, static_cast<Millimeters>(asMm(suit::describe(suit).height) / 2.0) * mm};
    rounds[0].live.prev_position = rounds[0].live.position;
    rounds[0].live.velocity = Vec3<ExactSpeed>{-50000 * mm / s, 0 * mm / s, 0 * mm / s};

    std::vector<PlayerState> agents(1, freshAgent());
    agents[0].spawn.agent_id = 2;
    agents[0].live.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    agents[0].live.body.prev_position = agents[0].live.body.position;

    std::vector<DamageEvent> damage;
    resolveProjectileCollisions(&agents, tickFromNanos(200'000'000), &rounds, &damage);

    ASSERT_EQ(damage.size(), 1u);
    EXPECT_EQ(damage[0].flag_drop, FlagDropKind::k_none);
}

// A self-hit (source_owner == target_agent) never sets flag_drop, even for a kinetic/shock payload
// that would otherwise conc/drop a flag.
TEST(ResolveProjectileCollisionsTest, SelfHitNeverSetsFlagDropEvenForKineticOrShockPayload) {
    for (weapon::PayloadType const payload :
         {weapon::PayloadType::k_impulse, weapon::PayloadType::k_shock}) {
        std::vector<ProjectileState> rounds = {grenadeOverlappingSuit(payload, /*owner=*/2)};

        std::vector<PlayerState> agents(1, freshAgent());
        agents[0].spawn.agent_id = 2;  // same id as the round's own owner -- a self-hit
        agents[0].live.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
        agents[0].live.body.prev_position = agents[0].live.body.position;

        std::vector<DamageEvent> damage;
        resolveProjectileCollisions(&agents, tickFromNanos(200'000'000), &rounds, &damage);

        ASSERT_EQ(damage.size(), 1u) << "payload " << static_cast<int>(payload);
        EXPECT_EQ(damage[0].flag_drop, FlagDropKind::k_none)
            << "payload " << static_cast<int>(payload);
    }
}

// A friendly hit with friendly fire off deals no damage (damageLands is false) -- and, exactly
// like the zero-energy shock case above, a hit that removes nothing gets no attribution DamageEvent
// at all, so no flag_drop is ever surfaced for applyForcedFlagDrops to act on: a friendly hit
// forces nothing.
TEST(ResolveProjectileCollisionsTest, FriendlyHitWithFriendlyFireOffNeverSetsFlagDrop) {
    std::vector<ProjectileState> rounds = {
        grenadeOverlappingSuit(weapon::PayloadType::k_impulse, 7)};
    rounds[0].spawn.owner_team = 3;  // fired by team 3

    std::vector<PlayerState> agents(2, freshAgent());
    agents[0].spawn.agent_id = 2;
    agents[0].spawn.team_id = 3;
    agents[0].live.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    agents[0].live.body.prev_position = agents[0].live.body.position;
    agents[1].spawn.agent_id = 7;  // the round's own firer, far away, on the same team
    agents[1].spawn.team_id = 3;
    agents[1].live.body.position = Vec3Point<ExactLength>{1'000'000 * mm, 0 * mm, 0 * mm};
    agents[1].live.body.prev_position = agents[1].live.body.position;

    std::vector<DamageEvent> damage;
    resolveProjectileCollisions(&agents, tickFromNanos(200'000'000), &rounds, &damage,
                                /*friendly_fire=*/false);

    EXPECT_TRUE(damage.empty()) << "0 hitpoints removed -- no attribution event, so no flag_drop";
    EXPECT_EQ(agents[0].live.vitals.shield, k_shield_max_hitpoints)
        << "the hit truly dealt no damage";
}

// A friendly-fire-suppressed hit never calls applyDamage at all (the
// whole block, per resolveProjectileCollisions' own \detail, sits inside the damageLands gate) --
// so it reports no shield block (no event at all) exactly like it leaves shield untouched above.
TEST(ResolveProjectileCollisionsTest, FriendlyHitWithFriendlyFireOffReportsNoShieldBlock) {
    std::vector<ProjectileState> rounds = {
        grenadeOverlappingSuit(weapon::PayloadType::k_impulse, 7)};
    rounds[0].spawn.owner_team = 3;  // fired by team 3

    std::vector<PlayerState> agents(2, freshAgent());
    agents[0].spawn.agent_id = 2;
    agents[0].spawn.team_id = 3;
    agents[0].live.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    agents[0].live.body.prev_position = agents[0].live.body.position;
    agents[1].spawn.agent_id = 7;  // the round's own firer, far away, on the same team
    agents[1].spawn.team_id = 3;
    agents[1].live.body.position = Vec3Point<ExactLength>{1'000'000 * mm, 0 * mm, 0 * mm};
    agents[1].live.body.prev_position = agents[1].live.body.position;

    std::vector<DamageEvent> damage;
    resolveProjectileCollisions(&agents, tickFromNanos(200'000'000), &rounds, &damage,
                                /*friendly_fire=*/false);

    for (DamageEvent const& d : damage) EXPECT_FALSE(d.shield_blocked);
}

// The direct-hit path consults the same friendly-fire rule the splash does:
// with friendly fire off a teammate's round still lands (it despawns on
// contact) but deals no damage at all.
TEST(ResolveProjectileCollisionsTest, DirectHitOnATeammateIsSuppressedByFriendlyFire) {
    suit::SuitType const suit = suit::SuitType::k_light;
    ChaingunRound const round;
    auto const shoot = [&](std::uint8_t shooter_team, std::uint8_t target_team,
                           bool friendly_fire) {
        std::vector<ProjectileState> rounds(1);
        rounds[0].spawn.weapon = referenceWeapon(weapon::ProjectileType::k_bullet_light);
        rounds[0].spawn.owner = 7;
        rounds[0].spawn.owner_team = shooter_team;
        rounds[0].live.position = Vec3Point<ExactLength>{
            static_cast<Millimeters>(
                asMm(suit::describe(suit).radius + round.collisionVolume().radius_mm) - 10.0) *
                mm,
            0 * mm, static_cast<Millimeters>(asMm(suit::describe(suit).height) / 2.0) * mm};
        rounds[0].live.prev_position = rounds[0].live.position;
        rounds[0].live.velocity = Vec3<ExactSpeed>{-50000 * mm / s, 0 * mm / s, 0 * mm / s};

        std::vector<PlayerState> agents(2, freshAgent());
        agents[0].spawn.agent_id = 2;
        agents[0].spawn.team_id = target_team;
        agents[0].live.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
        agents[0].live.body.prev_position = agents[0].live.body.position;
        // The shooter itself, far away.
        agents[1].spawn.agent_id = 7;
        agents[1].spawn.team_id = shooter_team;
        agents[1].live.body.position = Vec3Point<ExactLength>{1'000'000 * mm, 0 * mm, 0 * mm};
        agents[1].live.body.prev_position = agents[1].live.body.position;

        std::vector<DamageEvent> damage;
        resolveProjectileCollisions(&agents, tickFromNanos(200'000'000), &rounds, &damage,
                                    friendly_fire);
        EXPECT_TRUE(rounds[0].live.should_despawn);  // the round always connects
        return k_shield_max_hitpoints - agents[0].live.vitals.shield;
    };

    EXPECT_EQ(shoot(3, 3, /*friendly_fire=*/false), 0);
    EXPECT_GT(shoot(3, 3, /*friendly_fire=*/true), 0);
    EXPECT_GT(shoot(3, 1, /*friendly_fire=*/false), 0);
    EXPECT_GT(shoot(0, 0, /*friendly_fire=*/false), 0);  // FFA: never suppressed
}

// Round allegiance: a round's direct-hit gate uses its stored owner_team, so the firer switching
// team or leaving the field after firing changes nothing (the midair mark: midair_test.cc).
namespace {

enum class FirerAfterFiring { k_stays, k_switched_team, k_left_field };

struct AllegianceHit {
    std::int32_t damage = 0;  // shield taken off the target
};

// One team-1 round, friendly fire off, on a target of `target_team` (agent id 2); the
// firer (id 7) is on team 1, on team 2, or absent per `firer`. `self_hit` makes the target the
// round's own owner.
AllegianceHit hitAfterFiring(std::uint8_t target_team, FirerAfterFiring firer,
                             bool self_hit = false) {
    suit::SuitType const suit = suit::SuitType::k_light;
    ChaingunRound const round;
    std::vector<ProjectileState> rounds(1);
    rounds[0].spawn.weapon = referenceWeapon(weapon::ProjectileType::k_bullet_light);
    rounds[0].spawn.owner = self_hit ? 2 : 7;
    rounds[0].spawn.owner_team = 1;
    rounds[0].live.position = Vec3Point<ExactLength>{
        static_cast<Millimeters>(
            asMm(suit::describe(suit).radius + round.collisionVolume().radius_mm) - 10.0) *
            mm,
        0 * mm, static_cast<Millimeters>(asMm(suit::describe(suit).height) / 2.0) * mm};
    rounds[0].live.prev_position = rounds[0].live.position;
    rounds[0].live.velocity = Vec3<ExactSpeed>{-50000 * mm / s, 0 * mm / s, 0 * mm / s};

    std::vector<PlayerState> agents(1, freshAgent());
    agents[0].spawn.agent_id = 2;
    agents[0].spawn.team_id = target_team;
    agents[0].live.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    agents[0].live.body.prev_position = agents[0].live.body.position;
    if (firer != FirerAfterFiring::k_left_field && !self_hit) {
        PlayerState shooter = freshAgent();
        shooter.spawn.agent_id = 7;
        shooter.spawn.team_id = firer == FirerAfterFiring::k_stays ? 1 : 2;
        shooter.live.body.position = Vec3Point<ExactLength>{1'000'000 * mm, 0 * mm, 0 * mm};
        shooter.live.body.prev_position = shooter.live.body.position;
        agents.push_back(shooter);
    }

    std::vector<DamageEvent> damage;
    resolveProjectileCollisions(&agents, tickFromNanos(200'000'000), &rounds, &damage,
                                /*friendly_fire=*/false);
    EXPECT_TRUE(rounds[0].live.should_despawn);  // the round always connects
    AllegianceHit hit;
    hit.damage = k_shield_max_hitpoints - agents[0].live.vitals.shield;
    return hit;
}

}  // namespace

TEST(ResolveProjectileCollisionsTest, ARoundOnTheFirersOldTeamStaysHarmlessAfterTheFirerSwitches) {
    EXPECT_EQ(hitAfterFiring(1, FirerAfterFiring::k_stays).damage, 0) << "baseline";
    EXPECT_EQ(hitAfterFiring(1, FirerAfterFiring::k_switched_team).damage, 0);
    EXPECT_EQ(hitAfterFiring(1, FirerAfterFiring::k_left_field).damage, 0);
}

TEST(ResolveProjectileCollisionsTest, ARoundOnTheFirersNewTeamStillDamagesAfterTheFirerSwitches) {
    std::int32_t const baseline = hitAfterFiring(2, FirerAfterFiring::k_stays).damage;
    ASSERT_GT(baseline, 0) << "test setup: an enemy hit must land";
    EXPECT_EQ(hitAfterFiring(2, FirerAfterFiring::k_switched_team).damage, baseline);
    EXPECT_EQ(hitAfterFiring(2, FirerAfterFiring::k_left_field).damage, baseline);
}

TEST(ResolveProjectileCollisionsTest, ASelfHitStillLandsWithFriendlyFireOff) {
    EXPECT_GT(hitAfterFiring(1, FirerAfterFiring::k_stays, /*self_hit=*/true).damage, 0);
}

// With friendly fire off a penetrating hit on a teammate still pushes it by
// projectileHitImpulse / mass, while its armor and shield stay unchanged.
TEST(ResolveProjectileCollisionsTest, TeammateHitWithFriendlyFireOffIsPushedButUnhurt) {
    suit::SuitType const suit = suit::SuitType::k_light;
    ChaingunRound const round;
    std::vector<ProjectileState> rounds(1);
    rounds[0].spawn.weapon = weapon::WeaponType::k_chaingun_s;
    rounds[0].spawn.owner = 7;
    rounds[0].spawn.owner_team = 3;
    rounds[0].live.position = Vec3Point<ExactLength>{
        static_cast<Millimeters>(
            asMm(suit::describe(suit).radius + round.collisionVolume().radius_mm) - 10.0) *
            mm,
        0 * mm, static_cast<Millimeters>(asMm(suit::describe(suit).height) / 2.0) * mm};
    rounds[0].live.prev_position = rounds[0].live.position;
    rounds[0].live.velocity = Vec3<ExactSpeed>{-50000 * mm / s, 0 * mm / s, 0 * mm / s};
    ProjectileState const shot = rounds[0];

    std::vector<PlayerState> agents(2, freshAgent());
    agents[0].spawn.agent_id = 2;
    agents[0].spawn.team_id = 3;
    agents[0].live.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    agents[0].live.body.prev_position = agents[0].live.body.position;
    agents[1].spawn.agent_id = 7;
    agents[1].spawn.team_id = 3;
    agents[1].live.body.position = Vec3Point<ExactLength>{1'000'000 * mm, 0 * mm, 0 * mm};
    agents[1].live.body.prev_position = agents[1].live.body.position;
    PlayerState const before = agents[0];

    resolveProjectileCollisions(&agents, tickFromNanos(200'000'000), &rounds, nullptr,
                                /*friendly_fire=*/false);

    ASSERT_TRUE(rounds[0].live.should_despawn) << "setup: the round must connect";
    Vec3<MomentumF64> const j = projectileHitImpulse(shot, Vec3<Speed>{shot.live.velocity});
    ASSERT_GT(magnitude(j), MomentumF64{});
    Speed const expected_vx = Speed{j.x / suit::describe(suit).mass};
    EXPECT_QUANTITY_NEAR(expected_vx, Speed{agents[0].live.body.velocity.x}, 1.0 * mm / s);
    EXPECT_EQ(agents[0].live.vitals.armor, before.live.vitals.armor);
    EXPECT_EQ(agents[0].live.vitals.shield, before.live.vitals.shield);
}

// Regression: a projectile fired from the ego and overlapping the ego's
// own capsule must NOT detonate/despawn on the owner within the first few
// ticks (k_owner_collision_grace) -- the "disc fired downward while jetting
// up instantly explodes on yourself" bug -- but must once past that window.
// (Terrain and other bodies still detonate immediately; those are handled
// elsewhere and aren't graced.)
TEST(ResolveProjectileCollisionsTest, FreshlyFiredProjectileDoesNotDetonateOnItsOwnerWithinGrace) {
    suit::SuitType const suit = suit::SuitType::k_light;
    DiscProjectile const disc;
    ProjectileState disc_state;
    disc_state.spawn.weapon = referenceWeapon(weapon::ProjectileType::k_disc);
    disc_state.spawn.spawn_timestamp = tickFromNanos(0);
    // Overlapping the ego's own capsule, as a shot fired back through
    // yourself would be on its first tick.
    disc_state.live.position = Vec3Point<ExactLength>{
        static_cast<Millimeters>(
            asMm(suit::describe(suit).radius + disc.collisionVolume().radius_mm) - 10.0) *
            mm,
        0 * mm, static_cast<Millimeters>(asMm(suit::describe(suit).height) / 2.0) * mm};
    disc_state.live.prev_position = disc_state.live.position;
    disc_state.live.velocity = Vec3<ExactSpeed>{0 * mm / s, 0 * mm / s, -50000 * mm / s};

    PlayerState ego = freshAgent();
    ego.live.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};

    // Within the grace window (one tick after firing): no self-detonation,
    // no self-damage -- the disc passes through its owner.
    std::vector<ProjectileState> within = {disc_state};
    resolveEgoCollisions(ego, tickFromNanos(10'000'000), within);
    EXPECT_FALSE(within[0].live.should_despawn);
    EXPECT_EQ(ego.live.vitals.shield, k_shield_max_hitpoints);

    // Past the grace window: the very same overlap does detonate/despawn.
    std::vector<ProjectileState> past = {disc_state};
    resolveEgoCollisions(ego, tickFromNanos(200'000'000), past);
    EXPECT_TRUE(past[0].live.should_despawn);
}

// Multi-agent: the owner grace is scoped to the *firer* only. A fresh shot
// (owner = agent id 0) passes through agent 0's own capsule within the grace
// window, but hits any OTHER agent (a bot with agent id 1) immediately.
TEST(ResolveProjectileCollisionsTest, OwnerGraceAppliesToTheFirerNotOtherAgents) {
    suit::SuitType const suit = suit::SuitType::k_light;
    DiscProjectile const disc;
    Millimeters const surface_offset = static_cast<Millimeters>(
        asMm(suit::describe(suit).radius + disc.collisionVolume().radius_mm) - 10.0);
    Millimeters const mid_height =
        static_cast<Millimeters>(asMm(suit::describe(suit).height) / 2.0);

    // A fresh disc fired by agent 0, sitting overlapping the capsule centered
    // at `center` (owner supplied so we can point it at either agent).
    auto disc_overlapping = [&](Vec3Point<ExactLength> const& center) {
        ProjectileState d;
        d.spawn.weapon = referenceWeapon(weapon::ProjectileType::k_disc);
        d.spawn.owner = 0;  // fired by the ego (agent 0)
        d.spawn.spawn_timestamp = tickFromNanos(0);
        d.live.position = Vec3Point<ExactLength>{center.x + surface_offset * mm, center.y,
                                                 center.z + mid_height * mm};
        d.live.prev_position = d.live.position;
        d.live.velocity = Vec3<ExactSpeed>{0 * mm / s, 0 * mm / s, -50000 * mm / s};
        return d;
    };

    Vec3Point<ExactLength> const ego_pos{0 * mm, 0 * mm, 0 * mm};
    Vec3Point<ExactLength> const bot_pos{5000 * mm, 0 * mm, 0 * mm};  // 5m along the slice
    auto make_agents = [&] {
        std::vector<PlayerState> agents(2,
                                        freshAgent());  // [0] = ego (owner, id 0), [1] = bot (id 1)
        agents[0].spawn.agent_id = 0;
        agents[0].live.body.position = ego_pos;
        agents[0].live.body.prev_position = ego_pos;
        agents[1].spawn.agent_id = 1;
        agents[1].live.body.position = bot_pos;
        agents[1].live.body.prev_position = bot_pos;
        return agents;
    };

    // Overlapping the NON-owner bot, fresh -> detonates immediately (no grace).
    {
        std::vector<PlayerState> agents = make_agents();
        std::vector<ProjectileState> projectiles = {disc_overlapping(bot_pos)};
        resolveProjectileCollisions(&agents, tickFromNanos(10'000'000), &projectiles);
        EXPECT_TRUE(projectiles[0].live.should_despawn);
    }
    // Overlapping its OWN owner (agent 0), same fresh age -> passes through.
    {
        std::vector<PlayerState> agents = make_agents();
        std::vector<ProjectileState> projectiles = {disc_overlapping(ego_pos)};
        resolveProjectileCollisions(&agents, tickFromNanos(10'000'000), &projectiles);
        EXPECT_FALSE(projectiles[0].live.should_despawn);
    }
}

// A fast non-bouncing round that sweeps through a NEAR capsule and a FARTHER
// one in the same tick must resolve against the near one -- even when the far
// agent sits earlier in the (arbitrarily ordered) agents vector. Regression:
// resolving against the first overlapping agent by vector index lets a fast
// round "hit the capsule behind" a nearer one.
TEST(ResolveProjectileCollisionsTest, ResolvesAgainstTheNearestAgentNotTheFirstInVector) {
    suit::SuitType const suit = suit::SuitType::k_light;
    Millimeters const mid_height =
        static_cast<Millimeters>(asMm(suit::describe(suit).height) / 2.0);

    // Two agents on the x axis; the FAR one is deliberately placed at index 0
    // and the NEAR one at index 1, so a vector-index-first resolver would pick
    // the wrong (far) agent. Neither is the owner (ids 1 and 2 vs owner 0), so
    // no grace is involved.
    std::vector<PlayerState> agents(2, freshAgent());
    agents[0].spawn.agent_id = 1;  // far
    agents[0].live.body.position = Vec3Point<ExactLength>{3000 * mm, 0 * mm, 0 * mm};
    agents[0].live.body.prev_position = agents[0].live.body.position;
    agents[1].spawn.agent_id = 2;  // near
    agents[1].live.body.position = Vec3Point<ExactLength>{1000 * mm, 0 * mm, 0 * mm};
    agents[1].live.body.prev_position = agents[1].live.body.position;

    // A chaingun round swept from x=0 to x=4000 in one tick, at capsule-center
    // height -- it passes through the near agent (x=1000) before the far one
    // (x=3000).
    ProjectileState round;
    round.spawn.weapon = referenceWeapon(weapon::ProjectileType::k_bullet_light);
    round.spawn.owner = 0;
    round.spawn.spawn_timestamp = tickFromNanos(0);
    round.live.prev_position = Vec3Point<ExactLength>{0 * mm, 0 * mm, mid_height * mm};
    round.live.position = Vec3Point<ExactLength>{4000 * mm, 0 * mm, mid_height * mm};
    round.live.velocity = Vec3<ExactSpeed>{800000 * mm / s, 0 * mm / s, 0 * mm / s};
    std::vector<ProjectileState> projectiles = {round};

    resolveProjectileCollisions(&agents, tickFromNanos(10'000'000), &projectiles);

    EXPECT_TRUE(projectiles[0].live.should_despawn);
    EXPECT_LT(agents[1].live.vitals.shield, k_shield_max_hitpoints);  // near agent took the hit
    EXPECT_EQ(agents[0].live.vitals.shield, k_shield_max_hitpoints);  // far agent untouched
}

// A grenade detonates via proximity to the ego even with zero actual
// geometric (contact) overlap -- the soft proximity radius (500mm) and
// the hard contact radius (combined ~370mm for a Light suit) are
// independently exercised, not accidentally the same check. Past the
// bounce window, per the proximity check's gating -- see the next test
// for why it must be gated at all.
TEST(ResolveProjectileCollisionsTest, GrenadeDetonatesViaProximityWithoutActualContact) {
    suit::SuitType const suit = suit::SuitType::k_light;
    GrenadeProjectile const grenade;
    double const contact_distance =
        asMm(suit::describe(suit).radius + grenade.collisionVolume().radius_mm);
    double const proximity_distance =
        asMm(suit::describe(suit).radius +
             extension<weapon::Fuse>(referenceWeapon(weapon::ProjectileType::k_grenade))
                 ->proximity_radius);
    ASSERT_LT(contact_distance, proximity_distance);  // sanity-check the two radii really differ

    std::vector<ProjectileState> projectiles(1);
    projectiles[0].spawn.weapon = referenceWeapon(weapon::ProjectileType::k_grenade);
    projectiles[0].spawn.spawn_timestamp = tickFromNanos(0);
    // Between the two radii: outside actual contact range, but inside
    // the softer proximity range.
    double const placement_distance = (contact_distance + proximity_distance) / 2.0;
    projectiles[0].live.position = Vec3Point<ExactLength>{
        static_cast<Millimeters>(placement_distance) * mm, 0 * mm,
        static_cast<Millimeters>(asMm(suit::describe(suit).height) / 2.0) * mm};
    projectiles[0].live.prev_position =
        projectiles[0].live.position;  // stationary -- not flying into
                                       // contact, just sitting nearby
    projectiles[0].live.velocity = Vec3<ExactSpeed>{0 * mm / s, 0 * mm / s, 0 * mm / s};

    PlayerState ego = freshAgent();
    ego.live.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    ego.live.body.velocity = Vec3<ExactSpeed>{0 * mm / s, 0 * mm / s, 0 * mm / s};

    // Confirm there's genuinely no contact-level overlap at this distance.
    Vec3<Length> const ego_capsule_bottom{0 * mm, 0 * mm, suit::describe(suit).radius};
    Vec3<Length> const ego_capsule_top{0 * mm, 0 * mm,
                                       suit::describe(suit).height - suit::describe(suit).radius};
    Vec3<double> normal{};
    Length penetration{};
    ASSERT_FALSE(sphereCapsuleOverlap(
        Vec3<Length>{placement_distance * mm, 0 * mm, suit::describe(suit).height / 2.0},
        grenade.collisionVolume().radius_mm, ego_capsule_bottom, ego_capsule_top,
        suit::describe(suit).radius, &normal, &penetration));

    TickPoint const now = tickFromNanos(2'000'000'000);  // well past the 1s bounce window
    resolveEgoCollisions(ego, now, projectiles);

    EXPECT_TRUE(projectiles[0].live.should_despawn);
    // Proximity detonation is "got close", not an actual hit -- no
    // direct-hit (mass-based) damage from this path. (The explosion
    // itself, applied separately via applyExplosionForce once main.cpp
    // sees should_despawn, is what deals damage here.)
    EXPECT_EQ(ego.live.vitals.shield, k_shield_max_hitpoints);
}

// Regression test for the "grenade instantly explodes" bug: a grenade
// necessarily spawns close to whoever just fired it (within the
// spawn-clearance margin, a few hundred mm), which is itself well
// inside the proximity radius below (combined ~800mm for a Light suit)
// -- so on its very first tick, with no bounce-window gate, the
// proximity check would immediately detonate every grenade before it
// ever left the firer's vicinity. Confirms a freshly-spawned grenade
// sitting right next to the ego does *not* despawn.
TEST(ResolveProjectileCollisionsTest, FreshlySpawnedGrenadeNextToEgoDoesNotInstantlyDetonate) {
    suit::SuitType const suit = suit::SuitType::k_light;
    GrenadeProjectile const grenade;
    // The actual spawn-time distance from the ego's capsule surface
    // used by main.cpp's fire handler: just outside the ego's own
    // radius by roughly the grenade's radius plus a small clearance
    // margin -- comfortably inside the ~800mm proximity radius.
    double const spawn_distance_from_ego_surface = asMm(grenade.collisionVolume().radius_mm) + 20.0;

    std::vector<ProjectileState> projectiles(1);
    projectiles[0].spawn.weapon = referenceWeapon(weapon::ProjectileType::k_grenade);
    projectiles[0].spawn.spawn_timestamp = tickFromNanos(0);
    projectiles[0].live.position = Vec3Point<ExactLength>{
        static_cast<Millimeters>(asMm(suit::describe(suit).radius) +
                                 spawn_distance_from_ego_surface) *
            mm,
        0 * mm, static_cast<Millimeters>(asMm(suit::describe(suit).height) / 2.0) * mm};
    projectiles[0].live.prev_position =
        projectiles[0].live.position;  // just spawned, hasn't moved yet
    projectiles[0].live.velocity =
        Vec3<ExactSpeed>{1000 * mm / s, 0 * mm / s, 0 * mm / s};  // moving away from the ego

    PlayerState ego = freshAgent();
    ego.live.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    ego.live.body.velocity = Vec3<ExactSpeed>{0 * mm / s, 0 * mm / s, 0 * mm / s};

    TickPoint const spawn_tick_now_ns = tickFromNanos(10'000'000);  // one tick (10ms) after spawn
    resolveEgoCollisions(ego, spawn_tick_now_ns, projectiles);

    EXPECT_FALSE(projectiles[0].live.should_despawn);
}

TEST(ResolveProjectileCollisionsTest, NoOverlapLeavesEverythingUnchanged) {
    std::vector<ProjectileState> balls(1);
    balls[0].live.position = Vec3Point<ExactLength>{50'000 * mm, 0 * mm, 1000 * mm};
    balls[0].live.prev_position = balls[0].live.position;
    balls[0].live.velocity = Vec3<ExactSpeed>{1000 * mm / s, 0 * mm / s, 0 * mm / s};
    ProjectileState const ball_before = balls[0];

    PlayerState ego = freshAgent();
    ego.live.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    ego.live.body.velocity = Vec3<ExactSpeed>{500 * mm / s, 0 * mm / s, 0 * mm / s};
    Vec3<ExactSpeed> const ego_velocity_before = ego.live.body.velocity;

    resolveEgoCollisions(ego, tickFromNanos(0), balls);

    EXPECT_EQ(balls[0].live.position.x, ball_before.live.position.x);
    EXPECT_EQ(balls[0].live.velocity.x, ball_before.live.velocity.x);
    EXPECT_EQ(ego.live.body.velocity.x, ego_velocity_before.x);
}

// The tunneling regression: a ball moving at a realistic launch speed
// (~130 m/s, i.e. ~1300mm per 10ms tick) can cross from clearly in front
// of the ego to clearly behind it without the two ever overlapping at
// either the start-of-tick or end-of-tick position alone -- exactly the
// bug this is guarding against. Without resolveProjectileCollisions
// sweeping the path between prev and current, the ball would pass
// straight through untouched.
TEST(ResolveProjectileCollisionsTest, FastBallDoesNotTunnelThroughEgo) {
    suit::SuitType const suit = suit::SuitType::k_light;
    TestBall const ball;
    PlayerState ego = freshAgent();
    ego.live.body.position = Vec3Point<ExactLength>{
        0 * mm, 0 * mm, 0 * mm};  // capsule spans z=[0, suit::describe(suit).height]
    ego.live.body.velocity = Vec3<ExactSpeed>{0 * mm / s, 0 * mm / s, 0 * mm / s};

    std::vector<ProjectileState> balls(1);
    Millimeters const ego_mid_height =
        static_cast<Millimeters>(asMm(suit::describe(suit).height) / 2.0);
    balls[0].live.prev_position =
        Vec3Point<ExactLength>{-700 * mm, 0 * mm, ego_mid_height * mm};  // started clear on -x
    balls[0].live.position = Vec3Point<ExactLength>{
        700 * mm, 0 * mm, ego_mid_height * mm};  // already past the ego on +x
    balls[0].live.velocity =
        Vec3<ExactSpeed>{140'000 * mm / s, 0 * mm / s, 0 * mm / s};  // ~140 m/s

    // Sanity check: confirms the bug would otherwise occur -- a discrete
    // check at either the start or end position alone sees no overlap
    // (700mm > the combined radius), even though the path between them
    // passes directly through the capsule's axis.
    Vec3<Length> const ego_capsule_bottom{0 * mm, 0 * mm, suit::describe(suit).radius};
    Vec3<Length> const ego_capsule_top{0 * mm, 0 * mm,
                                       suit::describe(suit).height - suit::describe(suit).radius};
    double const ball_radius_mm = asMm(ball.collisionVolume().radius_mm);
    Vec3<double> normal{};
    Length penetration{};
    ASSERT_FALSE(sphereCapsuleOverlap(
        Vec3<Length>{-700 * mm, 0 * mm, static_cast<double>(ego_mid_height) * mm},
        ball_radius_mm * mm, ego_capsule_bottom, ego_capsule_top, suit::describe(suit).radius,
        &normal, &penetration));
    ASSERT_FALSE(sphereCapsuleOverlap(
        Vec3<Length>{700 * mm, 0 * mm, static_cast<double>(ego_mid_height) * mm},
        ball_radius_mm * mm, ego_capsule_bottom, ego_capsule_top, suit::describe(suit).radius,
        &normal, &penetration));

    resolveEgoCollisions(ego, tickFromNanos(0), balls);

    // Caught: the ball bounced (velocity changed sign/magnitude
    // substantially) instead of sailing through at ~140 m/s, and it
    // ends this tick on the near (-x) side of the ego, not clipped
    // through to where its original, untouched end position was (+x).
    EXPECT_LT(balls[0].live.velocity.x, 0 * mm / s);
    EXPECT_LT(balls[0].live.position.x, 0 * mm);
}

namespace {

// --- ProjectileEntityType: every concrete projectile must satisfy the
// CRTP+concept contract. ---

static_assert(ProjectileEntityType<TestBall>);
static_assert(ProjectileEntityType<ChaingunRound>);
static_assert(ProjectileEntityType<DiscProjectile>);
static_assert(ProjectileEntityType<GrenadeProjectile>);
static_assert(ProjectileEntityType<MortarShell>);

// --- Every projectile is a real Sphere. ---

static_assert(std::is_same_v<decltype(TestBall::collisionVolume()), Sphere>);
static_assert(std::is_same_v<decltype(ChaingunRound::collisionVolume()), Sphere>);
static_assert(std::is_same_v<decltype(DiscProjectile::collisionVolume()), Sphere>);
static_assert(std::is_same_v<decltype(GrenadeProjectile::collisionVolume()), Sphere>);
static_assert(std::is_same_v<decltype(MortarShell::collisionVolume()), Sphere>);

// --- CRTP class accessors -- pin the chosen (invented, clearly-flagged
// assumption) numbers, same regression-pin spirit as suit_test.cc. Each
// weapon's own cooldown/launch-speed numbers are pinned in weapon_test.cc
// instead, against the weapon::WeaponType that fires this projectile. ---

TEST(TestBallTest, MatchesChosenConstants) {
    EXPECT_EQ(TestBall::projectileKind(), weapon::ProjectileType::k_ball);
    EXPECT_EQ(TestBall::mass(), 5.0 * kg);
    EXPECT_EQ(TestBall::collisionVolume().radius_mm, 150.0 * mm);
    EXPECT_EQ(TestBall::collisionVolume().segment_length_mm, 0.0 * mm);  // sphere
    EXPECT_EQ(TestBall::restitution(), 0.9);
    EXPECT_EQ(TestBall::lifetime(), 3'000'000'000 * ns);
    EXPECT_EQ(TestBall::airDragCoeff(), 2e-7 / mm);
    EXPECT_FALSE(TestBall::hasExplosion());
    EXPECT_EQ(TestBall::explosionExplosiveDamage(), 0.0);  // ProjectileEntity's default
}

TEST(ChaingunRoundTest, MatchesChosenConstants) {
    EXPECT_EQ(ChaingunRound::projectileKind(), weapon::ProjectileType::k_bullet_light);
    EXPECT_EQ(ChaingunRound::mass(), weapon::describe(weapon::ProjectileType::k_bullet_light).mass);
    EXPECT_EQ(ChaingunRound::collisionVolume().radius_mm, 60.0 * mm);
    EXPECT_EQ(ChaingunRound::collisionVolume().segment_length_mm, 0.0 * mm);  // sphere
    EXPECT_EQ(ChaingunRound::restitution(), 0.0);  // ProjectileEntity's default, not overridden
    EXPECT_EQ(ChaingunRound::lifetime(), 1'500'000'000 * ns);
    EXPECT_EQ(ChaingunRound::airDragCoeff(), 5e-8 / mm);
    EXPECT_FALSE(ChaingunRound::hasExplosion());
    EXPECT_EQ(ChaingunRound::explosionExplosiveDamage(), 0.0);  // ProjectileEntity's default
}

TEST(DiscProjectileTest, MatchesChosenConstants) {
    EXPECT_EQ(DiscProjectile::projectileKind(), weapon::ProjectileType::k_disc);
    EXPECT_EQ(DiscProjectile::mass(), weapon::describe(weapon::ProjectileType::k_disc).mass);
    EXPECT_EQ(DiscProjectile::collisionVolume().radius_mm, 160.0 * mm);
    EXPECT_EQ(DiscProjectile::collisionVolume().segment_length_mm, 0.0 * mm);
    EXPECT_EQ(DiscProjectile::restitution(), 0.0);
    EXPECT_EQ(DiscProjectile::lifetime(), 5'000'000'000 * ns);
    EXPECT_EQ(DiscProjectile::airDragCoeff(), 1e-8 / mm);
    EXPECT_TRUE(DiscProjectile::hasExplosion());
    EXPECT_EQ(DiscProjectile::explosionRadiusMm(), 4500.0 * mm);
}

TEST(GrenadeProjectileTest, MatchesChosenConstants) {
    EXPECT_EQ(GrenadeProjectile::projectileKind(), weapon::ProjectileType::k_grenade);
    EXPECT_EQ(GrenadeProjectile::mass(), 1.2 * kg);
    EXPECT_EQ(GrenadeProjectile::collisionVolume().radius_mm, 70.0 * mm);
    EXPECT_EQ(GrenadeProjectile::collisionVolume().segment_length_mm, 0.0 * mm);
    EXPECT_EQ(GrenadeProjectile::restitution(), 0.5);
    EXPECT_EQ(GrenadeProjectile::airDragCoeff(), 1e-6 / mm);
    EXPECT_TRUE(GrenadeProjectile::hasExplosion());
    EXPECT_EQ(GrenadeProjectile::explosionRadiusMm(), 6000.0 * mm);
}

TEST(MortarShellTest, MatchesChosenConstants) {
    EXPECT_EQ(MortarShell::projectileKind(), weapon::ProjectileType::k_mortar_shell);
    EXPECT_EQ(MortarShell::mass(), 10.0 * kg);
    EXPECT_EQ(MortarShell::collisionVolume().radius_mm, 150.0 * mm);
    EXPECT_EQ(MortarShell::collisionVolume().segment_length_mm, 0.0 * mm);
    EXPECT_GT(MortarShell::restitution(), 0.0);
    EXPECT_LT(MortarShell::restitution(), 1.0);
    EXPECT_EQ(MortarShell::airDragCoeff(), 4.5e-6 / mm);
    EXPECT_TRUE(MortarShell::hasExplosion());
    EXPECT_EQ(MortarShell::explosionRadiusMm(), 12'000.0 * mm);
}

// Each exploding class reads its push and yield from its row of the explosion table.
TEST(ExplodingProjectileClassesTest, PushAndYieldEqualTheirExplosionRows) {
    auto const* disc = extension<weapon::Explosion>(weapon::WeaponType::k_disc_launcher_s);
    auto const* grenade =
        extension<weapon::Explosion>(weapon::WeaponType::k_grenade_impact_explosive);
    auto const* mortar = extension<weapon::Explosion>(weapon::WeaponType::k_mortar);
    ASSERT_NE(disc, nullptr);
    ASSERT_NE(grenade, nullptr);
    ASSERT_NE(mortar, nullptr);
    EXPECT_QUANTITY_EQ(disc->peak_impulse, DiscProjectile::explosionPeakImpulse());
    EXPECT_EQ(DiscProjectile::explosionExplosiveDamage(), disc->explosive_damage);
    EXPECT_QUANTITY_EQ(grenade->peak_impulse, GrenadeProjectile::explosionPeakImpulse());
    EXPECT_EQ(GrenadeProjectile::explosionExplosiveDamage(), grenade->explosive_damage);
    EXPECT_QUANTITY_EQ(mortar->peak_impulse, MortarShell::explosionPeakImpulse());
    EXPECT_EQ(MortarShell::explosionExplosiveDamage(), mortar->explosive_damage);
}

// --- Lookup functions: must be exact pass-throughs to each CRTP class's
// own accessors, for every weapon::ProjectileType. ---

// weapon::describe
// is required to be constexpr-evaluable -- a static_assert on one kind. If
// this stopped compiling, the table (or the accessor) quietly stopped being a
// real constexpr constant, which is the whole point of the projectile_properties.hpp
// split (a neutral consumer that only reads these two lookups must not pull in
// object code, per that header's own doc comment).
static_assert(weapon::describe(weapon::ProjectileType::k_ball).mass == 5.0 * kg);
static_assert(
    yieldPropertiesForWeapon(referenceWeapon(weapon::ProjectileType::k_disc)).has_explosion);

// For every weapon::ProjectileType, the
// table's row equals the value the entity class reports --
// every field, every kind, not just the spot checks below. Pinned against the
// same CRTP accessors MatchesChosenConstants above already pins, so this is a
// property of the *pairing*, not a second set of invented numbers.
TEST(PhysicsPropertiesForProjectileTest, EveryFieldMatchesTheOwningEntityForEveryKind) {
    auto const expect_matches = [](weapon::ProjectileType kind, MilliMeterF64 radius_mm,
                                   KilogramF64 mass, double restitution,
                                   PerMilliMeterF64 air_drag_coeff) {
        weapon::ProjectileDescription const props = weapon::describe(kind);
        EXPECT_EQ(props.radius, radius_mm) << "kind " << static_cast<int>(kind);
        EXPECT_EQ(props.mass, mass) << "kind " << static_cast<int>(kind);
        EXPECT_EQ(props.restitution, restitution) << "kind " << static_cast<int>(kind);
        EXPECT_EQ(props.air_drag, air_drag_coeff) << "kind " << static_cast<int>(kind);
    };
    expect_matches(weapon::ProjectileType::k_ball, TestBall::collisionVolume().radius_mm,
                   TestBall::mass(), TestBall::restitution(), TestBall::airDragCoeff());
    expect_matches(weapon::ProjectileType::k_bullet_light,
                   ChaingunRound::collisionVolume().radius_mm, ChaingunRound::mass(),
                   ChaingunRound::restitution(), ChaingunRound::airDragCoeff());
    expect_matches(weapon::ProjectileType::k_disc, DiscProjectile::collisionVolume().radius_mm,
                   DiscProjectile::mass(), DiscProjectile::restitution(),
                   DiscProjectile::airDragCoeff());
    expect_matches(weapon::ProjectileType::k_grenade,
                   GrenadeProjectile::collisionVolume().radius_mm, GrenadeProjectile::mass(),
                   GrenadeProjectile::restitution(), GrenadeProjectile::airDragCoeff());
    expect_matches(weapon::ProjectileType::k_mortar_shell, MortarShell::collisionVolume().radius_mm,
                   MortarShell::mass(), MortarShell::restitution(), MortarShell::airDragCoeff());

    // affected_by_gravity has no CRTP accessor of its own (it's read directly
    // by stepProjectile) -- pinned here against the one other place this
    // project documents it: projectile_properties.hpp's own struct comment
    // ("Discs self-propel on a flat trajectory ... the one kind that ignores
    // gravity"); DiscIgnoresGravityBallisticKindsDrop above exercises the
    // behavior this flag drives.
    EXPECT_FALSE(weapon::describe(weapon::ProjectileType::k_disc).affected_by_gravity);
    EXPECT_TRUE(weapon::describe(weapon::ProjectileType::k_ball).affected_by_gravity);
    EXPECT_TRUE(weapon::describe(weapon::ProjectileType::k_bullet_light).affected_by_gravity);
    EXPECT_TRUE(weapon::describe(weapon::ProjectileType::k_grenade).affected_by_gravity);
    EXPECT_TRUE(weapon::describe(weapon::ProjectileType::k_mortar_shell).affected_by_gravity);
}

TEST(YieldPropertiesForProjectileTest, EveryFieldMatchesTheOwningEntityForEveryExplodingKind) {
    auto const expect_matches = [](weapon::ProjectileType kind, NanosecondI64 lifetime) {
        ProjectileYieldProperties const props = yieldPropertiesForWeapon(referenceWeapon(kind));
        EXPECT_EQ(props.lifetime, lifetime) << "kind " << static_cast<int>(kind);
    };
    expect_matches(weapon::ProjectileType::k_ball, TestBall::lifetime());
    expect_matches(weapon::ProjectileType::k_bullet_light, ChaingunRound::lifetime());
    expect_matches(weapon::ProjectileType::k_disc, DiscProjectile::lifetime());

    // The non-exploding kinds' yield fields (has_explosion already covered by
    // NonExplodingKindsReportNoExplosion above) -- radius/impulse/damage stay
    // at the struct's zero default for k_ball/k_bullet_light, per
    // projectile_properties.hpp's own table comment.
    EXPECT_EQ(yieldPropertiesForWeapon(referenceWeapon(weapon::ProjectileType::k_ball))
                  .explosion_radius_mm,
              0.0 * mm);
    EXPECT_EQ(yieldPropertiesForWeapon(referenceWeapon(weapon::ProjectileType::k_bullet_light))
                  .explosion_radius_mm,
              0.0 * mm);
}

TEST(PhysicsPropertiesForProjectileTest, MatchesEachEntitysOwnAccessors) {
    weapon::ProjectileDescription const ball_props =
        weapon::describe(weapon::ProjectileType::k_ball);
    EXPECT_EQ(ball_props.radius, TestBall::collisionVolume().radius_mm);
    EXPECT_EQ(ball_props.mass, TestBall::mass());
    EXPECT_EQ(ball_props.restitution, TestBall::restitution());
    EXPECT_EQ(ball_props.air_drag, TestBall::airDragCoeff());

    weapon::ProjectileDescription const round_props =
        weapon::describe(weapon::ProjectileType::k_bullet_light);
    EXPECT_EQ(round_props.radius, ChaingunRound::collisionVolume().radius_mm);
    EXPECT_EQ(round_props.mass, ChaingunRound::mass());

    weapon::ProjectileDescription const disc_props =
        weapon::describe(weapon::ProjectileType::k_disc);
    EXPECT_EQ(disc_props.radius, DiscProjectile::collisionVolume().radius_mm);
    EXPECT_EQ(disc_props.mass, DiscProjectile::mass());

    weapon::ProjectileDescription const grenade_props =
        weapon::describe(weapon::ProjectileType::k_grenade);
    EXPECT_EQ(grenade_props.radius, GrenadeProjectile::collisionVolume().radius_mm);
    EXPECT_EQ(grenade_props.mass, GrenadeProjectile::mass());

    weapon::ProjectileDescription const mortar_props =
        weapon::describe(weapon::ProjectileType::k_mortar_shell);
    EXPECT_EQ(mortar_props.radius, MortarShell::collisionVolume().radius_mm);
    EXPECT_EQ(mortar_props.mass, MortarShell::mass());
}

TEST(IsSmallTest, OnlyChaingunRoundIsSmall) {
    EXPECT_TRUE(isSmall(weapon::ProjectileType::k_bullet_light));
    EXPECT_FALSE(isSmall(weapon::ProjectileType::k_ball));
    EXPECT_FALSE(isSmall(weapon::ProjectileType::k_disc));
    EXPECT_FALSE(isSmall(weapon::ProjectileType::k_grenade));
    EXPECT_FALSE(isSmall(weapon::ProjectileType::k_mortar_shell));
}

TEST(YieldPropertiesForProjectileTest, NonExplodingKindsReportNoExplosion) {
    EXPECT_FALSE(
        yieldPropertiesForWeapon(referenceWeapon(weapon::ProjectileType::k_ball)).has_explosion);
    EXPECT_FALSE(yieldPropertiesForWeapon(referenceWeapon(weapon::ProjectileType::k_bullet_light))
                     .has_explosion);
}

TEST(YieldPropertiesForProjectileTest, MatchesEachEntitysOwnAccessors) {
    ProjectileYieldProperties const disc_props =
        yieldPropertiesForWeapon(referenceWeapon(weapon::ProjectileType::k_disc));
    EXPECT_TRUE(disc_props.has_explosion);
    EXPECT_EQ(disc_props.explosion_radius_mm, DiscProjectile::explosionRadiusMm());
    EXPECT_EQ(disc_props.explosion_peak_impulse, DiscProjectile::explosionPeakImpulse());
    EXPECT_EQ(disc_props.explosion_explosive_damage, DiscProjectile::explosionExplosiveDamage());
    EXPECT_EQ(disc_props.lifetime, DiscProjectile::lifetime());

    ProjectileYieldProperties const grenade_props =
        yieldPropertiesForWeapon(referenceWeapon(weapon::ProjectileType::k_grenade));
    EXPECT_TRUE(grenade_props.has_explosion);
    EXPECT_EQ(grenade_props.explosion_radius_mm, GrenadeProjectile::explosionRadiusMm());
    EXPECT_EQ(grenade_props.explosion_peak_impulse, GrenadeProjectile::explosionPeakImpulse());
    EXPECT_EQ(grenade_props.explosion_explosive_damage,
              GrenadeProjectile::explosionExplosiveDamage());

    ProjectileYieldProperties const mortar_props =
        yieldPropertiesForWeapon(referenceWeapon(weapon::ProjectileType::k_mortar_shell));
    EXPECT_TRUE(mortar_props.has_explosion);
    EXPECT_EQ(mortar_props.explosion_radius_mm, MortarShell::explosionRadiusMm());
    EXPECT_EQ(mortar_props.explosion_peak_impulse, MortarShell::explosionPeakImpulse());
    EXPECT_EQ(mortar_props.explosion_explosive_damage, MortarShell::explosionExplosiveDamage());
}

// --- stepProjectile vs. structures ---

TEST(StepProjectileTest, BouncesOffAStructureWallWithRestitution) {
    GameMap map = makeFlatGroundMap();
    // A vertical wall box whose -x face is at x=2500.
    map.structures.push_back(wallBox(3000, 0, 1000, 500, 2000, 2000));
    TestBall const ball;

    ProjectileState state;
    state.live.position = Vec3Point<ExactLength>{2000 * mm, 0 * mm, 1000 * mm};
    state.live.velocity = Vec3<ExactSpeed>{5000 * mm / s, 0 * mm / s, 0 * mm / s};

    for (int i = 0; i < 50; ++i) {
        ProjectileState const next = stepProjectile(state, map, tickFromNanos(0));
        if (state.live.velocity.x > 0 * mm / s && next.live.velocity.x < 0 * mm / s) {
            double const ratio =
                static_cast<double>(next.live.velocity.x.numerical_value_in(mm / s)) /
                -static_cast<double>(state.live.velocity.x.numerical_value_in(mm / s));
            EXPECT_NEAR(ratio, ball.restitution(), 0.05);
            return;
        }
        state = next;
    }
    FAIL() << "ball never bounced off the structure wall";
}

TEST(StepProjectileTest, DiscDespawnsOnAStructureWall) {
    GameMap map = makeFlatGroundMap();
    map.structures.push_back(wallBox(3000, 0, 1000, 500, 2000, 2000));  // -x face at x=2500

    ProjectileState state;
    state.spawn.weapon = referenceWeapon(weapon::ProjectileType::k_disc);
    state.live.position = Vec3Point<ExactLength>{2400 * mm, 0 * mm, 1000 * mm};
    state.live.velocity =
        Vec3<ExactSpeed>{50'000 * mm / s, 0 * mm / s, 0 * mm / s};  // crosses in a tick

    ProjectileState const next = stepProjectile(state, map, tickFromNanos(0));
    EXPECT_TRUE(next.live.should_despawn);
    EXPECT_LT(static_cast<double>(next.live.position.x.numerical_value_in(mm)),
              2500.0);  // no tunnel
}

// --- stepProjectile with solids: impact_solid (deployables) -----------------
// \detail: "sets the returned state's `impact_solid` to the `solid_index` of
// whichever element of `solids` this tick's structure contact hit ... -1 when
// this tick had no structure/deployable contact at all." Reset to -1 by
// every call before it decides that tick's contacts (transient, never
// serialized).

TEST(StepProjectileSolidsOverloadTest, ImpactSolidNamesTheIndexOfTheHitSolid) {
    GameMap const map = makeFlatGroundMap();  // no map.structures entries
    std::vector<StructurePrimitive> const solids = {
        wallBox(-100'000, 0, 1000, 500, 2000, 2000),  // far away, never touched
        wallBox(3000, 0, 1000, 500, 2000, 2000),      // -x face at x=2500: the one actually hit
    };

    ProjectileState state;
    state.spawn.weapon = referenceWeapon(weapon::ProjectileType::k_disc);
    state.live.position = Vec3Point<ExactLength>{2400 * mm, 0 * mm, 1000 * mm};
    state.live.velocity =
        Vec3<ExactSpeed>{50'000 * mm / s, 0 * mm / s, 0 * mm / s};  // crosses in a tick

    ProjectileState const next =
        stepProjectile(state, map, tickFromNanos(0), freeHeading(), solids);
    EXPECT_TRUE(next.live.should_despawn);
    EXPECT_EQ(next.scratch.impact_solid, 1);
}

TEST(StepProjectileSolidsOverloadTest, AMissLeavesImpactSolidAtMinusOne) {
    GameMap const map = makeFlatGroundMap();
    std::vector<StructurePrimitive> const solids = {wallBox(100'000, 0, 1000, 500, 2000, 2000)};

    ProjectileState state;
    state.live.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 5000 * mm};  // clear of everything
    state.live.velocity = Vec3<ExactSpeed>{0 * mm / s, 0 * mm / s, 0 * mm / s};

    ProjectileState const next =
        stepProjectile(state, map, tickFromNanos(0), freeHeading(), solids);
    EXPECT_EQ(next.scratch.impact_solid, -1);
}

// The four-argument form forwards to the solids overload with map.structures,
// so a plain map-structure hit also names its (map.structures) index.
TEST(StepProjectileSolidsOverloadTest, FourArgFormNamesTheMapStructureIndex) {
    GameMap map = makeFlatGroundMap();
    map.structures.push_back(wallBox(-100'000, 0, 1000, 500, 2000, 2000));  // index 0, untouched
    map.structures.push_back(wallBox(3000, 0, 1000, 500, 2000, 2000));      // index 1, hit

    ProjectileState state;
    state.spawn.weapon = referenceWeapon(weapon::ProjectileType::k_disc);
    state.live.position = Vec3Point<ExactLength>{2400 * mm, 0 * mm, 1000 * mm};
    state.live.velocity = Vec3<ExactSpeed>{50'000 * mm / s, 0 * mm / s, 0 * mm / s};

    ProjectileState const next = stepProjectile(state, map, tickFromNanos(0));
    EXPECT_TRUE(next.live.should_despawn);
    EXPECT_EQ(next.scratch.impact_solid, 1);
}

// Transient: a tick with no contact resets it to -1 again, even right after a
// tick that DID set it (a bouncing kind survives the impact and keeps going).
TEST(StepProjectileSolidsOverloadTest, ImpactSolidIsMinusOneAgainOnANoContactTick) {
    GameMap const map = makeFlatGroundMap();
    std::vector<StructurePrimitive> const solids = {wallBox(3000, 0, 1000, 500, 2000, 2000)};

    ProjectileState state;  // default kind (k_ball): bounces instead of despawning
    state.live.position = Vec3Point<ExactLength>{2000 * mm, 0 * mm, 1000 * mm};
    state.live.velocity =
        Vec3<ExactSpeed>{5000 * mm / s, 0 * mm / s, 0 * mm / s};  // heading into the wall

    ProjectileState hit = state;
    int hit_tick = -1;
    for (int t = 0; t < 50 && hit_tick < 0; ++t) {
        hit = stepProjectile(hit, map, tickFromNanos(0), freeHeading(), solids);
        if (hit.scratch.impact_solid >= 0) hit_tick = t;
    }
    ASSERT_GE(hit_tick, 0) << "the ball never actually touched the wall";
    EXPECT_EQ(hit.scratch.impact_solid, 0);

    // The very next tick, stepped against an EMPTY solids span (no possible
    // contact at all): the transient must read -1 again.
    ProjectileState const after = stepProjectile(hit, map, tickFromNanos(0), freeHeading(),
                                                 std::vector<StructurePrimitive>{});
    EXPECT_EQ(after.scratch.impact_solid, -1);
}

// --- projectileImpactDamage --------------------------------------------------
// \detail: exactly the expression resolveProjectileCollisions applies inline
// for a direct hit -- pinned by running both on the same inputs.

TEST(ProjectileImpactDamageTest, MatchesResolveProjectileCollisionsDirectHitDamage) {
    suit::SuitType const suit = suit::SuitType::k_light;
    ChaingunRound const round;
    ProjectileState shot;
    shot.spawn.weapon = weapon::WeaponType::k_chaingun_s;
    shot.spawn.owner = 7;
    shot.live.position = Vec3Point<ExactLength>{
        static_cast<Millimeters>(
            asMm(suit::describe(suit).radius + round.collisionVolume().radius_mm) - 10.0) *
            mm,
        0 * mm, static_cast<Millimeters>(asMm(suit::describe(suit).height) / 2.0) * mm};
    shot.live.prev_position = shot.live.position;
    shot.live.velocity = Vec3<ExactSpeed>{-50'000 * mm / s, 0 * mm / s, 0 * mm / s};

    std::vector<PlayerState> agents(1, freshAgent());
    agents[0].spawn.agent_id = 2;
    agents[0].live.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    agents[0].live.body.prev_position = agents[0].live.body.position;

    // Independently: the stationary agent's relative velocity IS the round's
    // own velocity.
    std::int32_t const predicted = projectileImpactDamage(shot, Vec3<Speed>{shot.live.velocity});

    std::vector<ProjectileState> rounds = {shot};
    std::vector<DamageEvent> damage;
    resolveProjectileCollisions(&agents, tickFromNanos(200'000'000), &rounds, &damage);

    ASSERT_EQ(damage.size(), 1u);
    EXPECT_EQ(damage[0].amount, predicted);
}

TEST(ProjectileImpactDamageTest, ZeroRelativeVelocityDealsNothing) {
    ProjectileState shot;
    shot.spawn.weapon = weapon::WeaponType::k_chaingun_s;
    EXPECT_EQ(projectileImpactDamage(shot, Vec3<Speed>{0 * (m / s), 0 * (m / s), 0 * (m / s)}), 0);
}

TEST(ProjectileImpactDamageTest, AnExplodingRoundDealsItsBluntDirectHit) {
    ProjectileState shot;
    shot.spawn.weapon = weapon::WeaponType::k_disc_launcher_s;  // exploding: no hit_impulse
    Speed const speed = 40.0 * (m / s);
    EXPECT_EQ(projectileImpactDamage(shot, Vec3<Speed>{speed, 0.0 * (m / s), 0.0 * (m / s)}),
              directImpactHitpoints(shot.spawn.weapon, speed));
}

TEST(ProjectileImpactDamageTest, EqualsDirectImpactHitpointsAtTheVelocityMagnitudeForEachClass) {
    Vec3<Speed> const v{30.0 * (m / s), -10.0 * (m / s), 5.0 * (m / s)};
    for (weapon::WeaponType const w :
         {weapon::WeaponType::k_chaingun_s, weapon::WeaponType::k_disc_launcher_s}) {
        ProjectileState shot;
        shot.spawn.weapon = w;
        EXPECT_EQ(projectileImpactDamage(shot, v), directImpactHitpoints(w, magnitude(v)))
            << static_cast<int>(w);
    }
}

TEST(ProjectileImpactDamageTest, AHeadOnTargetTakesMoreThanAFleeingOne) {
    Speed const round = 100.0 * (m / s);
    Speed const target = 50.0 * (m / s);
    Speed const none = 0.0 * (m / s);
    for (weapon::WeaponType const w :
         {weapon::WeaponType::k_chaingun_s, weapon::WeaponType::k_disc_launcher_s}) {
        ProjectileState shot;
        shot.spawn.weapon = w;
        EXPECT_GT(projectileImpactDamage(shot, Vec3<Speed>{round + target, none, none}),
                  projectileImpactDamage(shot, Vec3<Speed>{round - target, none, none}))
            << static_cast<int>(w);
    }
}

// --- projectileHitImpulse ------------------------------------------

namespace {
double newtonSecondsOf(MomentumF64 j) { return j.numerical_value_in(kg * m / s); }
double magnitudeNs(Vec3<MomentumF64> const& j) {
    return std::sqrt(newtonSecondsOf(j.x) * newtonSecondsOf(j.x) +
                     newtonSecondsOf(j.y) * newtonSecondsOf(j.y) +
                     newtonSecondsOf(j.z) * newtonSecondsOf(j.z));
}
}  // namespace

TEST(ProjectileHitImpulseTest, ARowWithoutHitImpulseGivesZeroImpulseAndItsBluntHit) {
    ProjectileState shot;
    shot.spawn.weapon = weapon::WeaponType::k_disc_launcher_s;
    ASSERT_EQ(weapon::describe(shot.spawn.weapon).firing.hit_impulse, 0.0 * kg * m / s);
    Vec3<Speed> const v{30.0 * (m / s), -10.0 * (m / s), 5.0 * (m / s)};
    EXPECT_DOUBLE_EQ(magnitudeNs(projectileHitImpulse(shot, v)), 0.0);
    EXPECT_EQ(projectileImpactDamage(shot, v),
              directImpactHitpoints(shot.spawn.weapon, magnitude(v)));
}

TEST(ProjectileHitImpulseTest,
     AtLaunchSpeedTheMagnitudeIsTheRowsHitImpulseAlongTheRelativeVelocity) {
    for (weapon::WeaponType const t :
         {weapon::WeaponType::k_chaingun_s, weapon::WeaponType::k_pistol,
          weapon::WeaponType::k_railgun, weapon::WeaponType::k_shuriken_launcher_l}) {
        ProjectileState shot;
        shot.spawn.weapon = t;
        double const speed_m_s = launchSpeedMmPerSecond(t) / 1000.0;
        Vec3d const dir = normalized(Vec3d{3.0, -4.0, 12.0});
        Vec3<Speed> const v{dir.x * speed_m_s * (m / s), dir.y * speed_m_s * (m / s),
                            dir.z * speed_m_s * (m / s)};
        Vec3<MomentumF64> const j = projectileHitImpulse(shot, v);
        double const expected = newtonSecondsOf(weapon::describe(t).firing.hit_impulse);
        ASSERT_GT(expected, 0.0) << static_cast<int>(t);
        EXPECT_NEAR(magnitudeNs(j), expected, 1e-6 * expected) << static_cast<int>(t);
        EXPECT_NEAR(newtonSecondsOf(j.x) / magnitudeNs(j), dir.x, 1e-9);
        EXPECT_NEAR(newtonSecondsOf(j.y) / magnitudeNs(j), dir.y, 1e-9);
        EXPECT_NEAR(newtonSecondsOf(j.z) / magnitudeNs(j), dir.z, 1e-9);
    }
}

TEST(ProjectileHitImpulseTest, HalvingTheRelativeSpeedHalvesTheImpulse) {
    ProjectileState shot;
    shot.spawn.weapon = weapon::WeaponType::k_chaingun_m;
    Vec3<Speed> const v{0.0 * (m / s), 400.0 * (m / s), -30.0 * (m / s)};
    Vec3<Speed> const half{0.0 * (m / s), 200.0 * (m / s), -15.0 * (m / s)};
    double const full_ns = magnitudeNs(projectileHitImpulse(shot, v));
    ASSERT_GT(full_ns, 0.0);
    EXPECT_NEAR(magnitudeNs(projectileHitImpulse(shot, half)), 0.5 * full_ns, 1e-9 * full_ns);
}

TEST(ProjectileImpactDamageTest, IsTheRoundedPenetratingHitpointsOfTheHitImpulseAndNonDecreasing) {
    ProjectileState shot;
    shot.spawn.weapon = weapon::WeaponType::k_impaler_m;
    double const muzzle = launchSpeedMmPerSecond(shot.spawn.weapon) / 1000.0;
    std::int32_t last = 0;
    for (int i = 0; i <= 20; ++i) {
        Vec3<Speed> const v{muzzle * i / 10.0 * (m / s), 0.0 * (m / s), 0.0 * (m / s)};
        std::int32_t const hp = projectileImpactDamage(shot, v);
        double const raw = penetratingHitpoints(
            MomentumF64{magnitudeNs(projectileHitImpulse(shot, v)) * kg * m / s});
        EXPECT_GE(hp, last);
        EXPECT_EQ(hp, std::llround(raw)) << i;
        last = hp;
    }
}

// The hit impulse grows linearly with impact speed, so a chaingun round
// dealt at half its own muzzle speed must deal strictly less damage than at full muzzle speed --
// never a hardcoded hitpoint value, just the monotone relation projectileImpactDamage's own formula
// promises.
TEST(ProjectileImpactDamageTest, ChaingunRoundDamageIsMonotoneInImpactSpeed) {
    ProjectileState shot;
    shot.spawn.weapon = weapon::WeaponType::k_chaingun_s;
    double const muzzle_speed_m_s =
        launchSpeedMmPerSecond(weapon::WeaponType::k_chaingun_s) / 1000.0;

    std::int32_t const at_muzzle = projectileImpactDamage(
        shot, Vec3<Speed>{muzzle_speed_m_s * (m / s), 0.0 * (m / s), 0.0 * (m / s)});
    std::int32_t const at_half = projectileImpactDamage(
        shot, Vec3<Speed>{0.5 * muzzle_speed_m_s * (m / s), 0.0 * (m / s), 0.0 * (m / s)});

    EXPECT_GE(at_half, 1);
    EXPECT_LT(at_half, at_muzzle);
}

// projectileImpactDamage at a row's own muzzle
// speed must equal nominalShotDamage(t) (rounded) for every row firing
// k_bullet_light -- the same formula, stated twice in the two headers' own Doxygen. Covers the
// pistol/shotgun/chaingun s/m/l compensation together with the protector turret (which fires
// through weapon::describe(k_chaingun_s)) and the shotgun's own pellets (same
// kind).
TEST(ProjectileImpactDamageTest, MuzzleSpeedDamageEqualsNominalShotDamageForEveryChaingunRoundRow) {
    for (weapon::WeaponType const t :
         {weapon::WeaponType::k_pistol, weapon::WeaponType::k_shotgun,
          weapon::WeaponType::k_chaingun_s, weapon::WeaponType::k_chaingun_m,
          weapon::WeaponType::k_chaingun_l}) {
        weapon::WeaponDescription const& spec = weapon::describe(t);
        ASSERT_EQ(weapon::projectile(spec.type), weapon::ProjectileType::k_bullet_light)
            << static_cast<int>(t);

        ProjectileState shot;
        shot.spawn.weapon = t;
        double const muzzle_speed_m_s = launchSpeedMmPerSecond(spec.type) / 1000.0;
        std::int32_t const predicted = projectileImpactDamage(
            shot, Vec3<Speed>{muzzle_speed_m_s * (m / s), 0.0 * (m / s), 0.0 * (m / s)});

        // nominalShotDamage(t) is the hit at muzzle-speed relative velocity (see its own doc
        // comment), so the expected value is simply its rounded form.
        std::int32_t const expected = static_cast<std::int32_t>(std::llround(nominalShotDamage(t)));
        EXPECT_EQ(predicted, expected) << static_cast<int>(t);
    }
}

// --- spawnThrownProjectile: same aim/velocity
// derivation as spawnFiredProjectile, but through the arm's own catalogue
// row (weapon::describe(state.spawn.arm_weapon)) instead of currentWeapon(state), and its own spawn
// origin --
// weapon_pose.hpp's throwOrigin(state, aim_direction), the eye-frame
// top-right offset (suit-scaled, no surface cast). ---

TEST(SpawnThrownProjectileTest, MatchesSpawnFiredProjectilesAimAndOwnLaunchSpeed) {
    PlayerState state = freshAgent();
    state.live.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 5000 * mm};
    state.live.body.velocity = Vec3<ExactSpeed>{1000 * mm / s, 200 * mm / s, 0 * mm / s};
    state.live.arm.item = ArmItem::k_grenade;

    PlayerInputState input;
    // Off-axis and non-degenerate, so the aim direction isn't accidentally
    // axis-aligned in a way that would mask a bug in the shared derivation.
    input.controls.aim_target = Vec3Point<ExactLength>{10'000 * mm, 3'000 * mm, 6'000 * mm};

    ProjectileState const thrown = spawnThrownProjectile(state, input, k_spawn_tick);
    EXPECT_EQ(projectileBody(thrown), weapon::ProjectileType::k_grenade);

    PlayerState fired_state = state;
    fired_state.spawn.loadout.weapons[0] = weapon::WeaponType::k_grenade_launcher_s;
    fired_state.live.slots.current = 0;
    ProjectileState const fired = spawnFiredProjectile(fired_state, input, k_spawn_tick);

    // Position is NOT compared here: the hand path
    // spawns at the held weapon box's muzzle (kinematics/weapon_pose.hpp's muzzlePoint) while the
    // arm still casts from the capsule surface -- the two are not the same formula with a
    // vertical offset. See SpawnMatchesTheShiftedAxisSurfaceCastForEachSuit below for the arm's own
    // position derivation, and LeavesTheThrowersCapsuleBeforeTheOwnerGraceEndsAtPitchMinus60Up for
    // its clearance property.

    // Only the launch speed matches (the arm's row vs the grenade launcher S's own): each
    // launch's DIRECTION is not expected to agree between the two, since the throw origin
    // and the muzzle are different points -- both correct their own direction from their own
    // spawn position toward the same aim_target instead (see spawnFiredProjectile's doc comment),
    // so the two spawn points' rays to aim_target genuinely diverge by the offset between them.
    Vec3<Speed> const thrown_launch =
        Vec3<Speed>{thrown.live.velocity} - Vec3<Speed>{state.live.body.velocity};
    Vec3<Speed> const fired_launch =
        Vec3<Speed>{fired.live.velocity} - Vec3<Speed>{state.live.body.velocity};
    double const thrown_speed = magnitude(thrown_launch).numerical_value_in(mm / s);
    double const fired_speed = magnitude(fired_launch).numerical_value_in(mm / s);
    EXPECT_NEAR(thrown_speed, launchSpeedMmPerSecond(weapon::k_default_arm_throw), 1.0);
    EXPECT_NEAR(fired_speed, launchSpeedMmPerSecond(weapon::WeaponType::k_grenade_launcher_s), 1.0);

    // Each launch direction instead matches normalize(aim_target - its OWN spawn position) --
    // the property this fix exists to guarantee: the trajectory passes through the crosshair
    // target regardless of which muzzle/origin it actually left from.
    Vec3<Length> const aim{input.controls.aim_target->x, input.controls.aim_target->y,
                           input.controls.aim_target->z};
    Vec3<Length> const thrown_spawn{thrown.live.position.x, thrown.live.position.y,
                                    thrown.live.position.z};
    Vec3<Length> const fired_spawn{fired.live.position.x, fired.live.position.y,
                                   fired.live.position.z};
    Vec3<double> const expected_thrown_dir = normalized(aim - thrown_spawn);
    Vec3<double> const expected_fired_dir = normalized(aim - fired_spawn);
    EXPECT_NEAR(thrown_launch.x.numerical_value_in(mm / s) / thrown_speed, expected_thrown_dir.x,
                5e-5);
    EXPECT_NEAR(thrown_launch.y.numerical_value_in(mm / s) / thrown_speed, expected_thrown_dir.y,
                5e-5);
    EXPECT_NEAR(thrown_launch.z.numerical_value_in(mm / s) / thrown_speed, expected_thrown_dir.z,
                5e-5);
    EXPECT_NEAR(fired_launch.x.numerical_value_in(mm / s) / fired_speed, expected_fired_dir.x,
                5e-5);
    EXPECT_NEAR(fired_launch.y.numerical_value_in(mm / s) / fired_speed, expected_fired_dir.y,
                5e-5);
    EXPECT_NEAR(fired_launch.z.numerical_value_in(mm / s) / fired_speed, expected_fired_dir.z,
                5e-5);
}

// The aim spawnFiredProjectile/spawnThrownProjectile's doc names: `state` taking the input's view
// angles and aim point, aiming at `effectiveAimTarget` with its view direction.
WeaponAim documentedAim(PlayerState state, PlayerInputState const& input) {
    state.live.look =
        AgentLook{input.controls.view_yaw, input.controls.view_pitch, input.controls.aim_target};
    return weaponAim(state, toLength(effectiveAimTarget(state, input.controls.aim_target)),
                     aimDirFromViewAngles(state));
}

// The spawn point spawnFiredProjectile's doc names: the held box's muzzle for the state's own
// spawn count, before the mm rounding.
Vec3<Length> documentedMuzzle(PlayerState const& state, PlayerInputState const& input) {
    return muzzlePoint(state, documentedAim(state, input), state.live.projectiles_spawned);
}

// The spawn position is exactly weapon_pose.hpp's throwOrigin(state, aim.frame), where aim is the
// documented weaponAim toward the input's aim point -- reproduced here from the public building
// blocks rather than by calling spawnFiredProjectile (which spawns at the held box's muzzle).
void expectThrownSpawnMatchesThrowOriginForSuit(suit::SuitType suit) {
    PlayerState state = freshAgent();
    state.spawn.suit_type = suit;
    state.live.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 5000 * mm};
    state.live.body.velocity = Vec3<ExactSpeed>{1000 * mm / s, 200 * mm / s, 0 * mm / s};
    state.live.arm.item = ArmItem::k_grenade;

    PlayerInputState input;
    input.controls.aim_target = Vec3Point<ExactLength>{10'000 * mm, 3'000 * mm, 6'000 * mm};

    ProjectileState const thrown = spawnThrownProjectile(state, input, k_spawn_tick);

    Vec3<Length> const expected = throwOrigin(state, documentedAim(state, input).frame);

    EXPECT_NEAR(static_cast<double>(toMillimeters(thrown.live.position.x)),
                expected.x.numerical_value_in(mm), 1.0);
    EXPECT_NEAR(static_cast<double>(toMillimeters(thrown.live.position.y)),
                expected.y.numerical_value_in(mm), 1.0);
    EXPECT_NEAR(static_cast<double>(toMillimeters(thrown.live.position.z)),
                expected.z.numerical_value_in(mm), 1.0);
}

TEST(SpawnThrownProjectileTest, SpawnMatchesThrowOriginForEachSuit) {
    expectThrownSpawnMatchesThrowOriginForSuit(suit::SuitType::k_light);
    expectThrownSpawnMatchesThrowOriginForSuit(suit::SuitType::k_medium);
    expectThrownSpawnMatchesThrowOriginForSuit(suit::SuitType::k_heavy);
}

// The throw origin sits exactly |throwOffset(suit)| from the thrower's eye (throwOrigin is
// rigid about the eye), for a Light and a Heavy.
TEST(SpawnThrownProjectileTest, OriginIsTheThrowOffsetsLengthFromTheEyeForLightAndHeavy) {
    Vec3<double> const aim_dir{1.0, 0.0, 0.0};

    PlayerState light_state = freshAgent();
    light_state.spawn.suit_type = suit::SuitType::k_light;
    light_state.live.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};

    PlayerState heavy_state = freshAgent();
    heavy_state.spawn.suit_type = suit::SuitType::k_heavy;
    heavy_state.live.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};

    Length const light_distance =
        magnitude(throwOrigin(light_state, aim_dir) - eyePoint(light_state));
    Length const heavy_distance =
        magnitude(throwOrigin(heavy_state, aim_dir) - eyePoint(heavy_state));

    auto const offset_length_mm = [](suit::SuitType suit) {
        FrameOffsetMm const o = throwOffset(suit);
        return magnitude(Vec3<double>{static_cast<double>(o.right.numerical_value_in(mm)),
                                      static_cast<double>(o.forward.numerical_value_in(mm)),
                                      static_cast<double>(o.up.numerical_value_in(mm))});
    };
    EXPECT_NEAR(light_distance.numerical_value_in(mm), offset_length_mm(suit::SuitType::k_light),
                1e-6);
    EXPECT_NEAR(heavy_distance.numerical_value_in(mm), offset_length_mm(suit::SuitType::k_heavy),
                1e-6);
}

// weapon_pose.hpp's throwOrigin invariant: for every pitch >= -60 deg, every thrown arm item (every
// arm throwable that is thrown, not placed), every suit and yaws in 15-degree steps, the round
// thrown by a thrower standing still 5 m above a flat floor, stepped with stepProjectile tick by
// tick, has its sphere clear of the thrower's capsule at its last graced position (age
// k_owner_collision_grace - k_physics_tick_ns).
TEST(SpawnThrownProjectileTest, LeavesTheThrowersCapsuleBeforeTheOwnerGraceEndsAtPitchMinus60Up) {
    GameMap const map = flatFloor();
    std::int64_t const k_tick_ns = k_physics_tick_ns;
    std::int64_t const k_grace_ns = k_owner_collision_grace.numerical_value_in(ns) - k_tick_ns;
    for (suit::SuitType const suit :
         {suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy}) {
        double const radius = suit::describe(suit).radius.numerical_value_in(mm);
        double const bottom = 5000.0 + radius;
        double const top = 5000.0 + suit::describe(suit).height.numerical_value_in(mm) - radius;
        for (std::size_t i = 0; i < static_cast<std::size_t>(weapon::WeaponType::k_count); ++i) {
            auto const w = static_cast<weapon::WeaponType>(i);
            if (!weapon::isArmThrowable(w) || armPlaces(ArmItem::k_grenade, w)) continue;
            for (int pitch = -60; pitch <= 89; ++pitch) {
                for (int yaw = 0; yaw < 360; yaw += 15) {
                    PlayerState state = freshAgent();
                    state.spawn.suit_type = suit;
                    state.live.arm.item = ArmItem::k_grenade;
                    state.spawn.arm_weapon = w;
                    state.live.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 5000 * mm};
                    Vec3<double> const d = aimDirFromYawPitch(yaw * std::numbers::pi / 180.0,
                                                              pitch * std::numbers::pi / 180.0);
                    Vec3<Length> const target = eyePoint(state) + d * (10'000.0 * mm);
                    PlayerInputState input;
                    input.controls.aim_target =
                        Vec3Point<ExactLength>{std::llround(target.x.numerical_value_in(mm)) * mm,
                                               std::llround(target.y.numerical_value_in(mm)) * mm,
                                               std::llround(target.z.numerical_value_in(mm)) * mm};
                    ProjectileState round = spawnThrownProjectile(state, input, k_spawn_tick);
                    double const reach =
                        radius +
                        weapon::describe(projectileBody(round)).radius.numerical_value_in(mm);
                    for (std::int64_t t = k_tick_ns; t <= k_grace_ns; t += k_tick_ns) {
                        round = stepProjectile(round, map, tickFromNanos(t));
                    }
                    double const x = toMillimetersF64(round.live.position.x);
                    double const y = toMillimetersF64(round.live.position.y);
                    double const z = toMillimetersF64(round.live.position.z);
                    double const along = std::clamp(z, bottom, top);
                    EXPECT_GE(std::sqrt((x * x) + (y * y) + ((z - along) * (z - along))), reach)
                        << suit::name(suit) << " " << weapon::name(w) << " pitch " << pitch
                        << " yaw " << yaw;
                }
            }
        }
    }
}

// Regression: the arm's own state must never leak into the hand-weapon spawn
// point -- this fix only touches spawnThrownProjectile's own cast (see its
// doc comment: "so the arm never touches the hand weapon's own firing
// properties"). Same state/aim, only the arm's charge differs.
TEST(SpawnFiredProjectileTest, SpawnPointIsUnaffectedByTheArmsOwnState) {
    PlayerState state = freshAgent();
    state.live.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 5000 * mm};
    state.spawn.loadout.weapons[0] = weapon::WeaponType::k_grenade_launcher_s;
    state.live.slots.current = 0;
    state.live.arm.item = ArmItem::k_grenade;

    PlayerInputState input;
    input.controls.aim_target = Vec3Point<ExactLength>{10'000 * mm, 3'000 * mm, 6'000 * mm};

    state.live.arm.charge_ns = 0 * ns;
    ProjectileState const arm_idle = spawnFiredProjectile(state, input, k_spawn_tick);

    state.live.arm.charge_ns = k_arm_spinup_ns;  // arm mid-charge
    ProjectileState const arm_charging = spawnFiredProjectile(state, input, k_spawn_tick);

    EXPECT_QUANTITY_EQ(arm_idle.live.position.x, arm_charging.live.position.x);
    EXPECT_QUANTITY_EQ(arm_idle.live.position.y, arm_charging.live.position.y);
    EXPECT_QUANTITY_EQ(arm_idle.live.position.z, arm_charging.live.position.z);
}

// --- spawnFiredProjectile: the firing weapon and the shotgun's pellet_index. ---

// Doc contract (projectile.hpp): the returned state's `weapon` is `currentWeapon(state)`.
TEST(SpawnFiredProjectileTest, SetsWeaponFromTheFiringSlot) {
    PlayerState state = freshAgent();
    state.live.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 5000 * mm};
    state.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_1)] =
        weapon::WeaponType::k_pistol;
    state.live.slots.current = static_cast<std::uint8_t>(InventorySlot::k_weapon_1);

    PlayerInputState input;
    input.controls.aim_target = Vec3Point<ExactLength>{500'000 * mm, 3'000 * mm, 6'000 * mm};

    ProjectileState const fired = spawnFiredProjectile(state, input, k_spawn_tick);

    EXPECT_EQ(fired.spawn.weapon, weapon::WeaponType::k_pistol);
}

// pellet_index > 0 rotates the aim by k_shotgun_pattern's (small) right/up
// mix -- the exact angles are explicitly unspecified, but the
// pellets must (a) differ from the unrotated centre pellet (index 0) and (b)
// stay close to it, not fly off in some unrelated direction.
TEST(SpawnFiredProjectileTest, PelletIndexRotatesTheAimAwayFromButCloseToTheCentrePellet) {
    PlayerState state = freshAgent();
    state.live.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 5000 * mm};
    state.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_1)] =
        weapon::WeaponType::k_shotgun;
    state.live.slots.current = static_cast<std::uint8_t>(InventorySlot::k_weapon_1);

    PlayerInputState input;
    input.controls.aim_target = Vec3Point<ExactLength>{500'000 * mm, 0 * mm, 5000 * mm};

    ProjectileState const centre =
        spawnFiredProjectile(state, input, k_spawn_tick, /*pellet_index=*/0);

    auto const launch_dir = [&](ProjectileState const& p) {
        return normalized(Vec3d{static_cast<double>(p.live.velocity.x.numerical_value_in(mm / s)),
                                static_cast<double>(p.live.velocity.y.numerical_value_in(mm / s)),
                                static_cast<double>(p.live.velocity.z.numerical_value_in(mm / s))});
    };
    Vec3d const centre_dir = launch_dir(centre);

    for (std::size_t pellet_index = 1;
         pellet_index < weapon::describe(weapon::WeaponType::k_shotgun).firing.pellets;
         ++pellet_index) {
        ProjectileState const pellet =
            spawnFiredProjectile(state, input, k_spawn_tick, pellet_index);
        double const cos_to_centre = dot(launch_dir(pellet), centre_dir);
        EXPECT_LT(cos_to_centre, 1.0 - 1e-9)
            << "pellet " << pellet_index << " aimed identically to the centre pellet";
        EXPECT_GT(cos_to_centre, std::cos(10.0 * std::numbers::pi / 180.0))
            << "pellet " << pellet_index << " strayed more than 10 degrees from the centre pellet";
    }
}

// --- spawnFiredProjectile: spawns at the held box's muzzle. ---

// The capsule center spawnFiredProjectile's own doc comment derives the aim direction from
// (feet + half the suit's own height) -- shared by the tests below so each computes its own
// expectation the same way projectile.cpp does.
Vec3<Length> capsuleCenterOf(PlayerState const& state, MilliMeterF64 suit_height_mm) {
    return Vec3<Length>{state.live.body.position.x, state.live.body.position.y,
                        state.live.body.position.z + suit_height_mm * 0.5};
}

// Doc contract (projectile.hpp's spawnFiredProjectile / kinematics/weapon_pose.hpp's muzzlePoint):
// a fired round's spawn position is the held box's muzzle for every weapon but the arm.
TEST(SpawnFiredProjectileTest, SpawnPositionEqualsTheMuzzlePointForADisc) {
    suit::SuitType const suit = suit::SuitType::k_light;
    PlayerState state = freshAgent();
    state.live.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 5000 * mm};
    state.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_2)] =
        weapon::WeaponType::k_disc_launcher_s;
    state.live.slots.current = static_cast<std::uint8_t>(InventorySlot::k_weapon_2);

    PlayerInputState input;
    input.controls.aim_target = Vec3Point<ExactLength>{10'000 * mm, 3'000 * mm, 6'000 * mm};

    ProjectileState const fired = spawnFiredProjectile(state, input, k_spawn_tick);

    Vec3<Length> const expected_muzzle = documentedMuzzle(state, input);

    EXPECT_NEAR(static_cast<double>(toMillimeters(fired.live.position.x)),
                expected_muzzle.x.numerical_value_in(mm), 1.0);
    EXPECT_NEAR(static_cast<double>(toMillimeters(fired.live.position.y)),
                expected_muzzle.y.numerical_value_in(mm), 1.0);
    EXPECT_NEAR(static_cast<double>(toMillimeters(fired.live.position.z)),
                expected_muzzle.z.numerical_value_in(mm), 1.0);
}

// Doc contract: the spawn point is the muzzle, and
// the muzzle is offset from the capsule center it's derived from -- so the launch direction must
// be re-derived from the ACTUAL spawn (muzzle) position toward aim_target, normalize(aim_target -
// muzzle), NOT normalize(aim_target - capsule_center); otherwise the shot flies parallel to, but
// never through, the point under the crosshair.
TEST(SpawnFiredProjectileTest, LaunchDirectionEqualsNormalizedAimTargetMinusTheActualMuzzle) {
    suit::SuitType const suit = suit::SuitType::k_light;
    PlayerState state = freshAgent();
    state.live.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 5000 * mm};
    state.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_1)] =
        weapon::WeaponType::k_pistol;
    state.live.slots.current = static_cast<std::uint8_t>(InventorySlot::k_weapon_1);

    PlayerInputState input;
    input.controls.aim_target = Vec3Point<ExactLength>{20'000 * mm, -4'000 * mm, 1'000 * mm};

    ProjectileState const fired = spawnFiredProjectile(state, input, k_spawn_tick);

    Vec3<Length> const capsule_center = capsuleCenterOf(state, suit::describe(suit).height);
    Vec3<Length> const aim_target{input.controls.aim_target->x, input.controls.aim_target->y,
                                  input.controls.aim_target->z};
    Vec3<double> const capsule_center_dir = normalized(aim_target - capsule_center);
    Vec3<Length> const muzzle = documentedMuzzle(state, input);
    EXPECT_NEAR(toMillimeters(fired.live.position.x), muzzle.x.numerical_value_in(mm), 0.5);
    EXPECT_NEAR(toMillimeters(fired.live.position.y), muzzle.y.numerical_value_in(mm), 0.5);
    EXPECT_NEAR(toMillimeters(fired.live.position.z), muzzle.z.numerical_value_in(mm), 0.5);
    Vec3<Length> const spawn{fired.live.position.x, fired.live.position.y, fired.live.position.z};
    Vec3<double> const expected_dir = normalized(aim_target - spawn);

    Vec3<double> const launch_dir =
        normalized(Vec3<Speed>{fired.live.velocity} - Vec3<Speed>{state.live.body.velocity});
    EXPECT_NEAR(launch_dir.x, expected_dir.x, 1e-6);
    EXPECT_NEAR(launch_dir.y, expected_dir.y, 1e-6);
    EXPECT_NEAR(launch_dir.z, expected_dir.z, 1e-6);

    // Not vacuous: the muzzle-relative direction genuinely differs from the
    // capsule-center-relative one for this off-axis aim.
    EXPECT_GT(std::abs(expected_dir.x - capsule_center_dir.x) +
                  std::abs(expected_dir.y - capsule_center_dir.y) +
                  std::abs(expected_dir.z - capsule_center_dir.z),
              1e-4);
}

// The arm slot's own railgun still fires
// through this same generic path (`is_thrown` false -- physics_world.cpp's own doc: "the arm
// weapon fires through the ordinary fire path... never stepArm"), so the same two contracts above
// hold for it too: spawn position is `muzzlePoint`, launch direction passes through `aim_target`
// from that exact point. The render's own beam-trail muzzle
// reconstruction (`weapon_pose.hpp`'s `beamMuzzlePoint`) must use the POST-correction fired
// direction, or the drawn beam drifts off the round's own straight line over the rail slug's
// typically-short (near-hitscan, resolved within its own spawn tick) travel -- pinning both
// contracts here (the same building blocks scene_viewer's own `aimTargetFor` uses: a ray from the
// agent's OWN feet, yaw 0, `pitch_deg` in {-40, 0, 40}, 10 m out) guards the actual physics ground
// truth the render is supposed to reproduce exactly.
void expectRailgunMuzzleAndDirectionForPitch(suit::SuitType suit_type, double pitch_deg) {
    PlayerState state = freshAgent();
    state.spawn.suit_type = suit_type;
    state.live.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    state.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_arm)] =
        weapon::WeaponType::k_railgun;
    state.live.slots.current = static_cast<std::uint8_t>(InventorySlot::k_arm);
    state.live.arm.item = ArmItem::k_weapon;

    double const pitch_rad = pitch_deg * std::numbers::pi / 180.0;
    double const dx = std::cos(pitch_rad);
    double const dz = std::sin(pitch_rad);
    constexpr double k_aim_distance_mm = 10'000.0;
    PlayerInputState input;
    input.controls.aim_target = Vec3Point<ExactLength>{
        exactLengthFromMm(static_cast<std::int64_t>(std::llround(dx * k_aim_distance_mm))), 0 * mm,
        exactLengthFromMm(static_cast<std::int64_t>(std::llround(dz * k_aim_distance_mm)))};

    ProjectileState const fired = spawnFiredProjectile(state, input, k_spawn_tick);
    ASSERT_EQ(projectileBody(fired), weapon::ProjectileType::k_rail_slug);

    Vec3<Length> const aim_target{input.controls.aim_target->x, input.controls.aim_target->y,
                                  input.controls.aim_target->z};
    Vec3<Length> const expected_muzzle = documentedMuzzle(state, input);

    EXPECT_NEAR(static_cast<double>(toMillimeters(fired.live.position.x)),
                expected_muzzle.x.numerical_value_in(mm), 1.0)
        << "suit=" << static_cast<int>(suit_type) << " pitch_deg=" << pitch_deg;
    EXPECT_NEAR(static_cast<double>(toMillimeters(fired.live.position.y)),
                expected_muzzle.y.numerical_value_in(mm), 1.0)
        << "suit=" << static_cast<int>(suit_type) << " pitch_deg=" << pitch_deg;
    EXPECT_NEAR(static_cast<double>(toMillimeters(fired.live.position.z)),
                expected_muzzle.z.numerical_value_in(mm), 1.0)
        << "suit=" << static_cast<int>(suit_type) << " pitch_deg=" << pitch_deg;

    Vec3<double> const expected_dir = normalized(aim_target - expected_muzzle);
    Vec3<double> const launch_dir =
        normalized(Vec3<Speed>{fired.live.velocity} - Vec3<Speed>{state.live.body.velocity});
    EXPECT_NEAR(launch_dir.x, expected_dir.x, 1e-3)
        << "suit=" << static_cast<int>(suit_type) << " pitch_deg=" << pitch_deg;
    EXPECT_NEAR(launch_dir.y, expected_dir.y, 1e-3)
        << "suit=" << static_cast<int>(suit_type) << " pitch_deg=" << pitch_deg;
    EXPECT_NEAR(launch_dir.z, expected_dir.z, 1e-3)
        << "suit=" << static_cast<int>(suit_type) << " pitch_deg=" << pitch_deg;
}

TEST(SpawnFiredProjectileTest,
     RailgunMuzzleAndLaunchDirectionMatchTheDocumentedFormulaForLevelAndFortyDegreeAims) {
    for (double pitch_deg : {-40.0, 0.0, 40.0}) {
        expectRailgunMuzzleAndDirectionForPitch(suit::SuitType::k_light, pitch_deg);
        expectRailgunMuzzleAndDirectionForPitch(suit::SuitType::k_medium, pitch_deg);
        expectRailgunMuzzleAndDirectionForPitch(suit::SuitType::k_heavy, pitch_deg);
    }
}

// Doc contract: a shotgun's pellets all leave the SAME muzzle of one shot -- pellet_index only
// rotates the LAUNCH VELOCITY (see PelletIndexRotatesTheAim... above), never the spawn position;
// every pellet's spawn point equals muzzlePoint(author, aim, spawn count), the same value
// regardless of pellet_index.
TEST(SpawnFiredProjectileTest, ShotgunPelletsAllSpawnAtTheSharedMuzzle) {
    suit::SuitType const suit = suit::SuitType::k_light;
    PlayerState state = freshAgent();
    state.live.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 5000 * mm};
    state.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_1)] =
        weapon::WeaponType::k_shotgun;
    state.live.slots.current = static_cast<std::uint8_t>(InventorySlot::k_weapon_1);

    PlayerInputState input;
    input.controls.aim_target = Vec3Point<ExactLength>{500'000 * mm, 0 * mm, 5000 * mm};

    Vec3<Length> const expected_muzzle = documentedMuzzle(state, input);

    std::uint8_t const pellets = weapon::describe(weapon::WeaponType::k_shotgun).firing.pellets;
    ASSERT_EQ(pellets, k_shotgun_pattern.size());
    for (std::size_t pellet_index = 0; pellet_index < pellets; ++pellet_index) {
        ProjectileState const pellet =
            spawnFiredProjectile(state, input, k_spawn_tick, pellet_index);

        EXPECT_NEAR(static_cast<double>(toMillimeters(pellet.live.position.x)),
                    expected_muzzle.x.numerical_value_in(mm), 1.0)
            << "pellet " << pellet_index;
        EXPECT_NEAR(static_cast<double>(toMillimeters(pellet.live.position.y)),
                    expected_muzzle.y.numerical_value_in(mm), 1.0)
            << "pellet " << pellet_index;
        EXPECT_NEAR(static_cast<double>(toMillimeters(pellet.live.position.z)),
                    expected_muzzle.z.numerical_value_in(mm), 1.0)
            << "pellet " << pellet_index;
    }
}

// spawnFiredProjectile is a pure function of (state, input, suit, constraint, pellet_index): the
// same arguments must reproduce the identical spawn position every call -- the property replay/
// rollback netcode depends on (see replay_test.cc's own determinism tests at the stepWorld level).
TEST(SpawnFiredProjectileTest, SpawnPositionIsDeterministicAcrossRepeatedCalls) {
    PlayerState state = freshAgent();
    state.live.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 5000 * mm};
    state.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_2)] =
        weapon::WeaponType::k_disc_launcher_s;
    state.live.slots.current = static_cast<std::uint8_t>(InventorySlot::k_weapon_2);

    PlayerInputState input;
    input.controls.aim_target = Vec3Point<ExactLength>{10'000 * mm, 3'000 * mm, 6'000 * mm};

    ProjectileState const a = spawnFiredProjectile(state, input, k_spawn_tick);
    ProjectileState const b = spawnFiredProjectile(state, input, k_spawn_tick);

    EXPECT_EQ(toMillimeters(a.live.position.x), toMillimeters(b.live.position.x));
    EXPECT_EQ(toMillimeters(a.live.position.y), toMillimeters(b.live.position.y));
    EXPECT_EQ(toMillimeters(a.live.position.z), toMillimeters(b.live.position.z));
}

// ---------------------------------------------------------------------------
// spawnFiredProjectile/spawnThrownProjectile: the launch ray actually passes through aim_target
// (bug fix; doc contract: "the LAUNCH
// direction is then re-derived as normalize(aim_target - spawn_position) ... so the shot's
// trajectory actually passes through the crosshair target"). Checked geometrically -- the closest
// distance from aim_target to the infinite ray leaving the spawn point along the projectile's own
// launch direction -- rather than by reproducing the muzzle/throw-origin formula, so it holds even
// if those formulas' own offsets are retuned.
// ---------------------------------------------------------------------------

Vec3<Length> asVec3Length(Vec3Point<ExactLength> const& p) { return Vec3<Length>{p.x, p.y, p.z}; }

// Closest distance from `target` to the infinite ray `spawn + t * direction` (`direction` a unit
// vector).
Length distanceFromRayToPoint(Vec3<Length> const& spawn, Vec3<double> const& direction,
                              Vec3<Length> const& target) {
    Vec3<Length> const to_target = target - spawn;
    Length const t = dot(direction, to_target);
    Vec3<Length> const closest = spawn + direction * t;
    return magnitude(target - closest);
}

// The launch direction alone: every test below fires from a stationary agent
// (state.live.body.velocity left at its zero default), so a fired/thrown projectile's own velocity
// IS the launch velocity with nothing inherited on top of it, and comparing it directly against
// aim_target is meaningful.
Vec3<double> launchDirectionOf(ProjectileState const& p) {
    return normalized(Vec3<Speed>{p.live.velocity});
}

// An aim point `forward_mm` ahead and `down_mm` below `suit`'s own eye height, from a firer
// standing at the world origin -- per-suit since eye height varies by suit (weapon_pose.hpp's
// eyeHeightMm).
Vec3Point<ExactLength> aimAheadAndBelowEye(suit::SuitType suit, double forward_mm, double down_mm) {
    auto const z_mm = static_cast<Millimeters>(std::llround(asMm(eyeHeightMm(suit)) - down_mm));
    return Vec3Point<ExactLength>{static_cast<Millimeters>(std::llround(forward_mm)) * mm, 0 * mm,
                                  z_mm * mm};
}

void expectFiredRayPassesThroughAimTarget(suit::SuitType suit, weapon::WeaponType weapon,
                                          InventorySlot slot,
                                          Vec3Point<ExactLength> const& aim_target) {
    PlayerState state = freshAgent();
    state.spawn.suit_type = suit;
    state.live.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    state.spawn.loadout.weapons[static_cast<std::size_t>(slot)] = weapon;
    state.live.slots.current = static_cast<std::uint8_t>(slot);

    PlayerInputState input;
    input.controls.aim_target = aim_target;

    ProjectileState const fired = spawnFiredProjectile(state, input, k_spawn_tick);

    Length const distance = distanceFromRayToPoint(
        asVec3Length(fired.live.position), launchDirectionOf(fired), asVec3Length(aim_target));
    EXPECT_LE(distance, 1.0 * mm) << suit::displayName(suit) << " / "
                                  << weapon::describe(weapon).display_name;
}

void expectThrownRayPassesThroughAimTarget(suit::SuitType suit,
                                           Vec3Point<ExactLength> const& aim_target) {
    PlayerState state = freshAgent();
    state.spawn.suit_type = suit;
    state.live.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    state.live.arm.item = ArmItem::k_grenade;

    PlayerInputState input;
    input.controls.aim_target = aim_target;

    ProjectileState const thrown = spawnThrownProjectile(state, input, k_spawn_tick);

    Length const distance = distanceFromRayToPoint(
        asVec3Length(thrown.live.position), launchDirectionOf(thrown), asVec3Length(aim_target));
    EXPECT_LE(distance, 1.0 * mm) << suit::displayName(suit) << " / thrown";
}

// Hand (a sidearm, held by the side-arm hold), shoulder (the mortar, the only weapon whose own
// catalogue row is weapon::WeaponCategoryType::k_large, held by the large carrier's hold at a
// DIFFERENT position than the hand's), and a throw (weapon_pose.hpp's
// throwOrigin, no held box at all) -- the three distinct spawn origins
// spawnFiredProjectile/spawnThrownProjectile's doc comment names.
void expectRayPassesThroughAimTargetForHandShoulderAndThrow(
    suit::SuitType suit, Vec3Point<ExactLength> const& aim_target) {
    expectFiredRayPassesThroughAimTarget(suit, weapon::WeaponType::k_pistol,
                                         InventorySlot::k_weapon_1, aim_target);
    expectFiredRayPassesThroughAimTarget(suit, weapon::WeaponType::k_mortar,
                                         InventorySlot::k_weapon_4, aim_target);
    expectThrownRayPassesThroughAimTarget(suit, aim_target);
}

TEST(SpawnProjectileAimTest, LaunchRayPassesThroughAnAimPointTwentyMetersAheadAtEyeHeight) {
    expectRayPassesThroughAimTargetForHandShoulderAndThrow(
        suit::SuitType::k_light, aimAheadAndBelowEye(suit::SuitType::k_light, 20'000.0, 0.0));
    expectRayPassesThroughAimTargetForHandShoulderAndThrow(
        suit::SuitType::k_medium, aimAheadAndBelowEye(suit::SuitType::k_medium, 20'000.0, 0.0));
    expectRayPassesThroughAimTargetForHandShoulderAndThrow(
        suit::SuitType::k_heavy, aimAheadAndBelowEye(suit::SuitType::k_heavy, 20'000.0, 0.0));
}

TEST(SpawnProjectileAimTest, LaunchRayPassesThroughAnAimPointTwentyMetersAheadAndFiveMetersBelow) {
    expectRayPassesThroughAimTargetForHandShoulderAndThrow(
        suit::SuitType::k_light, aimAheadAndBelowEye(suit::SuitType::k_light, 20'000.0, 5'000.0));
    expectRayPassesThroughAimTargetForHandShoulderAndThrow(
        suit::SuitType::k_medium, aimAheadAndBelowEye(suit::SuitType::k_medium, 20'000.0, 5'000.0));
    expectRayPassesThroughAimTargetForHandShoulderAndThrow(
        suit::SuitType::k_heavy, aimAheadAndBelowEye(suit::SuitType::k_heavy, 20'000.0, 5'000.0));
}

// The shotgun's centre pellet (pellet_index 0, k_shotgun_pattern's unrotated {0,0} row) has the
// exact same ray-through-aim_target property pinned above for every other weapon; the off-centre
// pellets are then a small rotation AWAY from that SAME corrected direction (spawnFiredProjectile's
// own doc comment: "rotates the corrected launch direction"), not a
// capsule-center-relative one. Uses a deliberately CLOSE aim point: at 20m the two directions
// nearly coincide (the muzzle offset is negligible next to the distance), so only a close target
// makes "which direction do the pellets actually rotate about" decisive.
TEST(SpawnFiredProjectileTest, ShotgunCentrePelletHitsAimTargetOffCentrePelletsRotateAboutIt) {
    suit::SuitType const suit = suit::SuitType::k_light;
    PlayerState state = freshAgent();
    state.live.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    state.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_1)] =
        weapon::WeaponType::k_shotgun;
    state.live.slots.current = static_cast<std::uint8_t>(InventorySlot::k_weapon_1);

    PlayerInputState input;
    input.controls.aim_target = Vec3Point<ExactLength>{2'000 * mm, 0 * mm, 0 * mm};

    Vec3<Length> const capsule_center = capsuleCenterOf(state, suit::describe(suit).height);
    Vec3<Length> const aim_target = asVec3Length(*input.controls.aim_target);
    Vec3<double> const naive_dir = normalized(aim_target - capsule_center);

    ProjectileState const centre =
        spawnFiredProjectile(state, input, k_spawn_tick, /*pellet_index=*/0);
    Vec3<double> const corrected_dir = launchDirectionOf(centre);

    double const naive_vs_corrected_degrees =
        std::acos(std::clamp(dot(naive_dir, corrected_dir), -1.0, 1.0)) * 180.0 / std::numbers::pi;
    ASSERT_GT(naive_vs_corrected_degrees, 10.0)
        << "test setup: corrected and naive directions must genuinely diverge for this aim point";

    EXPECT_LE(distanceFromRayToPoint(asVec3Length(centre.live.position), corrected_dir, aim_target),
              1.0 * mm);

    for (std::size_t pellet_index = 1;
         pellet_index < weapon::describe(weapon::WeaponType::k_shotgun).firing.pellets;
         ++pellet_index) {
        ProjectileState const pellet =
            spawnFiredProjectile(state, input, k_spawn_tick, pellet_index);
        Vec3<double> const pellet_dir = launchDirectionOf(pellet);
        double const angle_from_corrected_degrees =
            std::acos(std::clamp(dot(pellet_dir, corrected_dir), -1.0, 1.0)) * 180.0 /
            std::numbers::pi;
        double const angle_from_naive_degrees =
            std::acos(std::clamp(dot(pellet_dir, naive_dir), -1.0, 1.0)) * 180.0 / std::numbers::pi;
        EXPECT_LT(angle_from_corrected_degrees, 10.0)
            << "pellet " << pellet_index
            << " strayed more than 10 degrees from the corrected centre";
        EXPECT_LT(angle_from_corrected_degrees, angle_from_naive_degrees)
            << "pellet " << pellet_index
            << " sits closer to the naive (capsule-center) direction than to the corrected one -- "
               "rotating about the wrong axis";
    }
}

// ---------------------------------------------------------------------------
// spawnFiredProjectile/spawnFromBasis: the documented degenerate-aim fallback -- the round flies
// along the aim frame when the aim point is not ahead of the spawn point along that frame, or
// within k_degenerate_aim_from_spawn_mm of it (roundDirection). A fired round's aim point 100 mm
// ahead of the eye lies behind every hand/shoulder muzzle (each sits several hundred mm ahead of
// the eye along the frame), verified by a sanity ASSERT. A thrown round's origin sits behind the
// eye along the frame, so an aim point is never behind it; its fallback is pinned through
// spawnFromBasis with a basis whose aim point is its own origin.
// ---------------------------------------------------------------------------

void expectFiredFallsBackWhenAimTargetIsBehindTheMuzzle(suit::SuitType suit,
                                                        weapon::WeaponType weapon,
                                                        InventorySlot slot) {
    PlayerState state = freshAgent();
    state.spawn.suit_type = suit;
    state.live.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    state.spawn.loadout.weapons[static_cast<std::size_t>(slot)] = weapon;
    state.live.slots.current = static_cast<std::uint8_t>(slot);

    PlayerInputState input;
    input.controls.aim_target = Vec3Point<ExactLength>{
        100 * mm, 0 * mm,
        static_cast<Millimeters>(std::llround(eyePoint(state).z.numerical_value_in(mm))) * mm};

    WeaponAim const aim = documentedAim(state, input);
    Vec3<Length> const spawn_position = documentedMuzzle(state, input);
    ASSERT_LT(dot(aim.frame, asVec3Length(*input.controls.aim_target) - spawn_position), 0.0 * mm)
        << "test setup: aim_target must genuinely be behind the muzzle";

    ProjectileState const fired = spawnFiredProjectile(state, input, k_spawn_tick);
    Vec3<double> const launch_dir = launchDirectionOf(fired);

    EXPECT_NEAR(launch_dir.x, aim.frame.x, 1e-6);
    EXPECT_NEAR(launch_dir.y, aim.frame.y, 1e-6);
    EXPECT_NEAR(launch_dir.z, aim.frame.z, 1e-6);
}

void expectThrownFallsBackWhenAimTargetIsOnTheThrowOrigin(suit::SuitType suit) {
    PlayerState state = freshAgent();
    state.spawn.suit_type = suit;
    state.live.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    state.live.arm.item = ArmItem::k_grenade;
    state.live.look.view_yaw = yawToQuantum(0.3);
    state.live.look.view_pitch = pitchToQuantum(0.2);

    AgentAction action;
    action.kind = ActionKind::k_arm_throw;
    action.tick = k_spawn_tick;
    action.basis = throwLaunchBasis(state, Vec3Point<ExactLength>{20'000 * mm, 0 * mm, 0 * mm});
    action.basis.aim_target = action.basis.origin;

    WeaponAim const aim = weaponAim(
        state, toLength(action.basis.aim_target),
        aimDirFromYawPitch(yawFromQuantum(action.basis.yaw), pitchFromQuantum(action.basis.pitch)));
    ProjectileState const thrown = spawnFromBasis(state, action, 0);
    Vec3<double> const launch_dir = launchDirectionOf(thrown);

    EXPECT_NEAR(launch_dir.x, aim.frame.x, 1e-4);
    EXPECT_NEAR(launch_dir.y, aim.frame.y, 1e-4);
    EXPECT_NEAR(launch_dir.z, aim.frame.z, 1e-4);
}

TEST(SpawnFiredProjectileTest, FallsBackToTheAimFrameWhenAimTargetIsBehindTheMuzzle) {
    expectFiredFallsBackWhenAimTargetIsBehindTheMuzzle(
        suit::SuitType::k_light, weapon::WeaponType::k_pistol, InventorySlot::k_weapon_1);
    expectFiredFallsBackWhenAimTargetIsBehindTheMuzzle(
        suit::SuitType::k_medium, weapon::WeaponType::k_pistol, InventorySlot::k_weapon_1);
    expectFiredFallsBackWhenAimTargetIsBehindTheMuzzle(
        suit::SuitType::k_heavy, weapon::WeaponType::k_pistol, InventorySlot::k_weapon_1);
    expectFiredFallsBackWhenAimTargetIsBehindTheMuzzle(
        suit::SuitType::k_heavy, weapon::WeaponType::k_mortar, InventorySlot::k_weapon_4);
}

TEST(SpawnFromBasisTest, AThrowWhoseAimPointIsItsOwnOriginFliesAlongTheAimFrame) {
    expectThrownFallsBackWhenAimTargetIsOnTheThrowOrigin(suit::SuitType::k_light);
    expectThrownFallsBackWhenAimTargetIsOnTheThrowOrigin(suit::SuitType::k_medium);
    expectThrownFallsBackWhenAimTargetIsOnTheThrowOrigin(suit::SuitType::k_heavy);
}

TEST(StepProjectileTest, LateralKickBlastsARestingBallOffABoxTop) {
    GameMap map = makeFlatGroundMap();
    // Box top at z=2000, footprint x in [-2000, 2000].
    map.structures.push_back(wallBox(0, 0, 1000, 2000, 2000, 1000));
    double const radius_mm = asMm(TestBall{}.collisionVolume().radius_mm);

    // Drop a ball onto the top and let it settle to a resting contact (the
    // hit_t == 0 state a snap-back would freeze in place).
    ProjectileState state;
    state.live.position = Vec3Point<ExactLength>{
        0 * mm, 0 * mm, static_cast<Millimeters>(std::llround(2000.0 + radius_mm + 200.0)) * mm};
    for (int i = 0; i < 80; ++i) state = stepProjectile(state, map, tickFromNanos(0));
    double const z_settled = static_cast<double>(state.live.position.z.numerical_value_in(mm));
    ASSERT_GT(z_settled, 2000.0 + radius_mm - 50.0);   // on the top, not sunk through
    ASSERT_LT(z_settled, 2000.0 + radius_mm + 150.0);  // and not flying away (high-restitution
                                                       // micro-bounce, as on flat ground)

    // An explosion-like lateral kick: the resting contact must not freeze it --
    // it slides across the top and off the +x edge.
    state.live.velocity.x = 20'000 * (mm / s);
    for (int i = 0; i < 60; ++i) state = stepProjectile(state, map, tickFromNanos(0));
    EXPECT_GT(static_cast<double>(state.live.position.x.numerical_value_in(mm)),
              2000.0);  // left the box footprint
}

// ---------------------------------------------------------------------------
// stepProjectile's per-chassis behavior for
// kind == k_grenade -- impact/sticky/mine, alongside the existing bouncy
// coverage above.
// ---------------------------------------------------------------------------

// --- impact: explodes on its first surface contact, never bounces -- unlike
// bouncy, this holds even well before any bounce-window-style grace. ---

TEST(StepProjectileChassisTest, ImpactExplodesOnFirstGroundContactRegardlessOfHowSoonAfterSpawn) {
    GameMap const map = makeFlatGroundMap();
    ProjectileState state;
    state.spawn.weapon = weapon::WeaponType::k_grenade_impact_explosive;
    state.spawn.spawn_timestamp = tickFromNanos(0);
    state.live.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 100 * mm};
    state.live.velocity = Vec3<ExactSpeed>{0 * mm / s, 0 * mm / s, -50'000 * mm / s};

    // Shortly after spawn -- a bouncy grenade would still be safely inside
    // its own bounce window here (see GrenadeBouncesNormallyBeforeBounceWindowElapses
    // above), but impact never bounces at all.
    ProjectileState const next = stepProjectile(state, map, tickFromNanos(10'000'000));

    EXPECT_TRUE(next.live.should_despawn);
    EXPECT_LE(next.live.velocity.z, 0 * mm / s);  // not bounced back up
    // The despawn position is where it made contact, not some other point.
    EXPECT_LT(static_cast<double>(next.live.position.z.numerical_value_in(mm)), 100.0);
}

TEST(StepProjectileChassisTest, ImpactHardFuseFiresAtFiveSecondsMidAirWithNoImpact) {
    GameMap const map = makeFlatGroundMap();
    ProjectileState state;
    state.spawn.weapon = weapon::WeaponType::k_grenade_impact_explosive;
    state.spawn.spawn_timestamp = tickFromNanos(0);
    state.live.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 50'000 * mm};
    state.live.velocity = Vec3<ExactSpeed>{1000 * mm / s, 0 * mm / s, 0 * mm / s};

    ProjectileState const before = stepProjectile(state, map, tickFromNanos(4'900'000'000));
    EXPECT_FALSE(before.live.should_despawn);

    ProjectileState const after = stepProjectile(state, map, tickFromNanos(5'000'000'000));
    EXPECT_TRUE(after.live.should_despawn);
}

// --- sticky: sticks on first surface contact (motion -> k_stuck, velocity
// zeroed, fuse armed), then explodes 2s later. ---

TEST(StepProjectileChassisTest, StickySticksOnFirstContactZeroingVelocityAndArmingTheFuse) {
    GameMap const map = makeFlatGroundMap();
    ProjectileState state;
    state.spawn.weapon = weapon::WeaponType::k_grenade_sticky_explosive;
    state.spawn.spawn_timestamp = tickFromNanos(0);
    state.live.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 100 * mm};
    state.live.velocity = Vec3<ExactSpeed>{0 * mm / s, 0 * mm / s, -50'000 * mm / s};

    ProjectileState const next = stepProjectile(state, map, tickFromNanos(10'000'000));

    EXPECT_FALSE(next.live.should_despawn);
    EXPECT_EQ(next.live.motion, ProjectileMotion::k_stuck);
    EXPECT_EQ(next.live.velocity.x, 0 * mm / s);
    EXPECT_EQ(next.live.velocity.y, 0 * mm / s);
    EXPECT_EQ(next.live.velocity.z, 0 * mm / s);
    EXPECT_EQ(next.live.armed_remaining_ns,
              extension<weapon::Fuse>(state.spawn.weapon)->fuse_after_impact);
}

TEST(StepProjectileChassisTest, StickyExplodesTwoSecondsAfterStickingWhileStayingPutInBetween) {
    GameMap const map = makeFlatGroundMap();
    ProjectileState state;
    state.spawn.weapon = weapon::WeaponType::k_grenade_sticky_explosive;
    state.live.motion = ProjectileMotion::k_stuck;
    state.spawn.spawn_timestamp = tickFromNanos(0);
    state.live.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 70 * mm};
    state.live.armed_remaining_ns = extension<weapon::Fuse>(state.spawn.weapon)->fuse_after_impact;

    std::int64_t const ticks_to_fuse =
        extension<weapon::Fuse>(state.spawn.weapon)->fuse_after_impact.numerical_value_in(ns) /
        k_physics_tick_ns;
    for (std::int64_t t = 0; t < ticks_to_fuse - 1; ++t) {
        state = stepProjectile(state, map, tickFromNanos(0));
        EXPECT_FALSE(state.live.should_despawn) << "tick " << t;
        EXPECT_EQ(toMillimeters(state.live.position.z), 70)
            << "tick " << t;  // stayed put while stuck
    }
    state = stepProjectile(state, map, tickFromNanos(0));
    EXPECT_TRUE(state.live.should_despawn);
}

// --- mine: no gravity while k_free, decelerates under its k_mine body's
// heavy drag, settles to a stationary hover once its speed drops below
// k_mine_settle_speed_mm_s or k_mine_settle_max_ns elapses (whichever first), stays put with no
// gravity once hovering, and has no lifetime of its own. ---
//
// The speed/backstop rule above applies (a mine has no settle timer or lifetime of its own) and
// the mine chassis bounces off terrain while still k_free.

TEST(StepProjectileChassisTest,
     MineHasNoGravityDeceleratesMonotonicallyAndSettlesBelowTheSpeedThresholdWithinTwoSeconds) {
    GameMap const map = makeFlatGroundMap();
    ProjectileState state;
    state.spawn.weapon = weapon::WeaponType::k_mine_explosive;
    state.spawn.spawn_timestamp = tickFromNanos(0);
    state.live.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 50'000 * mm};  // high in the air
    // The arm throw's own launch speed (41.7 m/s), level (zero pitch).
    state.live.velocity = Vec3<ExactSpeed>{41'700 * mm / s, 0 * mm / s, 0 * mm / s};

    double prev_speed_mm_s = 41'700.0;
    bool settled = false;
    for (std::int64_t t = 1; t <= 200 && !settled; ++t) {  // up to 2s
        TickPoint const now = tickFromNanos(t * k_physics_tick_ns);
        state = stepProjectile(state, map, now);
        EXPECT_NEAR(static_cast<double>(toMillimeters(state.live.position.z)), 50'000.0, 10.0)
            << "tick " << t;  // no gravity: z barely moves
        if (state.live.motion == ProjectileMotion::k_hover) {
            settled = true;
            EXPECT_EQ(state.live.velocity.x, 0 * mm / s);
            EXPECT_EQ(state.live.velocity.y, 0 * mm / s);
            EXPECT_EQ(state.live.velocity.z, 0 * mm / s);
            EXPECT_FALSE(state.live.should_despawn);
            continue;
        }
        double const speed_mm_s = std::sqrt(
            std::pow(static_cast<double>(state.live.velocity.x.numerical_value_in(mm / s)), 2.0) +
            std::pow(static_cast<double>(state.live.velocity.y.numerical_value_in(mm / s)), 2.0) +
            std::pow(static_cast<double>(state.live.velocity.z.numerical_value_in(mm / s)), 2.0));
        EXPECT_LE(speed_mm_s, prev_speed_mm_s) << "tick " << t;
        prev_speed_mm_s = speed_mm_s;
    }
    EXPECT_TRUE(settled) << "must have settled below the speed threshold within 2s of a 41.7 m/s "
                            "throw";
}

TEST(StepProjectileChassisTest, MineSettlesAtTheBackstopEvenWhenStillFasterThanTheSpeedThreshold) {
    GameMap const map = makeFlatGroundMap();
    ProjectileState state;
    state.spawn.weapon = weapon::WeaponType::k_mine_explosive;
    state.spawn.spawn_timestamp = tickFromNanos(0);
    state.live.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 50'000 * mm};
    // Set directly (not decayed from a real throw's own history) so it is still comfortably above
    // k_mine_settle_speed_mm_s (1000mm/s) after just one tick's drag -- isolating the backstop
    // clause of the "speed OR backstop" settle rule from the speed clause the previous test
    // already covers. At today's k_mine body drag a real throw's own decay always crosses the
    // speed threshold well before k_mine_settle_max_ns elapses (see that constant's own doc
    // comment), so this exact combination cannot arise from an ordinary throw.
    state.live.velocity = Vec3<ExactSpeed>{5'000 * mm / s, 0 * mm / s, 0 * mm / s};

    ProjectileState const before = stepProjectile(
        state, map, tickFromNanos(toNanos(k_mine_settle_max_ns) - k_physics_tick_ns));
    EXPECT_EQ(before.live.motion, ProjectileMotion::k_free);

    ProjectileState const after =
        stepProjectile(state, map, tickFromNanos(toNanos(k_mine_settle_max_ns)));
    EXPECT_EQ(after.live.motion, ProjectileMotion::k_hover);
    EXPECT_FALSE(after.live.should_despawn);
}

TEST(StepProjectileChassisTest, MineBouncesOffAWallWhileStillFlyingInsteadOfDespawning) {
    GameMap map = makeFlatGroundMap();
    map.structures.push_back(wallBox(60'500, 0, 50'000, 500, 2000, 2000));
    ProjectileState state;
    state.spawn.weapon = weapon::WeaponType::k_mine_explosive;
    state.spawn.spawn_timestamp = tickFromNanos(0);
    // Flying straight at a wall face at x=60000mm: one tick crosses it.
    state.live.position = Vec3Point<ExactLength>{59'700 * mm, 0 * mm, 50'000 * mm};
    state.live.velocity = Vec3<ExactSpeed>{41'700 * mm / s, 0 * mm / s, 0 * mm / s};

    ProjectileState const next = stepProjectile(state, map, tickFromNanos(k_physics_tick_ns));
    EXPECT_FALSE(next.live.should_despawn);
    EXPECT_EQ(next.live.motion, ProjectileMotion::k_free);
    EXPECT_LT(next.live.velocity.x, 0 * mm / s);  // reflected back inward, not silently despawned
}

TEST(StepProjectileChassisTest,
     MineStaysPutOnceHoveringNoGravityDriftOverManyTicksAndNeverExpires) {
    GameMap const map = makeFlatGroundMap();
    ProjectileState state;
    state.spawn.weapon = weapon::WeaponType::k_mine_explosive;
    state.live.motion = ProjectileMotion::k_hover;
    state.spawn.spawn_timestamp = tickFromNanos(0);
    state.live.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 50'000 * mm};

    // Far past any fixed hover lifetime the whole time -- a settled
    // mine has no lifetime of its own.
    TickPoint const now = tickFromNanos(600'000'000'000);
    for (int t = 0; t < 100; ++t) {
        state = stepProjectile(state, map, now);
        EXPECT_FALSE(state.live.should_despawn) << "tick " << t;
        EXPECT_EQ(toMillimeters(state.live.position.z), 50'000) << "tick " << t;
        EXPECT_EQ(state.live.velocity.z, 0 * mm / s) << "tick " << t;
    }
}

// A settled (k_hover) mine does not detonate via resolveProjectileCollisions proximity --
// stepWorld converts a k_hover mine into a
// DeployableKind::k_mine deployable (physics/deployable_step.hpp's mineFromProjectile) before
// resolveProjectileCollisions ever runs that tick, so no k_hover projectile reaches this
// function in practice; the mine's actual arm/detonate rule lives in stepMine instead.

// The owner grace (k_owner_collision_grace) applies to a grenade's AGENT
// CONTACT regardless of chassis: an impact grenade (which, per its own doc
// comment, explodes on "any surface or agent contact") overlapping its own
// owner's capsule within the grace window passes through -- mirroring the
// existing disc regression (FreshlyFiredProjectileDoesNotDetonateOnItsOwnerWithinGrace)
// above, just for a different kind/chassis -- but the identical overlap
// detonates it once that window has elapsed.
TEST(ResolveProjectileCollisionsChassisTest, ImpactChassisOwnerGraceLiftsAfterTheGraceWindow) {
    suit::SuitType const suit = suit::SuitType::k_light;
    GrenadeProjectile const grenade;
    auto const make_grenade = [&] {
        ProjectileState p;
        p.spawn.weapon = weapon::WeaponType::k_grenade_impact_explosive;
        p.spawn.owner = 0;  // the same id as the agent below -- its own owner
        p.spawn.spawn_timestamp = tickFromNanos(0);
        p.live.position = Vec3Point<ExactLength>{
            static_cast<Millimeters>(
                asMm(suit::describe(suit).radius + grenade.collisionVolume().radius_mm) - 10.0) *
                mm,
            0 * mm, static_cast<Millimeters>(asMm(suit::describe(suit).height) / 2.0) * mm};
        p.live.prev_position = p.live.position;
        return p;
    };

    PlayerState ego = freshAgent();
    ego.spawn.agent_id = 0;
    ego.live.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};

    std::vector<ProjectileState> within = {make_grenade()};
    resolveEgoCollisions(ego, tickFromNanos(10'000'000), within);
    EXPECT_FALSE(within[0].live.should_despawn);

    std::vector<ProjectileState> past = {make_grenade()};
    resolveEgoCollisions(ego, tickFromNanos(200'000'000), past);
    EXPECT_TRUE(past[0].live.should_despawn);
}

// ---------------------------------------------------------------------------
// Direct-hit damage comes from weapon::WeaponDescription::Firing::hit_impulse (see
// ProjectileSpawn::weapon's own doc comment).
// ---------------------------------------------------------------------------

// These two do not pin a literal (not
// the documented contract) -- instead each asserts the relation
// the design needs: resolveProjectileCollisions's direct-hit damage at the weapon's own muzzle
// speed matches projectileImpactDamage's own formula on the same inputs.
TEST(DirectHitFlatDamageTest, ChainguSRoundAtItsOwnMuzzleSpeedMatchesProjectileImpactDamage) {
    suit::SuitType const suit = suit::SuitType::k_light;
    ChaingunRound const round;
    std::vector<ProjectileState> rounds(1);
    rounds[0].spawn.weapon = weapon::WeaponType::k_chaingun_s;
    rounds[0].spawn.owner = 7;
    rounds[0].live.position = Vec3Point<ExactLength>{
        static_cast<Millimeters>(
            asMm(suit::describe(suit).radius + round.collisionVolume().radius_mm) - 10.0) *
            mm,
        0 * mm, static_cast<Millimeters>(asMm(suit::describe(suit).height) / 2.0) * mm};
    rounds[0].live.prev_position = rounds[0].live.position;
    auto const speed_mm_s = static_cast<std::int64_t>(
        std::llround(launchSpeedMmPerSecond(weapon::WeaponType::k_chaingun_s)));
    rounds[0].live.velocity = Vec3<ExactSpeed>{-speed_mm_s * mm / s, 0 * mm / s, 0 * mm / s};

    std::vector<PlayerState> agents(1, freshAgent());
    agents[0].spawn.agent_id = 2;
    agents[0].live.vitals.shield = 0;
    agents[0].live.vitals.armor = 1'000'000;
    agents[0].live.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    agents[0].live.body.prev_position = agents[0].live.body.position;

    std::int32_t const predicted =
        projectileImpactDamage(rounds[0], Vec3<Speed>{rounds[0].live.velocity});
    resolveProjectileCollisions(&agents, tickFromNanos(200'000'000), &rounds);
    std::int32_t const damage = 1'000'000 - agents[0].live.vitals.armor;
    EXPECT_EQ(damage, predicted - suit::describe(suit).armor_damage_reduction);
}

TEST(DirectHitFlatDamageTest, PistolRoundAtItsOwnMuzzleSpeedMatchesProjectileImpactDamage) {
    suit::SuitType const suit = suit::SuitType::k_light;
    ChaingunRound const round;  // the pistol fires the same physical round kind
    std::vector<ProjectileState> rounds(1);
    rounds[0].spawn.weapon = weapon::WeaponType::k_pistol;
    rounds[0].spawn.owner = 7;
    rounds[0].live.position = Vec3Point<ExactLength>{
        static_cast<Millimeters>(
            asMm(suit::describe(suit).radius + round.collisionVolume().radius_mm) - 10.0) *
            mm,
        0 * mm, static_cast<Millimeters>(asMm(suit::describe(suit).height) / 2.0) * mm};
    rounds[0].live.prev_position = rounds[0].live.position;
    auto const speed_mm_s = static_cast<std::int64_t>(
        std::llround(launchSpeedMmPerSecond(weapon::WeaponType::k_pistol)));
    rounds[0].live.velocity = Vec3<ExactSpeed>{-speed_mm_s * mm / s, 0 * mm / s, 0 * mm / s};

    std::vector<PlayerState> agents(1, freshAgent());
    agents[0].spawn.agent_id = 2;
    agents[0].live.vitals.shield = 0;
    agents[0].live.vitals.armor = 1'000'000;
    agents[0].live.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    agents[0].live.body.prev_position = agents[0].live.body.position;

    std::int32_t const predicted =
        projectileImpactDamage(rounds[0], Vec3<Speed>{rounds[0].live.velocity});
    resolveProjectileCollisions(&agents, tickFromNanos(200'000'000), &rounds);
    std::int32_t const damage = 1'000'000 - agents[0].live.vitals.armor;
    EXPECT_EQ(damage, predicted - suit::describe(suit).armor_damage_reduction);
}

// A direct hit
// on a resting agent at the weapon's own muzzle speed deals penetratingHitpoints of the row's
// hit_impulse (±1 for the whole-mm/s launch speed), never the literal itself.
TEST(DirectHitFlatDamageTest, ShurikenLauncherLDirectHitDealsPenetratingHitpointsOfItsHitImpulse) {
    suit::SuitType const suit = suit::SuitType::k_light;
    double const expected_hitpoints = penetratingHitpoints(
        weapon::describe(weapon::WeaponType::k_shuriken_launcher_l).firing.hit_impulse);
    MilliMeterF64 const shuriken_radius = weapon::describe(weapon::ProjectileType::k_disc).radius;

    std::vector<ProjectileState> rounds(1);
    rounds[0].spawn.weapon = weapon::WeaponType::k_shuriken_launcher_s;
    rounds[0].spawn.weapon = weapon::WeaponType::k_shuriken_launcher_l;
    rounds[0].spawn.owner = 7;
    rounds[0].live.position = Vec3Point<ExactLength>{
        static_cast<Millimeters>(asMm(suit::describe(suit).radius + shuriken_radius) - 10.0) * mm,
        0 * mm, static_cast<Millimeters>(asMm(suit::describe(suit).height) / 2.0) * mm};
    rounds[0].live.prev_position = rounds[0].live.position;
    auto const speed_mm_s = static_cast<std::int64_t>(
        std::llround(launchSpeedMmPerSecond(weapon::WeaponType::k_shuriken_launcher_l)));
    rounds[0].live.velocity = Vec3<ExactSpeed>{-speed_mm_s * mm / s, 0 * mm / s, 0 * mm / s};

    std::vector<PlayerState> agents(1, freshAgent());
    agents[0].spawn.agent_id = 2;
    agents[0].live.vitals.shield = 0;
    agents[0].live.vitals.armor = 1'000'000;
    agents[0].live.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    agents[0].live.body.prev_position = agents[0].live.body.position;

    resolveProjectileCollisions(&agents, tickFromNanos(200'000'000), &rounds);
    std::int32_t const damage = 1'000'000 - agents[0].live.vitals.armor;
    EXPECT_GE(damage, expected_hitpoints - 1.0);
    EXPECT_LE(damage, expected_hitpoints + 1.0);
}

// ---------------------------------------------------------------------------
// spawnFiredProjectile/spawnThrownProjectile set the
// projectile's weapon -- per ProjectileSpawn::weapon's own doc and
// AgentSpawn::arm_weapon's own doc ("what spawnThrownProjectile throws").
// ---------------------------------------------------------------------------

TEST(SpawnFiredProjectileTest, SetsWeaponFieldToTheCurrentlyEquippedWeapon) {
    PlayerState state = freshAgent();
    state.live.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 5000 * mm};
    state.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_2)] =
        weapon::WeaponType::k_chaingun_s;
    state.live.slots.current = static_cast<std::uint8_t>(InventorySlot::k_weapon_2);

    PlayerInputState input;
    input.controls.aim_target = Vec3Point<ExactLength>{10'000 * mm, 0 * mm, 5000 * mm};

    ProjectileState const fired = spawnFiredProjectile(state, input, k_spawn_tick);
    EXPECT_EQ(fired.spawn.weapon, weapon::WeaponType::k_chaingun_s);
}

// spawnFiredProjectile's own doc comment: for a k_launcher_grenade-kind row, the thumper spawns
// k_impact/k_impulse specifically -- unlike every other k_launcher_grenade-kind row (a grenade
// launcher), which spawns k_bouncy/k_impulse (every fired grenade round is kinetic).
TEST(SpawnFiredProjectileTest, ThumperSpawnsImpactKineticChassisAndPayload) {
    PlayerState state = freshAgent();
    state.live.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 5000 * mm};
    state.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_1)] =
        weapon::WeaponType::k_thumper;
    state.live.slots.current = static_cast<std::uint8_t>(InventorySlot::k_weapon_1);

    PlayerInputState input;
    input.controls.aim_target = Vec3Point<ExactLength>{10'000 * mm, 0 * mm, 5000 * mm};

    ProjectileState const fired = spawnFiredProjectile(state, input, k_spawn_tick);
    EXPECT_EQ(projectileBody(fired), weapon::ProjectileType::k_launcher_grenade);
    EXPECT_EQ(fired.spawn.weapon, weapon::WeaponType::k_thumper);
    EXPECT_EQ(projectileBehavior(fired), weapon::ImpactBehavior::k_impact);
    EXPECT_EQ(projectilePayload(fired), weapon::PayloadType::k_impulse);
}

// Every OTHER k_launcher_grenade-kind row (a grenade launcher, S/M/L alike) spawns
// k_bouncy/k_impulse -- never configurable from the loadout screen, unlike the arm's own grenade.
TEST(SpawnFiredProjectileTest, EveryGrenadeLauncherSizeSpawnsBouncyKineticChassisAndPayload) {
    PlayerInputState input;
    input.controls.aim_target = Vec3Point<ExactLength>{10'000 * mm, 0 * mm, 5000 * mm};

    for (weapon::WeaponType const w :
         {weapon::WeaponType::k_grenade_launcher_s, weapon::WeaponType::k_grenade_launcher_m,
          weapon::WeaponType::k_grenade_launcher_l}) {
        PlayerState state = freshAgent();
        state.live.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 5000 * mm};
        state.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_2)] = w;
        state.live.slots.current = static_cast<std::uint8_t>(InventorySlot::k_weapon_2);

        ProjectileState const fired = spawnFiredProjectile(state, input, k_spawn_tick);
        EXPECT_EQ(projectileBody(fired), weapon::ProjectileType::k_launcher_grenade)
            << weapon::describe(w).display_name;
        EXPECT_EQ(fired.spawn.weapon, w) << weapon::describe(w).display_name;
        EXPECT_EQ(projectileBehavior(fired), weapon::ImpactBehavior::k_bouncy)
            << weapon::describe(w).display_name;
        EXPECT_EQ(projectilePayload(fired), weapon::PayloadType::k_impulse)
            << weapon::describe(w).display_name;
    }
}

TEST(SpawnThrownProjectileTest, SetsWeaponFieldToArmThrow) {
    PlayerState state = freshAgent();
    state.live.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 5000 * mm};
    state.live.arm.item = ArmItem::k_grenade;

    PlayerInputState input;
    input.controls.aim_target = Vec3Point<ExactLength>{10'000 * mm, 0 * mm, 5000 * mm};

    ProjectileState const thrown = spawnThrownProjectile(state, input, k_spawn_tick);
    EXPECT_EQ(thrown.spawn.weapon, weapon::k_default_arm_throw);
}

TEST(SpawnThrownProjectileTest, InheritsChassisAndPayloadFromTheThrowersOwnArmWeapon) {
    PlayerState state = freshAgent();
    state.live.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 5000 * mm};
    state.live.arm.item = ArmItem::k_grenade;
    state.spawn.arm_weapon =
        weapon::armThrowWeapon(weapon::ImpactBehavior::k_hover, weapon::PayloadType::k_impulse);

    PlayerInputState input;
    input.controls.aim_target = Vec3Point<ExactLength>{10'000 * mm, 0 * mm, 5000 * mm};

    ProjectileState const thrown = spawnThrownProjectile(state, input, k_spawn_tick);

    EXPECT_EQ(projectileBehavior(thrown), weapon::ImpactBehavior::k_hover);
    EXPECT_EQ(projectilePayload(thrown), weapon::PayloadType::k_impulse);
}

TEST(SpawnThrownProjectileTest, ExplosivePayloadThrowsTheArmsExplosiveWeapon) {
    PlayerState state = freshAgent();
    state.live.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 5000 * mm};
    state.live.arm.item = ArmItem::k_grenade;
    state.spawn.arm_weapon =
        weapon::armThrowWeapon(weapon::ImpactBehavior::k_impact, weapon::PayloadType::k_explosive);

    PlayerInputState input;
    input.controls.aim_target = Vec3Point<ExactLength>{10'000 * mm, 0 * mm, 5000 * mm};

    ProjectileState const thrown = spawnThrownProjectile(state, input, k_spawn_tick);

    EXPECT_EQ(projectileBehavior(thrown), weapon::ImpactBehavior::k_impact);
    EXPECT_EQ(projectilePayload(thrown), weapon::PayloadType::k_explosive);
}

// ---------------------------------------------------------------------------
// stepProjectile: a ground/ceiling crossing on a genuinely sloped face lands on the segment's true
// crossing point, not the tick's raw end x/y with only z clamped (bug fix; doc
// contract: stepProjectile's own \detail on
// findGroundCrossing/the bisection). resolveProjectileCollisions: a projectile that already
// despawned via that same ground hit still runs the direct-hit sweep against its ACTUAL
// prev_position -> position segment.
// ---------------------------------------------------------------------------

// A disc fired down and across the shallow ramp must end the impact tick at the point where its
// own path -- prev_position to the tick's raw (uncorrected) end position -- actually crosses the
// ramp, not at the tick's raw end x/y with only z clamped down to the surface. The disc ignores
// gravity and its own air drag is negligible at this speed over one 10 ms tick, so the raw end
// position is, to well under a millimetre, prev_position + velocity * tick -- letting the expected
// crossing be solved here from the ramp's own analytic plane equation
// (height = k_sloped_fixture_slope * x_mm) alone, never by calling stepProjectile or
// classifyVolumeContact a second time.
TEST(StepProjectileTest, GroundCrossingOnASlopedRampLandsOnTheSegmentNotTheEndOfTickPoint) {
    GameMap const map = slopedFloorAndCeiling();
    DiscProjectile const disc;
    double const radius_mm = asMm(disc.collisionVolume().radius_mm);

    double const start_x_mm = 0.0;
    double const start_y_mm = -1500.0;  // off the x axis too -- the crossing must land here in 3D,
                                        // not just get x/z right while y silently resets
    double const start_z_mm =
        k_sloped_fixture_slope * start_x_mm + radius_mm + 500.0;  // 500mm clear of the ramp
    ProjectileState state;
    state.spawn.weapon = referenceWeapon(weapon::ProjectileType::k_disc);
    state.live.position = Vec3Point<ExactLength>{static_cast<Millimeters>(start_x_mm) * mm,
                                                 static_cast<Millimeters>(start_y_mm) * mm,
                                                 static_cast<Millimeters>(start_z_mm) * mm};
    double const vx_mm_per_s = 100'000.0;  // 100 m/s across the ramp
    double const vy_mm_per_s = 40'000.0;   // 40 m/s along the ramp's own unchanging axis
    double const vz_mm_per_s = -97'000.0;  // 97 m/s down -- steep enough to punch through this tick
    state.live.velocity = Vec3<ExactSpeed>{static_cast<Millimeters>(vx_mm_per_s) * mm / s,
                                           static_cast<Millimeters>(vy_mm_per_s) * mm / s,
                                           static_cast<Millimeters>(vz_mm_per_s) * mm / s};

    ProjectileState const next = stepProjectile(state, map, tickFromNanos(0));

    double const dt_s = k_physics_tick.numerical_value_in(s);
    double const raw_end_x_mm = start_x_mm + vx_mm_per_s * dt_s;
    double const raw_end_y_mm = start_y_mm + vy_mm_per_s * dt_s;
    double const raw_end_z_mm = start_z_mm + vz_mm_per_s * dt_s;
    double const dx = raw_end_x_mm - start_x_mm;
    double const dy = raw_end_y_mm - start_y_mm;
    double const dz = raw_end_z_mm - start_z_mm;

    // The fraction t along [start, raw_end] where the sphere's center reaches the ramp's own
    // resting height (surface + radius) -- the ramp's height depends only on x, so y plays no part
    // in solving t, only in the expected_y_mm this t is then applied to below.
    double const t = (radius_mm + k_sloped_fixture_slope * start_x_mm - start_z_mm) /
                     (dz - k_sloped_fixture_slope * dx);
    ASSERT_GT(t, 0.0) << "test setup: the crossing must be strictly inside this tick";
    ASSERT_LT(t, 1.0) << "test setup: the crossing must be strictly inside this tick";
    double const expected_x_mm = start_x_mm + t * dx;
    double const expected_y_mm = start_y_mm + t * dy;
    double const expected_z_mm = start_z_mm + t * dz;
    // Not vacuous: the true crossing point must differ substantially from the tick's raw end x --
    // otherwise a regression to an end-of-tick-only clamp could pass by accident.
    ASSERT_GT(std::abs(expected_x_mm - raw_end_x_mm), 100.0)
        << "test setup: the crossing point must differ visibly from the raw end-of-tick x";

    EXPECT_TRUE(next.live.should_despawn);  // the disc doesn't bounce -- a ground hit despawns it
    EXPECT_QUANTITY_NEAR(static_cast<Millimeters>(expected_x_mm) * mm, next.live.position.x,
                         1.0 * mm);
    EXPECT_QUANTITY_NEAR(static_cast<Millimeters>(expected_y_mm) * mm, next.live.position.y,
                         1.0 * mm);
    EXPECT_QUANTITY_NEAR(static_cast<Millimeters>(expected_z_mm) * mm, next.live.position.z,
                         1.0 * mm);
}

// The mirror of the ramp case above: a disc fired up and across the shallow, identically-tilted
// ceiling must end the impact tick at the segment's true crossing point with the ceiling's
// underside (surface - radius), not the tick's raw end x/y with only z clamped.
TEST(StepProjectileTest, CeilingCrossingOnASlopedRoofLandsOnTheSegmentNotTheEndOfTickPoint) {
    GameMap const map = slopedFloorAndCeiling();
    DiscProjectile const disc;
    double const radius_mm = asMm(disc.collisionVolume().radius_mm);

    double const start_x_mm = 0.0;
    double const start_y_mm = 2200.0;  // off the x axis too -- see the ramp case's own comment
    double const ceiling_at_start_mm =
        k_sloped_fixture_slope * start_x_mm + k_sloped_fixture_gap_mm;
    double const start_z_mm =
        ceiling_at_start_mm - radius_mm - 500.0;  // 500mm clear, below the ceiling
    ProjectileState state;
    state.spawn.weapon = referenceWeapon(weapon::ProjectileType::k_disc);
    state.live.position = Vec3Point<ExactLength>{static_cast<Millimeters>(start_x_mm) * mm,
                                                 static_cast<Millimeters>(start_y_mm) * mm,
                                                 static_cast<Millimeters>(start_z_mm) * mm};
    double const vx_mm_per_s = 100'000.0;  // 100 m/s across, same as the ramp case
    double const vy_mm_per_s = -25'000.0;  // 25 m/s along the ceiling's own unchanging axis
    double const vz_mm_per_s = 80'000.0;   // 80 m/s up -- steep enough to punch through this tick
    state.live.velocity = Vec3<ExactSpeed>{static_cast<Millimeters>(vx_mm_per_s) * mm / s,
                                           static_cast<Millimeters>(vy_mm_per_s) * mm / s,
                                           static_cast<Millimeters>(vz_mm_per_s) * mm / s};

    ProjectileState const next = stepProjectile(state, map, tickFromNanos(0));

    double const dt_s = k_physics_tick.numerical_value_in(s);
    double const raw_end_x_mm = start_x_mm + vx_mm_per_s * dt_s;
    double const raw_end_y_mm = start_y_mm + vy_mm_per_s * dt_s;
    double const raw_end_z_mm = start_z_mm + vz_mm_per_s * dt_s;
    double const dx = raw_end_x_mm - start_x_mm;
    double const dy = raw_end_y_mm - start_y_mm;
    double const dz = raw_end_z_mm - start_z_mm;

    // The fraction t along [start, raw_end] where the sphere's center reaches the ceiling's own
    // resting height (surface - radius), approached from below.
    double const t =
        (ceiling_at_start_mm - radius_mm - start_z_mm) / (dz - k_sloped_fixture_slope * dx);
    ASSERT_GT(t, 0.0) << "test setup: the crossing must be strictly inside this tick";
    ASSERT_LT(t, 1.0) << "test setup: the crossing must be strictly inside this tick";
    double const expected_x_mm = start_x_mm + t * dx;
    double const expected_y_mm = start_y_mm + t * dy;
    double const expected_z_mm = start_z_mm + t * dz;
    ASSERT_GT(std::abs(expected_x_mm - raw_end_x_mm), 100.0)
        << "test setup: the crossing point must differ visibly from the raw end-of-tick x";

    EXPECT_TRUE(next.live.should_despawn);
    EXPECT_QUANTITY_NEAR(static_cast<Millimeters>(expected_x_mm) * mm, next.live.position.x,
                         1.0 * mm);
    EXPECT_QUANTITY_NEAR(static_cast<Millimeters>(expected_y_mm) * mm, next.live.position.y,
                         1.0 * mm);
    EXPECT_QUANTITY_NEAR(static_cast<Millimeters>(expected_z_mm) * mm, next.live.position.z,
                         1.0 * mm);
}

// A purely vertical ground crossing (no horizontal motion at all) has nothing for the bisection to
// resolve in x/y -- both ends of the tick's segment already share the same x/y -- so it must land
// exactly there, with only z corrected to ground height + radius.
TEST(StepProjectileTest, VerticalGroundCrossingLeavesXYUnchangedAndLandsAtGroundPlusRadius) {
    GameMap const map = makeFlatGroundMap();
    TestBall const ball;
    double const radius_mm = asMm(ball.collisionVolume().radius_mm);
    ProjectileState state;
    state.live.position = Vec3Point<ExactLength>{3000 * mm, -1500 * mm,
                                                 static_cast<Millimeters>(radius_mm + 150.0) * mm};
    state.live.velocity = Vec3<ExactSpeed>{0 * mm / s, 0 * mm / s, -50'000 * mm / s};

    ProjectileState const next = stepProjectile(state, map, tickFromNanos(0));

    EXPECT_QUANTITY_EQ(state.live.position.x, next.live.position.x);
    EXPECT_QUANTITY_EQ(state.live.position.y, next.live.position.y);
    EXPECT_QUANTITY_NEAR(static_cast<Millimeters>(radius_mm) * mm, next.live.position.z,
                         k_ground_epsilon_mm * mm);
}

// Regression test for the coder's own fix: an ALREADY-grounded ball (resting at ground height +
// radius) must keep advancing horizontally tick over tick under its own sliding velocity -- the
// new bisection must not freeze it in place, since stepProjectile's own doc comment says an
// already-grounded body
// keeps the OLD single-point clamp, not the new segment bisection.
TEST(StepProjectileTest, AlreadyGroundedBallKeepsSlidingHorizontally) {
    GameMap const map = makeFlatGroundMap();
    TestBall const ball;
    double const radius_mm = asMm(ball.collisionVolume().radius_mm);
    ProjectileState state;
    state.live.position =
        Vec3Point<ExactLength>{0 * mm, 0 * mm, static_cast<Millimeters>(radius_mm) * mm};
    state.live.velocity = Vec3<ExactSpeed>{3000 * mm / s, 0 * mm / s, 0 * mm / s};

    ProjectileState next = state;
    for (int i = 0; i < 5; ++i) {
        next = stepProjectile(next, map, tickFromNanos(0));
    }

    EXPECT_GT(toMillimeters(next.live.position.x), toMillimeters(state.live.position.x));
}

// A fast round (the chaingun's) fired steeply down through an agent's capsule, on its way to a
// ground hit it also crosses THIS SAME TICK, must still connect: resolveProjectileCollisions's own
// doc contract says a projectile whose OWN stepProjectile this tick already set should_despawn (the
// ground hit here) still runs the direct-hit sweep against its ACTUAL, corrected prev_position ->
// position segment. The round travels straight down the agent's own capsule axis, so its swept path
// passes through the capsule on the way to the ground regardless of the capsule's exact height.
TEST(ResolveProjectileCollisionsTest,
     FastRoundThatDespawnsOnGroundContactStillDamagesAnAgentItPassedOnTheWayDown) {
    GameMap const map = makeFlatGroundMap();
    suit::SuitType const suit = suit::SuitType::k_light;

    ProjectileState fired;
    fired.spawn.weapon = referenceWeapon(weapon::ProjectileType::k_bullet_light);
    fired.spawn.owner = 7;
    fired.spawn.spawn_timestamp = tickFromNanos(0);
    fired.live.position = Vec3Point<ExactLength>{
        0 * mm, 0 * mm, static_cast<Millimeters>(asMm(suit::describe(suit).height) + 2000.0) * mm};
    fired.live.velocity = Vec3<ExactSpeed>{
        0 * mm / s, 0 * mm / s,
        static_cast<Millimeters>(-launchSpeedMmPerSecond(weapon::WeaponType::k_chaingun_s)) * mm /
            s};

    TickPoint const now = tickFromNanos(300'000'000);  // past k_owner_collision_grace
    ProjectileState const stepped = stepProjectile(fired, map, now);
    ASSERT_TRUE(stepped.live.should_despawn)
        << "test setup: must actually hit the ground this tick";

    std::vector<PlayerState> agents(1, freshAgent());
    agents[0].spawn.agent_id = 2;  // not the round's owner (7) -- no self-collision grace applies
    agents[0].live.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    agents[0].live.body.prev_position = agents[0].live.body.position;

    std::vector<ProjectileState> projectiles = {stepped};
    std::vector<DamageEvent> damage;
    resolveProjectileCollisions(&agents, now, &projectiles, &damage);

    EXPECT_TRUE(projectiles[0].live.should_despawn);
    ASSERT_EQ(damage.size(), 1u);
    EXPECT_EQ(damage[0].target_agent, 2u);
    EXPECT_GT(damage[0].amount, 0);
    EXPECT_LT(agents[0].live.vitals.shield, k_shield_max_hitpoints);
}

/// A light chaingun round 10 mm inside a light suit at rest at the origin, flying -x, against agent
/// 2 with `shield` and `spawn_hold`; returns the events.
std::vector<DamageEvent> directHitEvents(int shield, NanosecondI64 spawn_hold) {
    suit::SuitType const suit = suit::SuitType::k_light;
    ChaingunRound const round;
    std::vector<ProjectileState> rounds(1);
    rounds[0].spawn.weapon = referenceWeapon(weapon::ProjectileType::k_bullet_light);
    rounds[0].spawn.owner = 7;
    rounds[0].live.position = Vec3Point<ExactLength>{
        static_cast<Millimeters>(
            asMm(suit::describe(suit).radius + round.collisionVolume().radius_mm) - 10.0) *
            mm,
        0 * mm, static_cast<Millimeters>(asMm(suit::describe(suit).height) / 2.0) * mm};
    rounds[0].live.prev_position = rounds[0].live.position;
    rounds[0].live.velocity = Vec3<ExactSpeed>{-50000 * mm / s, 0 * mm / s, 0 * mm / s};
    std::vector<PlayerState> agents(1, freshAgent());
    agents[0].spawn.agent_id = 2;
    agents[0].live.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    agents[0].live.body.prev_position = agents[0].live.body.position;
    agents[0].live.vitals.shield = shield;
    agents[0].live.vitals.spawn_hold_remaining_ns = spawn_hold;
    std::vector<DamageEvent> damage;
    resolveProjectileCollisions(&agents, tickFromNanos(200'000'000), &rounds, &damage);
    return damage;
}

TEST(ResolveProjectileCollisionsTest, ADirectHitOnAShieldIsABlock) {
    std::vector<DamageEvent> const damage = directHitEvents(k_shield_max_hitpoints, 0 * ns);
    ASSERT_EQ(damage.size(), 1u);
    EXPECT_TRUE(damage[0].shield_blocked);
}

TEST(ResolveProjectileCollisionsTest, ADirectHitOnAnEmptyShieldIsNotABlock) {
    std::vector<DamageEvent> const damage = directHitEvents(0, 0 * ns);
    ASSERT_EQ(damage.size(), 1u);
    EXPECT_FALSE(damage[0].shield_blocked);
}

TEST(ResolveProjectileCollisionsTest, ADirectHitOnASpawnHeldTargetReportsNoBlockAndNoYaw) {
    for (DamageEvent const& d : directHitEvents(k_shield_max_hitpoints, 1'000'000'000 * ns)) {
        EXPECT_FALSE(d.shield_blocked);
        EXPECT_FALSE(d.source_yaw.has_value());
    }
}

// The protector's target rule picks large rounds (`!isSmall`): the launchers' shell is as eligible
// as the thrown grenade.
TEST(IsSmallTest, TheLauncherShellIsALargeRoundLikeTheGrenade) {
    EXPECT_EQ(isSmall(weapon::ProjectileType::k_launcher_grenade),
              isSmall(weapon::ProjectileType::k_grenade));
    EXPECT_FALSE(isSmall(weapon::ProjectileType::k_launcher_grenade));
}

}  // namespace
}  // namespace unbound
