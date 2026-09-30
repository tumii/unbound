#include "src/unbound/preview/trajectory.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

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
    state.agent_id = 3;
    state.suit_type = suit;
    state.vitals.energy = suit::describe(suit).energy;
    state.vitals.armor = suit::describe(suit).armor;
    state.body.position = Vec3Point<ExactLength>{x * mm, y * mm, z * mm};
    state.body.prev_position = state.body.position;
    return state;
}

Vec3<Length> capsuleCentre(PlayerState const& state) {
    return toLength(state.body.position) +
           Vec3<Length>{0.0 * mm, 0.0 * mm,
                        MilliMeterF64{suit::describe(state.suit_type).height} / 2.0};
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
    start.body.velocity = Vec3<ExactSpeed>{3000 * (mm / s), 0 * (mm / s), 0 * (mm / s)};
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
    EXPECT_QUANTITY_EQ(copy.body.velocity.x, start.body.velocity.x);
    EXPECT_QUANTITY_EQ(copy.body.velocity.y, start.body.velocity.y);
    EXPECT_QUANTITY_EQ(copy.body.velocity.z, start.body.velocity.z);
    EXPECT_EQ(start.vitals.energy, copy.vitals.energy);
    EXPECT_EQ(start.body.jetting, copy.body.jetting);
}

TEST(PredictTrajectoryTest, ASpawnHeldStartDoesNotMoveOnItsFirstSample) {
    GameMap const map = flatFloor();
    PlayerState start = makeAgent(suit::SuitType::k_light, 0, 0, 3000);
    start.body.velocity = Vec3<ExactSpeed>{2000 * (mm / s), 0 * (mm / s), -1000 * (mm / s)};
    start.vitals.spawn_hold_remaining_ns = std::int64_t{500'000'000} * ns;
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
    state.body.jetting = true;
    PlayerControls const c = inferHeldControls(state, freeHeading());
    EXPECT_TRUE(c.jet_held);
    EXPECT_FALSE(c.ski_held);
    EXPECT_FALSE(c.attach_held);
}

TEST(InferHeldControlsTest, SkiingMapsToSkiHeldAlone) {
    PlayerState state;
    state.body.skiing = true;
    PlayerControls const c = inferHeldControls(state, freeHeading());
    EXPECT_FALSE(c.jet_held);
    EXPECT_TRUE(c.ski_held);
    EXPECT_FALSE(c.attach_held);
}

TEST(InferHeldControlsTest, StructureOrWallSupportEachMapToAttachHeld) {
    PlayerState structure;
    structure.body.structure_supported = true;
    PlayerState wall;
    wall.body.wall_supported = true;
    for (PlayerState const& state : {structure, wall}) {
        PlayerControls const c = inferHeldControls(state, freeHeading());
        EXPECT_TRUE(c.attach_held);
        EXPECT_FALSE(c.jet_held);
        EXPECT_FALSE(c.ski_held);
    }
}

TEST(InferHeldControlsTest, NoFlagsMeansNothingHeld) {
    PlayerControls const c = inferHeldControls(PlayerState{}, freeHeading());
    EXPECT_FALSE(c.jet_held);
    EXPECT_FALSE(c.ski_held);
    EXPECT_FALSE(c.attach_held);
}

TEST(InferHeldControlsTest, MoveKeysAreFalseAndThrustZeroForAnAirborneAgentWhateverTheVelocity) {
    PlayerState state;
    state.body.jetting = true;
    state.body.velocity = Vec3<ExactSpeed>{9000 * (mm / s), -4000 * (mm / s), 6000 * (mm / s)};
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
    state.look.view_yaw = 12345;
    state.look.view_pitch = -2345;
    PlayerControls const c = inferHeldControls(state, freeHeading());
    EXPECT_EQ(c.view_yaw, state.look.view_yaw);
    EXPECT_EQ(c.view_pitch, state.look.view_pitch);
}

}  // namespace
}  // namespace unbound
