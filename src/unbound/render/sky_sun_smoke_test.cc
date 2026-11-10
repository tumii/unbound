// End to end: a manifest sun is parsed, oriented at bake, saved, loaded and turned into the disc
// the skybox pass draws.
#include <gtest/gtest.h>

#include <cmath>
#include <cstdlib>
#include <string>

#include "src/unbound/render/sky.hpp"
#include "src/unbound/world/map_compile_lib.hpp"
#include "src/unbound/world/map_data.hpp"

namespace unbound::render {
namespace {

constexpr double k_pi = 3.14159265358979323846;

TEST(SkySunSmoke, AManifestSunSurvivesParseBakeSaveLoadAndPointsTheDisc) {
    std::string const text = R"json({ "cell_size_mm": 4000, "flip_x": true,
      "rotate_quarter_turns": 1,
      "layers": [ { "heightmap": "l.png", "z_zero_mm": 0, "z_step_mm": 1 } ],
      "skybox": { "equirect": "sky.jpg", "face_size": 64, "stars": false,
                  "sun": { "azimuth_deg": 25, "elevation_deg": 40 } } })json";
    ManifestSpec const spec = parseManifest(text);

    LayerImage layer;
    layer.width = 2;
    layer.height = 2;
    layer.samples.assign(4, 0);
    SkyboxImage sky;
    sky.width = 4;
    sky.height = 2;
    sky.rgba.assign(4 * 2 * 4, 128);
    GameMap const baked = bakeMap(spec, {layer}, {}, sky);

    char const* dir = std::getenv("TEST_TMPDIR");
    std::string const path = std::string(dir != nullptr ? dir : ".") + "/sky_sun_smoke.fpsmap";
    saveMap(baked, path);
    GameMap const loaded = loadMap(path);

    auto const disc = sunDisc(loaded);
    ASSERT_TRUE(disc.has_value());
    double const a = orientedAzimuthRad(25.0 * k_pi / 180.0, true, 1);
    double const e = 40.0 * k_pi / 180.0;
    EXPECT_NEAR(disc->direction[0], std::cos(e) * std::cos(a), 1e-6);
    EXPECT_NEAR(disc->direction[1], std::cos(e) * std::sin(a), 1e-6);
    EXPECT_NEAR(disc->direction[2], std::sin(e), 1e-6);
}

}  // namespace
}  // namespace unbound::render
