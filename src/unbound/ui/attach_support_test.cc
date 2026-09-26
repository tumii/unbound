#include "src/unbound/ui/attach_support.hpp"

#include <gtest/gtest.h>

namespace unbound::ui {
namespace {

TEST(IsFaceGripLoaded, NeitherLatchSetIsFalse) {
    unbound::PlayerState state;
    EXPECT_FALSE(isFaceGripLoaded(state));
}

TEST(IsFaceGripLoaded, StructureLatchOnAShallowFaceIsUnloaded) {
    unbound::PlayerState state;
    state.body.structure_supported = true;
    state.body.attach_normal = unbound::Vec3<double>{0.0, 0.0, 1.0};  // flat roof: no grip
    EXPECT_FALSE(isFaceGripLoaded(state));
}

TEST(IsFaceGripLoaded, StructureLatchOnAVerticalFaceIsLoaded) {
    unbound::PlayerState state;
    state.body.structure_supported = true;
    state.body.attach_normal = unbound::Vec3<double>{1.0, 0.0, 0.0};  // plumb wall: full preload
    EXPECT_TRUE(isFaceGripLoaded(state));
}

TEST(IsFaceGripLoaded, WallLatchOnAVerticalFaceIsLoaded) {
    unbound::PlayerState state;
    state.body.wall_supported = true;
    state.body.attach_normal = unbound::Vec3<double>{0.0, 1.0, 0.0};  // plumb shaft wall
    EXPECT_TRUE(isFaceGripLoaded(state));
}

}  // namespace
}  // namespace unbound::ui
