#include "src/unbound/physics/attach_grip.hpp"

#include <gtest/gtest.h>

namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;

// The exact normal.z at which the grip's compression side taper crosses zero (see
// attach_grip.hpp's own derivation): required_pull == -k_attach_grip_taper reduces to
// normal.z == k_attach_grip_taper / k_gravity.
double const k_taper_normal_z = k_attach_grip_taper.numerical_value_in(mm / (s * s)) /
                                k_gravity.numerical_value_in(mm / (s * s));

TEST(AttachGripLoadedTest, NeitherLatchSetIsUnloadedRegardlessOfNormal) {
    PlayerState state;
    state.body.structure_supported = false;
    state.body.wall_supported = false;
    state.body.attach_normal = Vec3<double>{0.0, 0.0, 0.0};  // a normal that WOULD be fully loaded
    EXPECT_FALSE(attachGripLoaded(state));
}

TEST(AttachGripLoadedTest, StructureSupportedOnAFlatFaceIsUnloaded) {
    PlayerState state;
    state.body.structure_supported = true;
    state.body.attach_normal = Vec3<double>{0.0, 0.0, 1.0};  // flat roof
    EXPECT_FALSE(attachGripLoaded(state));
}

TEST(AttachGripLoadedTest, StructureSupportedOnAPlumbWallIsLoaded) {
    PlayerState state;
    state.body.structure_supported = true;
    state.body.attach_normal = Vec3<double>{1.0, 0.0, 0.0};  // vertical face
    EXPECT_TRUE(attachGripLoaded(state));
}

TEST(AttachGripLoadedTest, WallSupportedOnAPlumbWallIsLoaded) {
    PlayerState state;
    state.body.wall_supported = true;
    state.body.attach_normal = Vec3<double>{0.0, 1.0, 0.0};  // vertical shaft wall
    EXPECT_TRUE(attachGripLoaded(state));
}

// Past vertical (an overhang the body hangs from), the doc names this the tension side, where
// k_attach_grip_preload > 0 makes required_pull >= 0 always exceed -k_attach_grip_taper.
TEST(AttachGripLoadedTest, AnOverhangPastVerticalIsAlwaysLoaded) {
    PlayerState state;
    state.body.structure_supported = true;
    state.body.attach_normal = Vec3<double>{0.0, 0.0, -0.5};  // past vertical
    EXPECT_TRUE(attachGripLoaded(state));
}

TEST(AttachGripLoadedTest, ExactlyAtTheTaperBoundaryIsUnloaded) {
    PlayerState state;
    state.body.structure_supported = true;
    state.body.attach_normal = Vec3<double>{0.0, 0.0, k_taper_normal_z};
    EXPECT_FALSE(attachGripLoaded(state)) << "the taper crossing is exclusive: required_pull == "
                                             "-k_attach_grip_taper does not satisfy the strict >";
}

TEST(AttachGripLoadedTest, JustSteeperThanTheTaperBoundaryIsLoaded) {
    PlayerState state;
    state.body.structure_supported = true;
    state.body.attach_normal = Vec3<double>{0.0, 0.0, k_taper_normal_z - 1e-4};
    EXPECT_TRUE(attachGripLoaded(state));
}

TEST(AttachGripLoadedTest, JustShallowerThanTheTaperBoundaryIsUnloaded) {
    PlayerState state;
    state.body.structure_supported = true;
    state.body.attach_normal = Vec3<double>{0.0, 0.0, k_taper_normal_z + 1e-4};
    EXPECT_FALSE(attachGripLoaded(state));
}

TEST(AttachGripLoadedTest, ResultDoesNotDependOnVelocity) {
    PlayerState zero_velocity;
    zero_velocity.body.structure_supported = true;
    zero_velocity.body.attach_normal = Vec3<double>{0.0, 0.0, 0.0};  // loaded case

    PlayerState fast_velocity = zero_velocity;
    fast_velocity.body.velocity = Vec3<ExactSpeed>{5000 * mm / s, -3000 * mm / s, 200 * mm / s};

    EXPECT_EQ(attachGripLoaded(zero_velocity), attachGripLoaded(fast_velocity));
    EXPECT_TRUE(attachGripLoaded(fast_velocity));
}

}  // namespace
}  // namespace unbound
