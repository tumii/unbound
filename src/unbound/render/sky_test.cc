#include "src/unbound/render/sky.hpp"

#include <gtest/gtest.h>

#include <cstdint>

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

GameMap withStars(bool stars) {
    GameMap map;
    map.skybox.stars = stars;
    return map;
}

GameMap withSkyAndStars(bool stars) {
    GameMap map = withSky(LayerRgba{0.1f, 0.1f, 0.1f, 1.0f});
    map.skybox.stars = stars;
    return map;
}

TEST(SkyTest, AMapWithASkyColourDrawsNoStarsOrSkyboxEvenWithStarsOn) {
    GameMap const map = withSkyAndStars(true);
    EXPECT_FALSE(drawsStars(map));
    EXPECT_FALSE(drawsSkybox(map));
}

TEST(SkyTest, AMapWithASkyColourAndStarsOffDrawsNoStarsOrSkybox) {
    GameMap const map = withSkyAndStars(false);
    EXPECT_FALSE(drawsStars(map));
    EXPECT_FALSE(drawsSkybox(map));
}

TEST(SkyTest, AMapWithoutASkyColourDrawsStarsAndSkybox) {
    GameMap const map = withStars(true);
    EXPECT_TRUE(drawsStars(map));
    EXPECT_TRUE(drawsSkybox(map));
}

TEST(SkyTest, AMapWithStarsOffDrawsTheSkyboxButNoStars) {
    GameMap const map = withStars(false);
    EXPECT_FALSE(drawsStars(map));
    EXPECT_TRUE(drawsSkybox(map));
}

TEST(SkyTest, ADefaultMapDrawsStars) { EXPECT_TRUE(drawsStars(GameMap{})); }

TEST(SkyTest, DrawsStarsDoesNotDependOnFaceSize) {
    GameMap without = withStars(true);
    without.skybox.face_size = 0;
    GameMap with = withStars(true);
    with.skybox.face_size = 4;
    with.skybox.rgba.assign(6u * 4u * 4u * 4u, 128);
    EXPECT_TRUE(drawsStars(without));
    EXPECT_TRUE(drawsStars(with));
    without.skybox.stars = false;
    with.skybox.stars = false;
    EXPECT_FALSE(drawsStars(without));
    EXPECT_FALSE(drawsStars(with));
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
