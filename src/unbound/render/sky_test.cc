#include "src/unbound/render/sky.hpp"

#include <gtest/gtest.h>

#include "src/unbound/world/map_data.hpp"
#include "unbound/structure/layer_style.hpp"

namespace unbound::render {
namespace {

GameMap withSky(LayerRgba const& sky) {
    GameMap map;
    map.sky_color = sky;
    return map;
}

TEST(SkyTest, AMapWithASkyColourIsClearedToIt) {
    LayerRgba const sky{0.25f, 0.5f, 0.75f, 1.0f};
    SDL_FColor const clear = skyClearColor(withSky(sky));
    EXPECT_FLOAT_EQ(clear.r, sky.r);
    EXPECT_FLOAT_EQ(clear.g, sky.g);
    EXPECT_FLOAT_EQ(clear.b, sky.b);
    EXPECT_FLOAT_EQ(clear.a, sky.a);
}

TEST(SkyTest, AMapWithASkyColourDrawsNoStarsOrSkybox) {
    EXPECT_FALSE(drawsStarsAndSkybox(withSky(LayerRgba{0.1f, 0.1f, 0.1f, 1.0f})));
}

TEST(SkyTest, AMapWithoutASkyColourDrawsStarsAndSkybox) {
    EXPECT_TRUE(drawsStarsAndSkybox(GameMap{}));
}

// Without a sky colour the clear colour is one fixed default, whatever else the map carries.
TEST(SkyTest, AMapWithoutASkyColourKeepsOneDefaultClearColour) {
    GameMap other;
    other.width_m = 300.0;
    other.depth_m = 200.0;
    SDL_FColor const a = skyClearColor(GameMap{});
    SDL_FColor const b = skyClearColor(other);
    EXPECT_FLOAT_EQ(a.r, b.r);
    EXPECT_FLOAT_EQ(a.g, b.g);
    EXPECT_FLOAT_EQ(a.b, b.b);
    EXPECT_FLOAT_EQ(a.a, b.a);
    SDL_FColor const set = skyClearColor(withSky(LayerRgba{0.9f, 0.0f, 0.0f, 1.0f}));
    EXPECT_NE(a.r, set.r);
}

}  // namespace
}  // namespace unbound::render
