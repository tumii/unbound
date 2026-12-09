/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// End to end: a manifest sun with every key set and a star level between 0 and 1 survive
// parse, bake, save and load, and the 3D sky reads them back through sunDisc and drawsStars.
#include <gtest/gtest.h>

#include <array>
#include <cmath>
#include <cstdlib>
#include <string>

#include "src/unbound/render/sky.hpp"
#include "src/unbound/world/map_compile_lib.hpp"
#include "src/unbound/world/map_data.hpp"

namespace unbound {
namespace {

TEST(SkyLightKeysSmokeTest, AnAuthoredSunAndStarLevelReachTheDrawnSky) {
    std::string const text = R"json({ "cell_size_mm": 4000,
      "layers": [ { "heightmap": "l.png", "z_zero_mm": 0, "z_step_mm": 1 } ],
      "skybox": { "equirect": "sky.jpg", "face_size": 64, "stars": 0.4,
                  "sun": { "azimuth_deg": 30, "elevation_deg": 35, "diameter_deg": 2.5,
                           "color": [0.85, 0.9, 1.0], "intensity": 0.7, "ambient": 0.6 } } })json";
    ManifestSpec const spec = parseManifest(text);

    LayerImage layer;
    layer.width = 2;
    layer.height = 2;
    layer.samples = {0, 0, 0, 0};
    SkyboxImage sky;
    sky.width = 4;
    sky.height = 2;
    sky.rgba.assign(4 * 2 * 4, 128);
    GameMap const baked = bakeMap(spec, {layer}, sky);

    char const* dir = std::getenv("TEST_TMPDIR");
    std::string const path = std::string(dir != nullptr ? dir : ".") + "/sky_keys_smoke.map.ubd";
    saveMap(baked, path);
    GameMap const loaded = loadMap(path);

    EXPECT_FLOAT_EQ(loaded.skybox.stars, 0.4f);
    EXPECT_TRUE(render::drawsStars(loaded));

    ASSERT_TRUE(loaded.skybox.sun.has_value());
    SkySun const& sun = *loaded.skybox.sun;
    std::array<float, 3> const pale{0.85f, 0.9f, 1.0f};
    for (int c = 0; c < 3; ++c) EXPECT_FLOAT_EQ(sun.color[c], pale[c]) << c;
    EXPECT_FLOAT_EQ(sun.intensity, 0.7f);
    EXPECT_FLOAT_EQ(sun.ambient, 0.6f);
    EXPECT_GT(sun.diameter_rad, k_default_sun_diameter_deg * 3.14159265358979323846 / 180.0);

    auto const disc = render::sunDisc(loaded);
    ASSERT_TRUE(disc.has_value());
    EXPECT_EQ(disc->color, sun.color);
    EXPECT_NEAR(disc->sin_radius, std::sin(sun.diameter_rad / 2.0), 1e-6);
    EXPECT_EQ(disc->direction, render::sunDirection(sun));
}

}  // namespace
}  // namespace unbound
