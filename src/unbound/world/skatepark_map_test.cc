// The baked maps/skatepark.fpsmap, checked as relations against its documented layout.
#include "gtest/gtest.h"
#include "src/unbound/world/map_data.hpp"

namespace unbound {
namespace {

GameMap const& skateparkMap() {
    static GameMap const k_map = loadMap("maps/skatepark.fpsmap");
    return k_map;
}

TEST(SkateparkMapTest, LoadsWithThreeLayersAndTwoFlags) {
    GameMap const& map = skateparkMap();
    EXPECT_EQ(map.layers.size(), 3u);
    EXPECT_EQ(map.objectives.size(), 2u);
}

}  // namespace
}  // namespace unbound
