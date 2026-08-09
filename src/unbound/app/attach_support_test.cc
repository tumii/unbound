#include "src/unbound/app/attach_support.hpp"

#include <gtest/gtest.h>

namespace unbound::app {
namespace {

TEST(IsFaceSupported, NeitherLatchSetIsFalse) {
    unbound::PlayerState state;
    EXPECT_FALSE(isFaceSupported(state));
}

TEST(IsFaceSupported, StructureLatchAlone) {
    unbound::PlayerState state;
    state.structure_supported = true;
    EXPECT_TRUE(isFaceSupported(state));
}

TEST(IsFaceSupported, WallLatchAlone) {
    unbound::PlayerState state;
    state.wall_supported = true;
    EXPECT_TRUE(isFaceSupported(state));
}

}  // namespace
}  // namespace unbound::app
