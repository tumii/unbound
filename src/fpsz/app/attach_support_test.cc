#include "src/fpsz/app/attach_support.hpp"

#include <gtest/gtest.h>

namespace fpsz::app {
namespace {

TEST(IsFaceSupported, NeitherLatchSetIsFalse) {
    fpsz::PlayerState state;
    EXPECT_FALSE(isFaceSupported(state));
}

TEST(IsFaceSupported, StructureLatchAlone) {
    fpsz::PlayerState state;
    state.structure_supported = true;
    EXPECT_TRUE(isFaceSupported(state));
}

TEST(IsFaceSupported, WallLatchAlone) {
    fpsz::PlayerState state;
    state.wall_supported = true;
    EXPECT_TRUE(isFaceSupported(state));
}

}  // namespace
}  // namespace fpsz::app
