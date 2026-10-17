#include "src/unbound/preview/trajectory.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <span>
#include <string>
#include <vector>

#include "src/unbound/core/angle.hpp"
#include "src/unbound/core/types.hpp"
#include "src/unbound/core/units.hpp"
#include "src/unbound/core/vec3.hpp"
#include "src/unbound/physics/agent_input.hpp"
#include "src/unbound/physics/movement_constraint.hpp"
#include "src/unbound/physics/physics_world.hpp"
#include "src/unbound/physics/sim_constants.hpp"
#include "src/unbound/physics/state.hpp"
#include "src/unbound/physics/suit.hpp"
#include "src/unbound/physics/weapon_pose.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/testing/quantity_matchers.hpp"
#include "src/unbound/world/structure_primitive.hpp"
#include "unbound/common/suit/suits.hpp"

namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;  // NOLINT(build/namespaces)

inline constexpr MilliMeterF64 k_tol = 1e-6 * mm;
constexpr TickPoint k_start_tick = tickFromNanos(1'000'000'000);
constexpr std::array<suit::SuitType, 3> k_suits = {
    suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy};

// A live body (full energy and armor pools, both value-initialised to 0) at (x, y, z) mm, at rest.
PlayerState makeAgent(suit::SuitType suit, std::int64_t x, std::int64_t y, std::int64_t z) {
    PlayerState state;
    state.spawn.agent_id = 3;
    state.spawn.suit_type = suit;
    state.live.vitals.energy = suit::describe(suit).energy;
    state.live.vitals.armor = suit::describe(suit).armor;
    state.live.body.position = Vec3Point<ExactLength>{x * mm, y * mm, z * mm};
    state.live.body.prev_position = state.live.body.position;
    return state;
}

Vec3<Length> capsuleCentre(PlayerState const& state) {
    return toLength(state.live.body.position) +
           Vec3<Length>{0.0 * mm, 0.0 * mm,
                        MilliMeterF64{suit::describe(state.spawn.suit_type).height} / 2.0};
}

// The contract's own recipe: step() in a loop with `held` retimed per tick, sampled at
// 0, every, 2*every, ... and at `ticks`.
std::vector<Vec3<Length>> oracleCentres(PlayerState const& start, PlayerControls const& held,
                                        GameMap const& map, MovementConstraint const& constraint,
                                        std::span<StructurePrimitive const> solids, int ticks,
                                        int every) {
    std::vector<Vec3<Length>> centres{capsuleCentre(start)};
    PlayerState state = start;
    for (int k = 1; k <= ticks; ++k) {
        TickPoint const now = k_start_tick + std::int64_t{k} * k_physics_tick_ns * ns;
        PlayerControls controls = held;
        controls.tick = now;
        state =
            step(state, PlayerInputState{controls, PlayerIntents{}}, now, map, constraint, solids)
                .state;
        if (k % every == 0 || k == ticks) centres.push_back(capsuleCentre(state));
    }
    return centres;
}

void expectCentresEqual(std::vector<Vec3<Length>> const& expected,
                        std::vector<Vec3<Length>> const& actual) {
    ASSERT_EQ(expected.size(), actual.size());
    for (std::size_t i = 0; i < expected.size(); ++i) {
        EXPECT_QUANTITY_NEAR(expected[i].x, actual[i].x, k_tol) << "sample " << i;
        EXPECT_QUANTITY_NEAR(expected[i].y, actual[i].y, k_tol) << "sample " << i;
        EXPECT_QUANTITY_NEAR(expected[i].z, actual[i].z, k_tol) << "sample " << i;
    }
}

void expectMatchesOracle(PlayerState const& start, PlayerControls const& held, GameMap const& map,
                         MovementConstraint const& constraint,
                         std::span<StructurePrimitive const> solids, int ticks, int every) {
    TrajectoryPreview const preview =
        predictTrajectory(start, held, k_start_tick, map, constraint, solids, ticks, every);
    expectCentresEqual(oracleCentres(start, held, map, constraint, solids, ticks, every),
                       preview.centers);
}

// --- size and endpoints ---

TEST(PredictTrajectoryTest, SampleCountIsCeilTicksOverEveryPlusOne) {
    GameMap const map = flatFloor();
    PlayerState const start = makeAgent(suit::SuitType::k_light, 0, 0, 0);
    struct Case {
        int ticks;
        int every;
        std::size_t expected;
    };
    for (Case const c : {Case{1, 1, 2}, Case{200, 5, 41}, Case{7, 3, 4}, Case{5, 10, 2}}) {
        TrajectoryPreview const preview = predictTrajectory(
            start, PlayerControls{}, k_start_tick, map, freeHeading(), {}, c.ticks, c.every);
        EXPECT_EQ(preview.centers.size(), c.expected) << c.ticks << "/" << c.every;
    }
}

TEST(PredictTrajectoryTest, FirstCentreIsTheStartsAndLastIsTheFinalStatesCapsuleCentre) {
    GameMap const map = flatFloor();
    PlayerState const start = makeAgent(suit::SuitType::k_medium, 0, 0, 3000);
    PlayerControls held;
    held.jet_held = true;
    TrajectoryPreview const preview =
        predictTrajectory(start, held, k_start_tick, map, freeHeading(), {}, 7, 3);
    ASSERT_FALSE(preview.centers.empty());
    std::vector<Vec3<Length>> const oracle =
        oracleCentres(start, held, map, freeHeading(), {}, 7, 3);
    expectCentresEqual({capsuleCentre(start)}, {preview.centers.front()});
    expectCentresEqual({oracle.back()}, {preview.centers.back()});
}

// --- oracle: the centres are step()'s own ---

TEST(PredictTrajectoryTest, GroundedIdleMatchesSteppingByHand) {
    expectMatchesOracle(makeAgent(suit::SuitType::k_light, 0, 0, 0), PlayerControls{}, flatFloor(),
                        freeHeading(), {}, 40, 5);
}

TEST(PredictTrajectoryTest, JetHeldMatchesSteppingByHand) {
    PlayerControls held;
    held.jet_held = true;
    held.thrust_z = 1;
    held.move_forward = true;
    held.view_yaw = 8192;
    expectMatchesOracle(makeAgent(suit::SuitType::k_heavy, 0, 0, 0), held, flatFloor(),
                        freeHeading(), {}, 60, 5);
}

TEST(PredictTrajectoryTest, SkiHeldOnASlopeMatchesSteppingByHand) {
    // tiltedSlabWithSolidGapWall's floor is z = 0.2 x; y = -5000 is clear of its wall strip.
    GameMap const map = tiltedSlabWithSolidGapWall();
    PlayerState const start = makeAgent(suit::SuitType::k_medium, 4000, -5000, 800);
    PlayerControls held;
    held.ski_held = true;
    TrajectoryPreview const preview =
        predictTrajectory(start, held, k_start_tick, map, freeHeading(), {}, 80, 5);
    expectCentresEqual(oracleCentres(start, held, map, freeHeading(), {}, 80, 5), preview.centers);
    // Downhill is -x.
    EXPECT_LT(preview.centers.back().x, preview.centers.front().x);
}

TEST(PredictTrajectoryTest, ClampedConstraintKeepsEveryCentreOnTheSliceLine) {
    GameMap const map = flatFloor();
    PlayerState start = makeAgent(suit::SuitType::k_light, 0, 0, 2000);
    start.live.body.velocity = Vec3<ExactSpeed>{3000 * (mm / s), 0 * (mm / s), 0 * (mm / s)};
    PlayerControls held;
    held.move_right = true;
    held.jet_held = true;
    held.view_yaw = 12000;
    MovementConstraint const clamped = clampedTo(Slice{});
    TrajectoryPreview const preview =
        predictTrajectory(start, held, k_start_tick, map, clamped, {}, 50, 5);
    expectCentresEqual(oracleCentres(start, held, map, clamped, {}, 50, 5), preview.centers);
    for (Vec3<Length> const& c : preview.centers) {
        EXPECT_QUANTITY_NEAR(0.0 * mm, c.y, k_tol);
    }
}

TEST(PredictTrajectoryTest, ASolidInSolidsStopsThePathAndMatchesSteppingByHand) {
    GameMap const map = flatFloor();
    StructurePrimitive box;
    box.kind = StructureKind::k_box;
    box.center_z_mm = 1000.0;
    box.half_x_mm = 2000.0;
    box.half_y_mm = 2000.0;
    box.half_z_mm = 1000.0;
    std::vector<StructurePrimitive> const solids{box};
    PlayerState const start = makeAgent(suit::SuitType::k_light, 0, 0, 4000);

    expectMatchesOracle(start, PlayerControls{}, map, freeHeading(), solids, 120, 5);

    TrajectoryPreview const with_box = predictTrajectory(start, PlayerControls{}, k_start_tick, map,
                                                         freeHeading(), solids, 120, 5);
    TrajectoryPreview const without =
        predictTrajectory(start, PlayerControls{}, k_start_tick, map, freeHeading(), {}, 120, 5);
    // The box top is 2000 mm: the path rests on it instead of falling to the floor.
    EXPECT_GT(with_box.centers.back().z, without.centers.back().z);
    EXPECT_GT(with_box.centers.back().z, 2000.0 * mm);
}

// --- relations ---

TEST(PredictTrajectoryTest, RadiusIsTheSuitsCapsuleRadiusForEverySuit) {
    GameMap const map = flatFloor();
    for (suit::SuitType const suit : k_suits) {
        TrajectoryPreview const preview = predictTrajectory(
            makeAgent(suit, 0, 0, 0), PlayerControls{}, k_start_tick, map, freeHeading(), {}, 5, 5);
        EXPECT_QUANTITY_NEAR(suitCapsule(suit).radius_mm, preview.radius, k_tol)
            << suit::name(suit);
    }
}

TEST(PredictTrajectoryTest, JetHeldFromStandingEndsHigherThanNoKeys) {
    GameMap const map = flatFloor();
    PlayerState const start = makeAgent(suit::SuitType::k_medium, 0, 0, 0);
    // The jet thrusts along (move_x, move_f, thrust_z): straight up needs thrust_z = +1.
    PlayerControls jet;
    jet.jet_held = true;
    jet.thrust_z = 1;
    TrajectoryPreview const jetting =
        predictTrajectory(start, jet, k_start_tick, map, freeHeading(), {}, 100, 5);
    TrajectoryPreview const idle =
        predictTrajectory(start, PlayerControls{}, k_start_tick, map, freeHeading(), {}, 100, 5);
    EXPECT_GT(jetting.centers.back().z, idle.centers.back().z);
}

TEST(PredictTrajectoryTest, TwoCallsWithEqualInputsAreEqual) {
    GameMap const map = flatFloor();
    PlayerState const start = makeAgent(suit::SuitType::k_light, 500, -200, 2500);
    PlayerControls held;
    held.jet_held = true;
    held.move_left = true;
    TrajectoryPreview const a =
        predictTrajectory(start, held, k_start_tick, map, freeHeading(), {}, 60, 4);
    TrajectoryPreview const b =
        predictTrajectory(start, held, k_start_tick, map, freeHeading(), {}, 60, 4);
    expectCentresEqual(a.centers, b.centers);
    EXPECT_QUANTITY_EQ(a.radius, b.radius);
}

TEST(PredictTrajectoryTest, LeavesTheStartStateUnchanged) {
    GameMap const map = flatFloor();
    PlayerState const start = makeAgent(suit::SuitType::k_light, 0, 0, 2500);
    PlayerState const copy = start;
    PlayerControls held;
    held.jet_held = true;
    (void)predictTrajectory(start, held, k_start_tick, map, freeHeading(), {}, 60, 5);
    expectCentresEqual({capsuleCentre(copy)}, {capsuleCentre(start)});
    EXPECT_QUANTITY_EQ(copy.live.body.velocity.x, start.live.body.velocity.x);
    EXPECT_QUANTITY_EQ(copy.live.body.velocity.y, start.live.body.velocity.y);
    EXPECT_QUANTITY_EQ(copy.live.body.velocity.z, start.live.body.velocity.z);
    EXPECT_EQ(start.live.vitals.energy, copy.live.vitals.energy);
    EXPECT_EQ(start.live.body.jetting, copy.live.body.jetting);
}

TEST(PredictTrajectoryTest, ASpawnHeldStartDoesNotMoveOnItsFirstSample) {
    GameMap const map = flatFloor();
    PlayerState start = makeAgent(suit::SuitType::k_light, 0, 0, 3000);
    start.live.body.velocity = Vec3<ExactSpeed>{2000 * (mm / s), 0 * (mm / s), -1000 * (mm / s)};
    start.live.vitals.spawn_hold_remaining_ns = std::int64_t{500'000'000} * ns;
    PlayerControls held;
    held.jet_held = true;
    TrajectoryPreview const preview =
        predictTrajectory(start, held, k_start_tick, map, freeHeading(), {}, 3, 1);
    ASSERT_GE(preview.centers.size(), 2u);
    expectCentresEqual({preview.centers[0]}, {preview.centers[1]});
}

// --- inferHeldControls ---

TEST(InferHeldControlsTest, JettingMapsToJetHeldAlone) {
    PlayerState state;
    state.live.body.jetting = true;
    PlayerControls const c = inferHeldControls(state, freeHeading());
    EXPECT_TRUE(c.jet_held);
    EXPECT_FALSE(c.ski_held);
    EXPECT_FALSE(c.attach_held);
}

TEST(InferHeldControlsTest, SkiingMapsToSkiHeldAlone) {
    PlayerState state;
    state.live.body.skiing = true;
    PlayerControls const c = inferHeldControls(state, freeHeading());
    EXPECT_FALSE(c.jet_held);
    EXPECT_TRUE(c.ski_held);
    EXPECT_FALSE(c.attach_held);
}

TEST(InferHeldControlsTest, SkiLockMapsToAttachHeldAndWalkingSupportDoesNot) {
    PlayerState locked;
    locked.live.body.ski_locked = true;
    PlayerControls const c = inferHeldControls(locked, freeHeading());
    EXPECT_TRUE(c.attach_held);
    EXPECT_FALSE(c.jet_held);
    EXPECT_FALSE(c.ski_held);

    PlayerState standing;
    standing.live.body.structure_supported = true;
    EXPECT_FALSE(inferHeldControls(standing, freeHeading()).attach_held);
}

TEST(InferHeldControlsTest, NoFlagsMeansNothingHeld) {
    PlayerControls const c = inferHeldControls(PlayerState{}, freeHeading());
    EXPECT_FALSE(c.jet_held);
    EXPECT_FALSE(c.ski_held);
    EXPECT_FALSE(c.attach_held);
}

TEST(InferHeldControlsTest, MoveKeysAreFalseAndThrustZeroForAnAirborneAgentWhateverTheVelocity) {
    PlayerState state;
    state.live.body.jetting = true;
    state.live.body.velocity = Vec3<ExactSpeed>{9000 * (mm / s), -4000 * (mm / s), 6000 * (mm / s)};
    PlayerControls const c = inferHeldControls(state, freeHeading());
    EXPECT_FALSE(c.move_left);
    EXPECT_FALSE(c.move_right);
    EXPECT_FALSE(c.move_forward);
    EXPECT_FALSE(c.move_back);
    EXPECT_EQ(c.thrust_z, 0);
    EXPECT_FALSE(c.aim_target.has_value());
    EXPECT_EQ(c.tick, tickFromNanos(0));
}

TEST(InferHeldControlsTest, ViewIsTheStatesLook) {
    PlayerState state;
    state.live.look.view_yaw = 12345;
    state.live.look.view_pitch = -2345;
    PlayerControls const c = inferHeldControls(state, freeHeading());
    EXPECT_EQ(c.view_yaw, state.live.look.view_yaw);
    EXPECT_EQ(c.view_pitch, state.live.look.view_pitch);
}

// --- inferHeldControls: grounded runners ---

struct MoveKeys {
    bool forward = false;
    bool back = false;
    bool left = false;
    bool right = false;
};

void expectKeys(MoveKeys const& expected, PlayerControls const& c, char const* what) {
    EXPECT_EQ(c.move_forward, expected.forward) << what;
    EXPECT_EQ(c.move_back, expected.back) << what;
    EXPECT_EQ(c.move_left, expected.left) << what;
    EXPECT_EQ(c.move_right, expected.right) << what;
}

void expectNoMoveKeys(PlayerControls const& c, char const* what) {
    expectKeys(MoveKeys{}, c, what);
}

// A grounded, non-skiing agent with horizontal velocity `speed` mm/s at world angle `angle` rad.
PlayerState groundedMovingAt(double speed, double angle,
                             suit::SuitType suit = suit::SuitType::k_light) {
    PlayerState state = makeAgent(suit, 0, 0, 0);
    state.live.body.grounded = true;
    state.live.body.velocity =
        Vec3<ExactSpeed>{std::llround(speed * std::cos(angle)) * (mm / s),
                         std::llround(speed * std::sin(angle)) * (mm / s), 0 * (mm / s)};
    return state;
}

constexpr double k_fast = 5.0 * k_infer_run_min_speed_mm_s;
constexpr double k_deg = std::numbers::pi / 180.0;

// Relative angle (CCW from the view yaw) -> the eight-way keys. The right vector is
// (sin h, -cos h), i.e. -90 deg: CCW +90 is left.
struct SectorCase {
    int degrees;
    MoveKeys keys;
};
constexpr std::array<SectorCase, 8> k_sectors = {{
    {0, {true, false, false, false}},
    {45, {true, false, true, false}},
    {90, {false, false, true, false}},
    {135, {false, true, true, false}},
    {180, {false, true, false, false}},
    {225, {false, true, false, true}},
    {270, {false, false, false, true}},
    {315, {true, false, false, true}},
}};

TEST(InferHeldControlsTest, AFreeHeadingRunnerGetsTheEightWayKeysNearestItsVelocity) {
    for (suit::SuitType const suit : k_suits) {
        for (SectorCase const& sc : k_sectors) {
            PlayerState const state = groundedMovingAt(k_fast, sc.degrees * k_deg, suit);
            expectKeys(sc.keys, inferHeldControls(state, freeHeading()),
                       (std::string{suit::name(suit)} + "/" + std::to_string(sc.degrees)).c_str());
        }
    }
}

TEST(InferHeldControlsTest, FreeHeadingKeysFollowTheViewYawNotTheWorldAxes) {
    for (std::uint16_t const yaw : {std::uint16_t{16384}, std::uint16_t{40000}}) {
        double const h = yawFromQuantum(yaw);
        for (SectorCase const& sc : k_sectors) {
            PlayerState state = groundedMovingAt(k_fast, h + sc.degrees * k_deg);
            state.live.look.view_yaw = yaw;
            expectKeys(sc.keys, inferHeldControls(state, freeHeading()),
                       (std::to_string(yaw) + "/" + std::to_string(sc.degrees)).c_str());
        }
    }
}

TEST(InferHeldControlsTest, OppositeKeysAreNeverSetTogetherEvenOnSectorEdges) {
    for (int deg = 0; deg < 360; ++deg) {
        for (double const offset : {0.0, 22.5}) {
            PlayerControls const c =
                inferHeldControls(groundedMovingAt(k_fast, (deg + offset) * k_deg), freeHeading());
            EXPECT_FALSE(c.move_forward && c.move_back) << deg + offset;
            EXPECT_FALSE(c.move_left && c.move_right) << deg + offset;
            int const n = c.move_forward + c.move_back + c.move_left + c.move_right;
            EXPECT_GE(n, 1) << deg + offset;
            EXPECT_LE(n, 2) << deg + offset;
        }
    }
}

TEST(InferHeldControlsTest, AGroundedAgentBelowTheThresholdGetsNoMoveKeys) {
    for (suit::SuitType const suit : k_suits) {
        PlayerState const slow = groundedMovingAt(k_infer_run_min_speed_mm_s - 1.0, 0.0, suit);
        expectNoMoveKeys(inferHeldControls(slow, freeHeading()), "free");
        expectNoMoveKeys(inferHeldControls(slow, clampedTo(Slice{})), "clamped");
        PlayerState standing = makeAgent(suit, 0, 0, 0);
        standing.live.body.grounded = true;
        expectNoMoveKeys(inferHeldControls(standing, freeHeading()), "standing");
    }
}

TEST(InferHeldControlsTest, ExactlyTheThresholdCountsAsRunning) {
    for (suit::SuitType const suit : k_suits) {
        PlayerState const at = groundedMovingAt(k_infer_run_min_speed_mm_s, 0.0, suit);
        EXPECT_TRUE(inferHeldControls(at, freeHeading()).move_forward) << suit::name(suit);
        EXPECT_TRUE(inferHeldControls(at, clampedTo(Slice{})).move_right) << suit::name(suit);
    }
}

TEST(InferHeldControlsTest, SpeedIsHorizontalOnly) {
    // Fast vertically, slow horizontally: not a runner.
    PlayerState state = groundedMovingAt(k_infer_run_min_speed_mm_s / 2.0, 0.0);
    state.live.body.velocity.z = std::llround(10.0 * k_infer_run_min_speed_mm_s) * (mm / s);
    expectNoMoveKeys(inferHeldControls(state, freeHeading()), "vertical");
}

TEST(InferHeldControlsTest, AGroundedSkierGetsSkiHeldAndNoMoveKeys) {
    PlayerState state = groundedMovingAt(k_fast, 0.0);
    state.live.body.skiing = true;
    for (MovementConstraint const& mc : {freeHeading(), clampedTo(Slice{})}) {
        PlayerControls const c = inferHeldControls(state, mc);
        EXPECT_TRUE(c.ski_held);
        expectNoMoveKeys(c, "skiing");
    }
}

TEST(InferHeldControlsTest, AnAirborneFastAgentGetsNoMoveKeysInEitherMode) {
    PlayerState state = groundedMovingAt(k_fast, 0.3);
    state.live.body.grounded = false;
    expectNoMoveKeys(inferHeldControls(state, freeHeading()), "free");
    expectNoMoveKeys(inferHeldControls(state, clampedTo(Slice{})), "clamped");
}

Slice sliceAlong(double angle) {
    Slice slice;
    slice.direction = Vec3d{std::cos(angle), std::sin(angle), 0.0};
    return slice;
}

TEST(InferHeldControlsTest, AClampedRunnerAlongTheSliceHoldsRightAndAgainstItLeft) {
    for (double const a : {0.0, 0.7, 2.5}) {
        MovementConstraint const mc = clampedTo(sliceAlong(a));
        expectKeys({false, false, false, true}, inferHeldControls(groundedMovingAt(k_fast, a), mc),
                   "along");
        expectKeys({false, false, true, false},
                   inferHeldControls(groundedMovingAt(k_fast, a + 180.0 * k_deg), mc), "against");
        // Mostly across but with a component along: still only the along sign counts.
        expectKeys({false, false, false, true},
                   inferHeldControls(groundedMovingAt(k_fast, a + 80.0 * k_deg), mc), "oblique");
    }
}

TEST(InferHeldControlsTest, AClampedRunnerIgnoresTheViewYaw) {
    PlayerState state = groundedMovingAt(k_fast, 0.0);
    // Facing -x.
    state.live.look.view_yaw = 32768;
    expectKeys({false, false, false, true}, inferHeldControls(state, clampedTo(Slice{})),
               "yaw ignored");
}

TEST(InferHeldControlsTest, AClampedRunnerStraightAcrossTheSliceGetsNoKeys) {
    PlayerState const state = groundedMovingAt(k_fast, 90.0 * k_deg);
    ASSERT_EQ(state.live.body.velocity.x, 0 * (mm / s));
    expectNoMoveKeys(inferHeldControls(state, clampedTo(Slice{})), "across");
}

TEST(InferHeldControlsTest, ARunnersOtherFieldsAreAsDocumented) {
    PlayerState state = groundedMovingAt(k_fast, 0.0);
    state.live.body.ski_locked = true;
    state.live.look.view_yaw = 1234;
    state.live.look.view_pitch = -567;
    for (MovementConstraint const& mc : {freeHeading(), clampedTo(Slice{})}) {
        PlayerControls const c = inferHeldControls(state, mc);
        EXPECT_FALSE(c.jet_held);
        EXPECT_FALSE(c.ski_held);
        EXPECT_TRUE(c.attach_held);
        EXPECT_EQ(c.view_yaw, state.live.look.view_yaw);
        EXPECT_EQ(c.view_pitch, state.live.look.view_pitch);
        EXPECT_EQ(c.thrust_z, 0);
        EXPECT_FALSE(c.aim_target.has_value());
        EXPECT_FALSE(c.laser_held);
        EXPECT_EQ(c.tick, tickFromNanos(0));
    }
}

}  // namespace
}  // namespace unbound
