/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <limits>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/world/box_section.hpp"
#include "src/unbound/world/map_compile_lib.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/map_sign.hpp"
#include "src/unbound/world/structure_contains.hpp"
#include "unbound/common/sign_content.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/game/sign_text.hpp"
#include "unbound/structure/structure_primitive.hpp"
#include "unbound/structure/structure_style.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

namespace unbound {
namespace {

constexpr double k_pi = 3.14159265358979323846;

LayerImage makeImage(std::uint32_t w, std::uint32_t h, std::vector<std::uint16_t> samples) {
    LayerImage image;
    image.width = w;
    image.height = h;
    image.samples = std::move(samples);
    return image;
}

// A spec with one LayerSource per (z_zero_mm, z_step_mm) pair.
ManifestSpec specWithLayers(double cell_mm, std::vector<std::pair<double, double>> const& zs) {
    ManifestSpec spec;
    spec.cell_size_mm = cell_mm;
    for (auto const& [z_zero, z_step] : zs) {
        LayerSource src;
        src.heightmap_path = "layer.png";
        src.z_zero_mm = z_zero;
        src.z_step_mm = z_step;
        spec.layers.push_back(src);
    }
    return spec;
}

StructurePrimitive makeBox(double cx, double cy, double cz, double yaw_rad) {
    StructurePrimitive s;
    s.kind = StructureKind::k_box;
    s.center_x_mm = cx;
    s.center_y_mm = cy;
    s.center_z_mm = cz;
    s.yaw_rad = yaw_rad;
    s.half_x_mm = 1000.0;
    s.half_y_mm = 1000.0;
    s.half_z_mm = 1000.0;
    return s;
}

void addStructure(ManifestSpec* spec, StructurePrimitive const& s, StructurePlacement placement) {
    spec->structures.push_back(s);
    spec->placements.push_back(placement);
}

std::string tempDir() {
    char const* d = std::getenv("TEST_TMPDIR");
    return std::string(d != nullptr ? d : ".");
}

// --- a hand-rolled 8-bit RGB/RGBA PNG encoder, for loadSkyboxImage's fixtures --
//
// loadHeightmapPng's own writer (writeHeightmapPng) only emits 16-bit
// grayscale, so it can't produce loadSkyboxImage's 8-bit RGB/RGBA input. This
// is a from-scratch, minimal-but-spec-correct PNG encoder (CRC32 + a
// single-block uncompressed/"stored" zlib stream, same technique
// maps/*_source/gen_*.py use via Python's zlib, just without an existing
// compressor to call) -- test-only, not a production writer.

std::uint32_t pngCrc32(std::vector<std::uint8_t> const& data) {
    std::uint32_t crc = 0xFFFFFFFFu;
    for (std::uint8_t byte : data) {
        crc ^= byte;
        for (int i = 0; i < 8; ++i) {
            std::uint32_t const mask = crc & 1u ? 0xFFFFFFFFu : 0u;
            crc = (crc >> 1) ^ (0xEDB88320u & mask);
        }
    }
    return ~crc;
}

void appendBigEndian32(std::vector<std::uint8_t>* out, std::uint32_t v) {
    out->push_back(static_cast<std::uint8_t>(v >> 24));
    out->push_back(static_cast<std::uint8_t>(v >> 16));
    out->push_back(static_cast<std::uint8_t>(v >> 8));
    out->push_back(static_cast<std::uint8_t>(v));
}

void appendPngChunk(std::vector<std::uint8_t>* out, char const* tag,
                    std::vector<std::uint8_t> const& data) {
    appendBigEndian32(out, static_cast<std::uint32_t>(data.size()));
    std::vector<std::uint8_t> body(tag, tag + 4);
    body.insert(body.end(), data.begin(), data.end());
    out->insert(out->end(), body.begin(), body.end());
    appendBigEndian32(out, pngCrc32(body));
}

// Wraps `raw` in a one-block "stored" (uncompressed) zlib stream: a valid
// deflate/zlib payload, just with no actual compression -- plenty for a tiny
// test fixture, and `raw` here is always far under the 65535-byte stored-
// block limit.
std::vector<std::uint8_t> zlibStoreUncompressed(std::vector<std::uint8_t> const& raw) {
    std::vector<std::uint8_t> out = {0x78, 0x9C};  // zlib header (CMF/FLG), mod-31 valid
    std::uint16_t const len = static_cast<std::uint16_t>(raw.size());
    out.push_back(0x01);  // BFINAL=1, BTYPE=00 (stored), rest of the byte is padding
    out.push_back(static_cast<std::uint8_t>(len & 0xFF));
    out.push_back(static_cast<std::uint8_t>(len >> 8));
    std::uint16_t const nlen = static_cast<std::uint16_t>(~len);
    out.push_back(static_cast<std::uint8_t>(nlen & 0xFF));
    out.push_back(static_cast<std::uint8_t>(nlen >> 8));
    out.insert(out.end(), raw.begin(), raw.end());
    std::uint32_t a = 1, b = 0;
    for (std::uint8_t byte : raw) {
        a = (a + byte) % 65521u;
        b = (b + a) % 65521u;
    }
    appendBigEndian32(&out, (b << 16) | a);
    return out;
}

// Writes an 8-bit PNG (channels 3 = RGB, 4 = RGBA) from `pixels`
// (width*height*channels, row-major, row 0 first -- matching PNG's own
// native top-first scanline order and thus SkyboxImage's documented
// convention).
void writeRgbaTestPng(std::string const& path, std::uint32_t w, std::uint32_t h, int channels,
                      std::vector<std::uint8_t> const& pixels) {
    std::vector<std::uint8_t> raw;
    raw.reserve(static_cast<std::size_t>(h) * (1 + static_cast<std::size_t>(w) * channels));
    for (std::uint32_t row = 0; row < h; ++row) {
        raw.push_back(0);  // filter type 0 (none)
        std::size_t const off = static_cast<std::size_t>(row) * w * channels;
        raw.insert(raw.end(), pixels.begin() + static_cast<std::ptrdiff_t>(off),
                   pixels.begin() +
                       static_cast<std::ptrdiff_t>(off + static_cast<std::size_t>(w) * channels));
    }
    std::vector<std::uint8_t> ihdr;
    appendBigEndian32(&ihdr, w);
    appendBigEndian32(&ihdr, h);
    ihdr.push_back(8);                      // bit depth
    ihdr.push_back(channels == 4 ? 6 : 2);  // color type: 6 = RGBA, 2 = RGB
    ihdr.push_back(0);
    ihdr.push_back(0);
    ihdr.push_back(0);

    std::vector<std::uint8_t> file = {0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A};
    appendPngChunk(&file, "IHDR", ihdr);
    appendPngChunk(&file, "IDAT", zlibStoreUncompressed(raw));
    appendPngChunk(&file, "IEND", {});

    std::ofstream out(path, std::ios::binary);
    out.write(reinterpret_cast<char const*>(file.data()),
              static_cast<std::streamsize>(file.size()));
}

// --- bake: height decode -----------------------------------------------------

TEST(MapCompileBake, HeightDecodeIsExactAffine) {
    // px 0 and larger decode to exactly z_zero_mm + px*z_step_mm; the stored
    // float is float(mm/1000), so compare against that exact value.
    std::uint32_t const w = 2, h = 2;
    std::vector<std::uint16_t> samples = {0, 100, 200, 300};
    ManifestSpec const spec = specWithLayers(4000.0, {{-20000.0, 2.0}});
    GameMap const map = bakeMap(spec, {makeImage(w, h, samples)});

    MapLayer const& layer = map.layers.at(0);
    for (std::size_t i = 0; i < samples.size(); ++i) {
        double const expected_mm = -20000.0 + static_cast<double>(samples[i]) * 2.0;
        EXPECT_FLOAT_EQ(layer.heights_m[i], static_cast<float>(expected_mm / 1000.0));
    }
}

TEST(MapCompileBake, Layer0ZeroPixelIsHeightNotHole) {
    ManifestSpec const spec = specWithLayers(4000.0, {{5000.0, 3.0}});
    GameMap const map = bakeMap(spec, {makeImage(2, 2, {0, 10, 20, 30})});
    EXPECT_TRUE(std::isfinite(map.layers.at(0).heights_m[0]));
    EXPECT_FLOAT_EQ(map.layers.at(0).heights_m[0], 5.0f);
}

// --- bake: normals -----------------------------------------------------------

TEST(MapCompileBake, InclinedPlaneNormalMatchesAnalytic) {
    // Height rises linearly along +x (px = 100 + ix*10). A linear field is
    // reproduced exactly by central (and one-sided edge) differences, so every
    // baked normal must equal the analytic normal of the plane.
    std::uint32_t const w = 5, h = 4;
    std::vector<std::uint16_t> samples(static_cast<std::size_t>(w) * h);
    for (std::uint32_t iy = 0; iy < h; ++iy) {
        for (std::uint32_t ix = 0; ix < w; ++ix) {
            samples[iy * w + ix] = static_cast<std::uint16_t>(100 + ix * 10);
        }
    }
    ManifestSpec const spec = specWithLayers(4000.0, {{0.0, 2.0}});
    GameMap const map = bakeMap(spec, {makeImage(w, h, samples)});

    double const slope = 10.0 * 2.0 / 4000.0;  // (px step * z_step) / cell, mm/mm
    double const len = std::sqrt(slope * slope + 1.0);
    float const nx = static_cast<float>(-slope / len);
    float const nz = static_cast<float>(1.0 / len);

    MapLayer const& layer = map.layers.at(0);
    for (std::size_t i = 0; i < samples.size(); ++i) {
        EXPECT_NEAR(layer.normals_xyz_m[i * 3 + 0], nx, 1e-6f);
        EXPECT_NEAR(layer.normals_xyz_m[i * 3 + 1], 0.0f, 1e-6f);
        EXPECT_NEAR(layer.normals_xyz_m[i * 3 + 2], nz, 1e-6f);
    }
}

// --- bake: extent ------------------------------------------------------------

TEST(MapCompileBake, ExtentIsFencePost) {
    ManifestSpec const spec = specWithLayers(4000.0, {{0.0, 1.0}});
    GameMap const map = bakeMap(spec, {makeImage(5, 3, std::vector<std::uint16_t>(15, 1))});
    EXPECT_DOUBLE_EQ(map.cell_size_m, 4.0);
    EXPECT_DOUBLE_EQ(map.width_m, 16.0);  // (5 - 1) * 4 m
    EXPECT_DOUBLE_EQ(map.depth_m, 8.0);   // (3 - 1) * 4 m
}

// --- bake: multi-layer stacks ------------------------------------------------

TEST(MapCompileBake, RejectsDanglingCeiling) {
    // Two layers: one lone layer past 0 does not form a ceiling/ground pair.
    ManifestSpec const spec = specWithLayers(4000.0, {{0.0, 1.0}, {1000.0, 1.0}});
    std::vector<LayerImage> images = {
        makeImage(2, 2, {10, 10, 10, 10}),
        makeImage(2, 2, {50, 50, 50, 50}),
    };
    EXPECT_THROW(bakeMap(spec, images), std::runtime_error);
}

TEST(MapCompileBake, RejectsMismatchedLayerDimensions) {
    ManifestSpec const spec = specWithLayers(4000.0, {{0.0, 1.0}, {1000.0, 1.0}, {2000.0, 1.0}});
    std::vector<LayerImage> images = {
        makeImage(2, 2, {10, 10, 10, 10}),
        makeImage(3, 2, {50, 50, 50, 50, 50, 50}),  // wrong width
        makeImage(2, 2, {50, 50, 50, 50}),
    };
    EXPECT_THROW(bakeMap(spec, images), std::runtime_error);
}

// --- bake: layer stacking ----------------------------------------------------

// Two layers meeting is how a cavern closes with rock instead of a wall ring, so
// coincident heights bake.
TEST(MapCompileLayers, TouchingLayersBake) {
    ManifestSpec const spec = specWithLayers(4000.0, {{0.0, 1.0}, {0.0, 1.0}, {2000.0, 1.0}});
    std::vector<LayerImage> const images = {
        makeImage(2, 2, {100, 100, 100, 100}),
        makeImage(2, 2, {100, 100, 200, 300}),  // pixels 0 and 1 sit exactly on the floor
        makeImage(2, 2, {500, 500, 500, 500}),
    };
    GameMap const map = bakeMap(spec, images);
    ASSERT_EQ(map.layers.size(), 3u);
    EXPECT_FLOAT_EQ(map.layers[1].heights_m[0], map.layers[0].heights_m[0]);
}

// A layer authored BELOW the one under it inverts the sim's support/ceiling
// pair, and nothing downstream can tell that from a legal stack -- so it fails
// at the seam, the way a non-vertical wall record does.
TEST(MapCompileLayers, ALayerDippingBelowTheOneBeneathItFailsBake) {
    ManifestSpec const spec = specWithLayers(4000.0, {{0.0, 1.0}, {0.0, 1.0}, {2000.0, 1.0}});
    std::vector<LayerImage> const images = {
        makeImage(2, 2, {100, 100, 100, 100}),
        makeImage(2, 2, {100, 100, 100, 50}),  // one pixel 50 mm under the floor
        makeImage(2, 2, {500, 500, 500, 500}),
    };
    EXPECT_THROW(bakeMap(spec, images), std::runtime_error);
}

// --- converging faces: closing a cavern with terrain ------------------------

// A cavern ceiling curving DOWN to meet the floor rather than ending at a
// vertical wall (a region's job, see world/region.hpp -- the compiler has
// nothing to say about the vertical face itself). Nothing in the format
// relates layer 1 to layer 0, so the slab's own pairing rules are untouched:
// the touching column is an ordinary surface on
// every layer.
TEST(MapCompileConverging, CeilingDescendingOntoTheFloorStillSatisfiesEveryPairing) {
    std::vector<std::uint16_t> floor(25, 100);
    std::vector<std::uint16_t> top(25, 600);
    // Ceiling ramps 500 -> 100 across the columns, meeting the floor at the last.
    std::vector<std::uint16_t> ceiling(25, 0);
    std::uint16_t const ramp[5] = {500, 400, 300, 200, 100};
    for (std::size_t i = 0; i < 25; ++i) ceiling[i] = ramp[i % 5];

    ManifestSpec const spec = specWithLayers(4000.0, {{0.0, 1.0}, {0.0, 1.0}, {0.0, 1.0}});
    GameMap const map =
        bakeMap(spec, {makeImage(5, 5, floor), makeImage(5, 5, ceiling), makeImage(5, 5, top)});

    ASSERT_EQ(map.layers.size(), 3u);
    // The columns where the ceiling has landed on the floor: same height, both
    // ordinary up-facing surfaces, and the compiler has nothing to say about it.
    for (std::size_t i = 4; i < 25; i += 5) {
        EXPECT_FLOAT_EQ(map.layers[1].heights_m[i], map.layers[0].heights_m[i]) << i;
        EXPECT_GT(map.layers[1].normals_xyz_m[i * 3 + 2], 0.0f) << i;
    }
}

// Heights are total: a ceiling authored all the way down to pixel 0 (and
// so to a decoded height of 0) is a plain surface with a finite height.
TEST(MapCompileConverging, CeilingAtPixelZeroIsASurfaceNotAHole) {
    std::vector<std::uint16_t> const floor(25, 0);
    std::vector<std::uint16_t> ceiling(25, 500);
    std::vector<std::uint16_t> const top(25, 600);
    ceiling[7] = 0;  // "descend to meet the floor at z = 0"

    ManifestSpec const spec = specWithLayers(4000.0, {{0.0, 1.0}, {0.0, 1.0}, {0.0, 1.0}});
    GameMap const map =
        bakeMap(spec, {makeImage(5, 5, floor), makeImage(5, 5, ceiling), makeImage(5, 5, top)});
    EXPECT_TRUE(std::isfinite(map.layers[1].heights_m[7]));
    EXPECT_FLOAT_EQ(map.layers[1].heights_m[7], map.layers[0].heights_m[7]);
}

// --- parse: structures round-trip -------------------------------------------

constexpr char const* k_manifest = R"json(
{
  "name": "fixture",
  "cell_size_mm": 4000,
  "layers": [ { "heightmap": "ground0.png", "z_zero_mm": -20000, "z_step_mm": 2 } ],
  "structures": [
    { "kind": "wedge", "center_mm": [10000, 20000, 0], "yaw_deg": 45.0,
      "half_mm": [4500, 1500, 3600] },
    { "kind": "arc", "center_mm": [0, 50000, 16000], "yaw_deg": 0.0, "radius_mm": 2000,
      "sweep_start_deg": -90.0, "sweep_deg": 90.0, "length_mm": 30000, "concave": true,
      "thickness_mm": 300, "edge": "rounded" }
  ]
}
)json";

TEST(MapCompileParse, RoundTripsFieldsAndConvertsAngles) {
    ManifestSpec const spec = parseManifest(k_manifest);
    EXPECT_EQ(spec.name, "fixture");
    EXPECT_DOUBLE_EQ(spec.cell_size_mm, 4000.0);
    EXPECT_EQ(spec.mirror, MirrorMode::k_none);

    ASSERT_EQ(spec.layers.size(), 1u);
    EXPECT_EQ(spec.layers[0].heightmap_path, "ground0.png");
    EXPECT_DOUBLE_EQ(spec.layers[0].z_zero_mm, -20000.0);
    EXPECT_DOUBLE_EQ(spec.layers[0].z_step_mm, 2.0);

    ASSERT_EQ(spec.structures.size(), 2u);
    StructurePrimitive const& wedge = spec.structures[0];
    EXPECT_EQ(wedge.kind, StructureKind::k_wedge);
    EXPECT_DOUBLE_EQ(wedge.center_x_mm, 10000.0);
    EXPECT_DOUBLE_EQ(wedge.center_y_mm, 20000.0);
    EXPECT_NEAR(wedge.yaw_rad, 45.0 * k_pi / 180.0, 1e-12);
    EXPECT_DOUBLE_EQ(wedge.half_x_mm, 4500.0);
    EXPECT_DOUBLE_EQ(wedge.half_z_mm, 3600.0);

    StructurePrimitive const& arc = spec.structures[1];
    EXPECT_EQ(arc.kind, StructureKind::k_arc);
    EXPECT_DOUBLE_EQ(arc.radius_mm, 2000.0);
    EXPECT_NEAR(arc.sweep_start_rad, -90.0 * k_pi / 180.0, 1e-12);
    EXPECT_NEAR(arc.sweep_rad, 90.0 * k_pi / 180.0, 1e-12);
    EXPECT_DOUBLE_EQ(arc.length_mm, 30000.0);
    EXPECT_TRUE(arc.arc_concave);
    EXPECT_DOUBLE_EQ(arc.thickness_mm, 300.0);
    EXPECT_EQ(arc.arc_edge, ArcEdge::k_rounded);
}

TEST(MapCompileParse, AppliesStructureDefaults) {
    // An arc with only its required fields keeps the primitive defaults.
    constexpr char const* k_text = R"json(
    { "cell_size_mm": 1000,
      "layers": [ { "heightmap": "l.png", "z_zero_mm": 0, "z_step_mm": 1 } ],
      "structures": [
        { "kind": "arc", "center_mm": [0, 0, 0], "radius_mm": 1000, "sweep_deg": 180.0,
          "length_mm": 5000 } ] })json";
    ManifestSpec const spec = parseManifest(k_text);
    ASSERT_EQ(spec.structures.size(), 1u);
    StructurePrimitive const& arc = spec.structures[0];
    EXPECT_DOUBLE_EQ(arc.yaw_rad, 0.0);
    EXPECT_DOUBLE_EQ(arc.sweep_start_rad, 0.0);
    EXPECT_TRUE(arc.arc_concave);
    EXPECT_DOUBLE_EQ(arc.thickness_mm, 300.0);
    EXPECT_EQ(arc.arc_edge, ArcEdge::k_straight);
    ASSERT_EQ(spec.placements.size(), 1u);
    EXPECT_FALSE(spec.placements[0].ground_relative);
    EXPECT_TRUE(spec.placements[0].mirror);
    EXPECT_TRUE(spec.structure_style == StructureStyle{});
    EXPECT_FALSE(spec.placements[0].fill_color.has_value());
    EXPECT_FALSE(spec.placements[0].grid_color.has_value());
    EXPECT_FALSE(spec.placements[0].outline_color.has_value());
}

// --- parse: rejections -------------------------------------------------------

TEST(MapCompileParse, RejectsUnknownKind) {
    constexpr char const* k_text = R"json(
    { "cell_size_mm": 1000, "layers": [ { "heightmap": "l.png", "z_zero_mm": 0, "z_step_mm": 1 } ],
      "structures": [ { "kind": "sphere", "center_mm": [0,0,0] } ] })json";
    EXPECT_THROW(parseManifest(k_text), std::runtime_error);
}

TEST(MapCompileParse, RejectsMissingRequiredField) {
    constexpr char const* k_text =
        R"json({ "layers": [ { "heightmap": "l.png", "z_zero_mm": 0, "z_step_mm": 1 } ] })json";
    EXPECT_THROW(parseManifest(k_text), std::runtime_error);  // no cell_size_mm
}

TEST(MapCompileParse, RejectsFractionalScale) {
    constexpr char const* k_text =
        R"json({ "cell_size_mm": 4000.5,
                 "layers": [ { "heightmap": "l.png", "z_zero_mm": 0, "z_step_mm": 1 } ] })json";
    EXPECT_THROW(parseManifest(k_text), std::runtime_error);
}

// --- parse: fractional layer decode parameters -------------------------------

// T2 heights decode at z_step_mm 31.25 (U16/32 m), a
// non-integer millimetre step; whole-mm manifests (every pre-existing map)
// must keep parsing to the exact same doubles they always did.
TEST(MapCompileParse, AcceptsFractionalZStepAndZeroAlongsideWholeMm) {
    constexpr char const* k_text = R"json(
    { "cell_size_mm": 8000,
      "layers": [
        { "heightmap": "a.png", "z_zero_mm": 0, "z_step_mm": 31.25 },
        { "heightmap": "b.png", "z_zero_mm": -20000, "z_step_mm": 2 }
      ] })json";
    ManifestSpec const spec = parseManifest(k_text);
    ASSERT_EQ(spec.layers.size(), 2u);
    EXPECT_DOUBLE_EQ(spec.layers[0].z_step_mm, 31.25);
    EXPECT_DOUBLE_EQ(spec.layers[0].z_zero_mm, 0.0);
    EXPECT_DOUBLE_EQ(spec.layers[1].z_step_mm, 2.0);
    EXPECT_DOUBLE_EQ(spec.layers[1].z_zero_mm, -20000.0);
}

// --- parse: skybox -------------------------------------------------------------

TEST(MapCompileParse, SkyboxAbsentByDefault) {
    ManifestSpec const spec = parseManifest(k_manifest);  // k_manifest has no "skybox" key
    EXPECT_FALSE(spec.skybox.has_value());
}

TEST(MapCompileParse, ParsesSkyboxEquirectAndDefaults) {
    constexpr char const* k_text = R"json(
    { "cell_size_mm": 1000,
      "layers": [ { "heightmap": "l.png", "z_zero_mm": 0, "z_step_mm": 1 } ],
      "skybox": { "equirect": "sky/foo.jpg" } })json";
    ManifestSpec const spec = parseManifest(k_text);
    ASSERT_TRUE(spec.skybox.has_value());
    EXPECT_EQ(spec.skybox->equirect_path, "sky/foo.jpg");
    EXPECT_EQ(spec.skybox->face_size, 512u);
    EXPECT_DOUBLE_EQ(spec.skybox->yaw_deg, 0.0);
}

TEST(MapCompileParse, ParsesSkyboxExplicitFaceSizeAndYaw) {
    constexpr char const* k_text = R"json(
    { "cell_size_mm": 1000,
      "layers": [ { "heightmap": "l.png", "z_zero_mm": 0, "z_step_mm": 1 } ],
      "skybox": { "equirect": "sky/foo.jpg", "face_size": 256, "yaw_deg": 33.5 } })json";
    ManifestSpec const spec = parseManifest(k_text);
    ASSERT_TRUE(spec.skybox.has_value());
    EXPECT_EQ(spec.skybox->face_size, 256u);
    EXPECT_DOUBLE_EQ(spec.skybox->yaw_deg, 33.5);
}

TEST(MapCompileParse, RejectsSkyboxMissingEquirect) {
    constexpr char const* k_text = R"json(
    { "cell_size_mm": 1000,
      "layers": [ { "heightmap": "l.png", "z_zero_mm": 0, "z_step_mm": 1 } ],
      "skybox": { "face_size": 512 } })json";
    EXPECT_THROW(parseManifest(k_text), std::runtime_error);
}

TEST(MapCompileParse, RejectsSkyboxUnknownKey) {
    constexpr char const* k_text = R"json(
    { "cell_size_mm": 1000,
      "layers": [ { "heightmap": "l.png", "z_zero_mm": 0, "z_step_mm": 1 } ],
      "skybox": { "equirect": "sky/foo.jpg", "bogus": 1 } })json";
    EXPECT_THROW(parseManifest(k_text), std::runtime_error);
}

TEST(MapCompileParse, RejectsSkyboxFaceSizeNotPowerOfTwo) {
    constexpr char const* k_text = R"json(
    { "cell_size_mm": 1000,
      "layers": [ { "heightmap": "l.png", "z_zero_mm": 0, "z_step_mm": 1 } ],
      "skybox": { "equirect": "sky/foo.jpg", "face_size": 100 } })json";
    EXPECT_THROW(parseManifest(k_text), std::runtime_error);
}

TEST(MapCompileParse, RejectsSkyboxFaceSizeZero) {
    constexpr char const* k_text = R"json(
    { "cell_size_mm": 1000,
      "layers": [ { "heightmap": "l.png", "z_zero_mm": 0, "z_step_mm": 1 } ],
      "skybox": { "equirect": "sky/foo.jpg", "face_size": 0 } })json";
    EXPECT_THROW(parseManifest(k_text), std::runtime_error);
}

TEST(MapCompileParse, RejectsSkyboxFaceSizeAboveMax) {
    constexpr char const* k_text = R"json(
    { "cell_size_mm": 1000,
      "layers": [ { "heightmap": "l.png", "z_zero_mm": 0, "z_step_mm": 1 } ],
      "skybox": { "equirect": "sky/foo.jpg", "face_size": 4096 } })json";
    EXPECT_THROW(parseManifest(k_text), std::runtime_error);
}

// --- parse: layer colours + bake-time orientation ----------------------------

TEST(MapCompileParse, LayerWithoutColourKeysKeepsDefaultStyle) {
    ManifestSpec const spec = parseManifest(k_manifest);  // k_manifest carries no colour keys
    ASSERT_FALSE(spec.layers.empty());
    EXPECT_TRUE(spec.layers[0].style == LayerStyle{});
}

TEST(MapCompileParse, ParsesLayerColourKeys) {
    constexpr char const* k_text = R"json(
    { "cell_size_mm": 1000,
      "layers": [ { "heightmap": "l.png", "z_zero_mm": 0, "z_step_mm": 1,
                    "fill_color": [0.1, 0.2, 0.3, 0.4],
                    "grid_color": [0.5, 0.6, 0.7, 0.8],
                    "height_line_color": [0.15, 0.25, 0.35, 0.45] } ] })json";
    ManifestSpec const spec = parseManifest(k_text);
    ASSERT_EQ(spec.layers.size(), 1u);
    LayerStyle const& style = spec.layers[0].style;
    EXPECT_FLOAT_EQ(style.fill_color.r, 0.1f);
    EXPECT_FLOAT_EQ(style.fill_color.g, 0.2f);
    EXPECT_FLOAT_EQ(style.fill_color.b, 0.3f);
    EXPECT_FLOAT_EQ(style.fill_color.a, 0.4f);
    EXPECT_FLOAT_EQ(style.grid_color.r, 0.5f);
    EXPECT_FLOAT_EQ(style.grid_color.a, 0.8f);
    EXPECT_FLOAT_EQ(style.height_line_color.r, 0.15f);
    EXPECT_FLOAT_EQ(style.height_line_color.a, 0.45f);
}

TEST(MapCompileParse, RejectsColourArrayWrongLength) {
    constexpr char const* k_three = R"json(
    { "cell_size_mm": 1000,
      "layers": [ { "heightmap": "l.png", "z_zero_mm": 0, "z_step_mm": 1,
                    "fill_color": [0.1, 0.2, 0.3] } ] })json";
    try {
        parseManifest(k_three);
        FAIL() << "expected a rejection for a 3-element fill_color";
    } catch (std::runtime_error const& e) {
        EXPECT_NE(std::string(e.what()).find("fill_color"), std::string::npos) << e.what();
    }

    constexpr char const* k_five = R"json(
    { "cell_size_mm": 1000,
      "layers": [ { "heightmap": "l.png", "z_zero_mm": 0, "z_step_mm": 1,
                    "grid_color": [0.1, 0.2, 0.3, 0.4, 0.5] } ] })json";
    try {
        parseManifest(k_five);
        FAIL() << "expected a rejection for a 5-element grid_color";
    } catch (std::runtime_error const& e) {
        EXPECT_NE(std::string(e.what()).find("grid_color"), std::string::npos) << e.what();
    }
}

TEST(MapCompileParse, RejectsColourComponentOutOfRangeOrNonNumber) {
    constexpr char const* k_high = R"json(
    { "cell_size_mm": 1000,
      "layers": [ { "heightmap": "l.png", "z_zero_mm": 0, "z_step_mm": 1,
                    "height_line_color": [0.1, 0.2, 1.5, 0.4] } ] })json";
    try {
        parseManifest(k_high);
        FAIL() << "expected a rejection for a component above 1";
    } catch (std::runtime_error const& e) {
        EXPECT_NE(std::string(e.what()).find("height_line_color"), std::string::npos) << e.what();
    }

    constexpr char const* k_low = R"json(
    { "cell_size_mm": 1000,
      "layers": [ { "heightmap": "l.png", "z_zero_mm": 0, "z_step_mm": 1,
                    "height_line_color": [-0.1, 0.2, 0.3, 0.4] } ] })json";
    EXPECT_THROW(parseManifest(k_low), std::runtime_error);

    constexpr char const* k_nonnum = R"json(
    { "cell_size_mm": 1000,
      "layers": [ { "heightmap": "l.png", "z_zero_mm": 0, "z_step_mm": 1,
                    "fill_color": [0.1, "x", 0.3, 0.4] } ] })json";
    EXPECT_THROW(parseManifest(k_nonnum), std::runtime_error);
}

// --- parse: structure style -------------------------------------------------

TEST(MapCompileParse, ParsesTopLevelStructureColorKeys) {
    constexpr char const* k_text = R"json(
    { "cell_size_mm": 1000,
      "layers": [ { "heightmap": "l.png", "z_zero_mm": 0, "z_step_mm": 1 } ],
      "structure_fill_color": [0.1, 0.2, 0.3, 0.4],
      "structure_grid_color": [0.5, 0.6, 0.7, 0.8],
      "structure_outline_color": [0.75, 0.0, 1.0, 1.0] })json";
    ManifestSpec const spec = parseManifest(k_text);
    EXPECT_FLOAT_EQ(spec.structure_style.fill_color.r, 0.1f);
    EXPECT_FLOAT_EQ(spec.structure_style.fill_color.a, 0.4f);
    EXPECT_FLOAT_EQ(spec.structure_style.grid_color.r, 0.5f);
    EXPECT_FLOAT_EQ(spec.structure_style.grid_color.a, 0.8f);
    EXPECT_FLOAT_EQ(spec.structure_style.outline_color.r, 0.75f);
    EXPECT_FLOAT_EQ(spec.structure_style.outline_color.a, 1.0f);
}

TEST(MapCompileParse, ParsesPerStructureColorKeys) {
    constexpr char const* k_text = R"json(
    { "cell_size_mm": 1000,
      "layers": [ { "heightmap": "l.png", "z_zero_mm": 0, "z_step_mm": 1 } ],
      "structures": [
        { "kind": "box", "center_mm": [0, 0, 0], "half_mm": [1, 1, 1],
          "fill_color": [1, 0, 0, 1], "grid_color": [0, 1, 0, 1],
          "outline_color": [0, 0, 1, 1] } ] })json";
    ManifestSpec const spec = parseManifest(k_text);
    ASSERT_EQ(spec.placements.size(), 1u);
    StructurePlacement const& placement = spec.placements[0];
    ASSERT_TRUE(placement.fill_color.has_value());
    EXPECT_EQ(*placement.fill_color, (LayerRgba{1.0f, 0.0f, 0.0f, 1.0f}));
    ASSERT_TRUE(placement.grid_color.has_value());
    EXPECT_EQ(*placement.grid_color, (LayerRgba{0.0f, 1.0f, 0.0f, 1.0f}));
    ASSERT_TRUE(placement.outline_color.has_value());
    EXPECT_EQ(*placement.outline_color, (LayerRgba{0.0f, 0.0f, 1.0f, 1.0f}));
}

TEST(MapCompileParse, StructureWithOnlyOutlineColorLeavesOtherOptionalsAbsent) {
    constexpr char const* k_text = R"json(
    { "cell_size_mm": 1000,
      "layers": [ { "heightmap": "l.png", "z_zero_mm": 0, "z_step_mm": 1 } ],
      "structures": [
        { "kind": "box", "center_mm": [0, 0, 0], "half_mm": [1, 1, 1],
          "outline_color": [0.75, 0.0, 1.0, 1.0] } ] })json";
    ManifestSpec const spec = parseManifest(k_text);
    ASSERT_EQ(spec.placements.size(), 1u);
    StructurePlacement const& placement = spec.placements[0];
    EXPECT_FALSE(placement.fill_color.has_value());
    EXPECT_FALSE(placement.grid_color.has_value());
    ASSERT_TRUE(placement.outline_color.has_value());
    EXPECT_EQ(*placement.outline_color, (LayerRgba{0.75f, 0.0f, 1.0f, 1.0f}));
}

TEST(MapCompileParse, RejectsStructureStyleColorArrayWrongLength) {
    constexpr char const* k_top = R"json(
    { "cell_size_mm": 1000,
      "layers": [ { "heightmap": "l.png", "z_zero_mm": 0, "z_step_mm": 1 } ],
      "structure_fill_color": [0.1, 0.2, 0.3] })json";
    try {
        parseManifest(k_top);
        FAIL() << "expected a rejection for a 3-element structure_fill_color";
    } catch (std::runtime_error const& e) {
        EXPECT_NE(std::string(e.what()).find("structure_fill_color"), std::string::npos)
            << e.what();
    }

    constexpr char const* k_per = R"json(
    { "cell_size_mm": 1000,
      "layers": [ { "heightmap": "l.png", "z_zero_mm": 0, "z_step_mm": 1 } ],
      "structures": [ { "kind": "box", "center_mm": [0, 0, 0], "half_mm": [1, 1, 1],
                        "grid_color": [0.1, 0.2, 0.3, 0.4, 0.5] } ] })json";
    try {
        parseManifest(k_per);
        FAIL() << "expected a rejection for a 5-element structure grid_color";
    } catch (std::runtime_error const& e) {
        EXPECT_NE(std::string(e.what()).find("grid_color"), std::string::npos) << e.what();
    }
}

TEST(MapCompileParse, RejectsStructureStyleColorOutOfRangeOrNonNumberOrNonArray) {
    constexpr char const* k_high = R"json(
    { "cell_size_mm": 1000,
      "layers": [ { "heightmap": "l.png", "z_zero_mm": 0, "z_step_mm": 1 } ],
      "structure_outline_color": [0.1, 0.2, 1.5, 0.4] })json";
    try {
        parseManifest(k_high);
        FAIL() << "expected a rejection for a component above 1";
    } catch (std::runtime_error const& e) {
        EXPECT_NE(std::string(e.what()).find("structure_outline_color"), std::string::npos)
            << e.what();
    }

    constexpr char const* k_low = R"json(
    { "cell_size_mm": 1000,
      "layers": [ { "heightmap": "l.png", "z_zero_mm": 0, "z_step_mm": 1 } ],
      "structures": [ { "kind": "box", "center_mm": [0, 0, 0], "half_mm": [1, 1, 1],
                        "fill_color": [-0.1, 0.2, 0.3, 0.4] } ] })json";
    try {
        parseManifest(k_low);
        FAIL() << "expected a rejection for a component below 0";
    } catch (std::runtime_error const& e) {
        EXPECT_NE(std::string(e.what()).find("fill_color"), std::string::npos) << e.what();
    }

    constexpr char const* k_nonarray = R"json(
    { "cell_size_mm": 1000,
      "layers": [ { "heightmap": "l.png", "z_zero_mm": 0, "z_step_mm": 1 } ],
      "structure_grid_color": "purple" })json";
    EXPECT_THROW(parseManifest(k_nonarray), std::runtime_error);
}

// Completes the rejection matrix above: a non-number component and a non-array value, each named
// in the error message, for one top-level and one per-structure key (the prior test's non-array
// case only exercised the top-level key and didn't check the message).
TEST(MapCompileParse, RejectsStructureStyleNonNumberComponentOrNonArrayNamingTheKey) {
    constexpr char const* k_top_nonnum = R"json(
    { "cell_size_mm": 1000,
      "layers": [ { "heightmap": "l.png", "z_zero_mm": 0, "z_step_mm": 1 } ],
      "structure_fill_color": [0.1, "x", 0.3, 0.4] })json";
    try {
        parseManifest(k_top_nonnum);
        FAIL() << "expected a rejection for a non-number component";
    } catch (std::runtime_error const& e) {
        EXPECT_NE(std::string(e.what()).find("structure_fill_color"), std::string::npos)
            << e.what();
    }

    constexpr char const* k_per_nonnum = R"json(
    { "cell_size_mm": 1000,
      "layers": [ { "heightmap": "l.png", "z_zero_mm": 0, "z_step_mm": 1 } ],
      "structures": [ { "kind": "box", "center_mm": [0, 0, 0], "half_mm": [1, 1, 1],
                        "outline_color": [0.1, 0.2, "x", 0.4] } ] })json";
    try {
        parseManifest(k_per_nonnum);
        FAIL() << "expected a rejection for a non-number component";
    } catch (std::runtime_error const& e) {
        EXPECT_NE(std::string(e.what()).find("outline_color"), std::string::npos) << e.what();
    }

    constexpr char const* k_top_nonarray = R"json(
    { "cell_size_mm": 1000,
      "layers": [ { "heightmap": "l.png", "z_zero_mm": 0, "z_step_mm": 1 } ],
      "structure_outline_color": "purple" })json";
    try {
        parseManifest(k_top_nonarray);
        FAIL() << "expected a rejection for a non-array structure_outline_color";
    } catch (std::runtime_error const& e) {
        EXPECT_NE(std::string(e.what()).find("structure_outline_color"), std::string::npos)
            << e.what();
    }

    constexpr char const* k_per_nonarray = R"json(
    { "cell_size_mm": 1000,
      "layers": [ { "heightmap": "l.png", "z_zero_mm": 0, "z_step_mm": 1 } ],
      "structures": [ { "kind": "box", "center_mm": [0, 0, 0], "half_mm": [1, 1, 1],
                        "fill_color": 5 } ] })json";
    try {
        parseManifest(k_per_nonarray);
        FAIL() << "expected a rejection for a non-array fill_color";
    } catch (std::runtime_error const& e) {
        EXPECT_NE(std::string(e.what()).find("fill_color"), std::string::npos) << e.what();
    }
}

// --- parse: play bounds -------------------------------------------------------

TEST(MapCompileParse, PlayBoundsAbsentByDefault) {
    ManifestSpec const spec = parseManifest(k_manifest);  // k_manifest has no "play_bounds" key
    EXPECT_FALSE(spec.play_bounds.has_value());
    EXPECT_TRUE(spec.bounds_style == BoundsStyle{});
}

TEST(MapCompileParse, ParsesFullPlayBoundsObject) {
    constexpr char const* k_text = R"json(
    { "cell_size_mm": 1000,
      "layers": [ { "heightmap": "l.png", "z_zero_mm": 0, "z_step_mm": 1 } ],
      "play_bounds": { "x_mm": [-300000, 300000], "y_mm": [-250000, 250000],
                       "color": [1, 0.85, 0, 1], "grid_spacing_mm": 1000 } })json";
    ManifestSpec const spec = parseManifest(k_text);
    ASSERT_TRUE(spec.play_bounds.has_value());
    EXPECT_DOUBLE_EQ(spec.play_bounds->min_x_mm, -300000.0);
    EXPECT_DOUBLE_EQ(spec.play_bounds->max_x_mm, 300000.0);
    EXPECT_DOUBLE_EQ(spec.play_bounds->min_y_mm, -250000.0);
    EXPECT_DOUBLE_EQ(spec.play_bounds->max_y_mm, 250000.0);
    EXPECT_FLOAT_EQ(spec.bounds_style.color.r, 1.0f);
    EXPECT_FLOAT_EQ(spec.bounds_style.color.g, 0.85f);
    EXPECT_DOUBLE_EQ(spec.bounds_style.grid_spacing_mm, 1000.0);
}

TEST(MapCompileParse, RejectsPlayBoundsXWithoutY) {
    constexpr char const* k_text = R"json(
    { "cell_size_mm": 1000,
      "layers": [ { "heightmap": "l.png", "z_zero_mm": 0, "z_step_mm": 1 } ],
      "play_bounds": { "x_mm": [-1000, 1000] } })json";
    try {
        parseManifest(k_text);
        FAIL() << "expected a rejection for x_mm given without y_mm";
    } catch (std::runtime_error const& e) {
        EXPECT_NE(std::string(e.what()).find("x_mm and y_mm must be given together"),
                  std::string::npos)
            << e.what();
    }
}

TEST(MapCompileParse, RejectsPlayBoundsMinNotLessThanMax) {
    constexpr char const* k_equal = R"json(
    { "cell_size_mm": 1000,
      "layers": [ { "heightmap": "l.png", "z_zero_mm": 0, "z_step_mm": 1 } ],
      "play_bounds": { "x_mm": [5, 5], "y_mm": [-1000, 1000] } })json";
    try {
        parseManifest(k_equal);
        FAIL() << "expected a rejection for x_mm min == max";
    } catch (std::runtime_error const& e) {
        EXPECT_NE(std::string(e.what()).find("min < max"), std::string::npos) << e.what();
    }

    constexpr char const* k_reversed = R"json(
    { "cell_size_mm": 1000,
      "layers": [ { "heightmap": "l.png", "z_zero_mm": 0, "z_step_mm": 1 } ],
      "play_bounds": { "x_mm": [5, 1], "y_mm": [-1000, 1000] } })json";
    EXPECT_THROW(parseManifest(k_reversed), std::runtime_error);
}

TEST(MapCompileParse, RejectsPlayBoundsAxisWithWrongElementCount) {
    constexpr char const* k_text = R"json(
    { "cell_size_mm": 1000,
      "layers": [ { "heightmap": "l.png", "z_zero_mm": 0, "z_step_mm": 1 } ],
      "play_bounds": { "x_mm": [1, 2, 3], "y_mm": [-1000, 1000] } })json";
    try {
        parseManifest(k_text);
        FAIL() << "expected a rejection for a 3-element x_mm";
    } catch (std::runtime_error const& e) {
        EXPECT_NE(std::string(e.what()).find("expected [min, max]"), std::string::npos) << e.what();
    }
}

TEST(MapCompileParse, RejectsPlayBoundsColorOutOfRange) {
    constexpr char const* k_text = R"json(
    { "cell_size_mm": 1000,
      "layers": [ { "heightmap": "l.png", "z_zero_mm": 0, "z_step_mm": 1 } ],
      "play_bounds": { "color": [2, 0, 0, 0] } })json";
    EXPECT_THROW(parseManifest(k_text), std::runtime_error);
}

TEST(MapCompileParse, RejectsPlayBoundsNonPositiveGridSpacing) {
    constexpr char const* k_text = R"json(
    { "cell_size_mm": 1000,
      "layers": [ { "heightmap": "l.png", "z_zero_mm": 0, "z_step_mm": 1 } ],
      "play_bounds": { "grid_spacing_mm": 0 } })json";
    EXPECT_THROW(parseManifest(k_text), std::runtime_error);
}

TEST(MapCompileParse, PlayBoundsOnlyColorLeavesRectangleAbsent) {
    constexpr char const* k_text = R"json(
    { "cell_size_mm": 1000,
      "layers": [ { "heightmap": "l.png", "z_zero_mm": 0, "z_step_mm": 1 } ],
      "play_bounds": { "color": [0.2, 0.9, 1.0, 0.8] } })json";
    ManifestSpec const spec = parseManifest(k_text);
    EXPECT_FALSE(spec.play_bounds.has_value());
    EXPECT_FLOAT_EQ(spec.bounds_style.color.g, 0.9f);
}

TEST(MapCompileParse, OrientationKeysDefaultWhenAbsent) {
    ManifestSpec const spec = parseManifest(k_manifest);  // k_manifest has neither key
    EXPECT_FALSE(spec.flip_x);
    EXPECT_EQ(spec.rotate_quarter_turns, 0);
}

TEST(MapCompileParse, ParsesFlipXAndRotateQuarterTurns) {
    constexpr char const* k_text = R"json(
    { "cell_size_mm": 1000, "flip_x": true, "rotate_quarter_turns": 3,
      "layers": [ { "heightmap": "l.png", "z_zero_mm": 0, "z_step_mm": 1 } ] })json";
    ManifestSpec const spec = parseManifest(k_text);
    EXPECT_TRUE(spec.flip_x);
    EXPECT_EQ(spec.rotate_quarter_turns, 3);
}

TEST(MapCompileParse, RejectsRotateQuarterTurnsOutOfRangeOrNonInteger) {
    for (char const* value : {"4", "-1", "1.5", "\"1\""}) {
        std::string const text = std::string(R"json(
        { "cell_size_mm": 1000,
          "layers": [ { "heightmap": "l.png", "z_zero_mm": 0, "z_step_mm": 1 } ],
          "rotate_quarter_turns": )json") +
                                 value + "}";
        try {
            parseManifest(text);
            FAIL() << "expected a rejection for rotate_quarter_turns = " << value;
        } catch (std::runtime_error const& e) {
            EXPECT_NE(std::string(e.what()).find("manifest.rotate_quarter_turns"),
                      std::string::npos)
                << e.what();
        }
    }
}

TEST(MapCompileParse, RejectsNonBooleanFlipX) {
    constexpr char const* k_text = R"json(
    { "cell_size_mm": 1000, "flip_x": 1,
      "layers": [ { "heightmap": "l.png", "z_zero_mm": 0, "z_step_mm": 1 } ] })json";
    EXPECT_THROW(parseManifest(k_text), std::runtime_error);
}

// --- parse: regions ----------------------------------------------------------

constexpr char const* k_regions_manifest = R"json(
{
  "cell_size_mm": 4000,
  "layers": [
    { "heightmap": "l0.png", "z_zero_mm": 0, "z_step_mm": 1 },
    { "heightmap": "l1.png", "z_zero_mm": 0, "z_step_mm": 1 },
    { "heightmap": "l2.png", "z_zero_mm": 0, "z_step_mm": 1 }
  ],
  "regions": [
    { "shape": "circle", "sign": "void", "extent": "layer_gap", "base_layer": 1,
      "center_mm": [0, 112000], "radius_mm": 28000 },
    { "shape": "wall", "sign": "solid", "extent": "layer_offset", "base_layer": 0,
      "z_min_mm": 0, "z_max_mm": 8000,
      "from_mm": [0, -40000], "to_mm": [0, 40000], "half_width_mm": 2000 },
    { "shape": "polygon", "sign": "solid", "extent": "layer_gap", "base_layer": 0,
      "points_mm": [[10000, 10000], [40000, 10000], [40000, 50000]] }
  ]
}
)json";

TEST(MapCompileParse, RegionsParseEveryShapeSignExtent) {
    ManifestSpec const spec = parseManifest(k_regions_manifest);
    ASSERT_EQ(spec.regions.size(), 3u);

    Region const& circle = spec.regions[0];
    EXPECT_EQ(circle.shape, RegionShape::k_circle);
    EXPECT_EQ(circle.sign, RegionSign::k_void);
    EXPECT_EQ(circle.extent, RegionExtent::k_layer_gap);
    EXPECT_EQ(circle.base_layer, 1u);
    EXPECT_DOUBLE_EQ(circle.center_y_mm, 112000.0);
    EXPECT_DOUBLE_EQ(circle.radius_mm, 28000.0);

    Region const& wall = spec.regions[1];
    EXPECT_EQ(wall.shape, RegionShape::k_wall);
    EXPECT_EQ(wall.sign, RegionSign::k_solid);
    EXPECT_EQ(wall.extent, RegionExtent::k_layer_offset);
    EXPECT_DOUBLE_EQ(wall.z_min_mm, 0.0);
    EXPECT_DOUBLE_EQ(wall.z_max_mm, 8000.0);
    EXPECT_DOUBLE_EQ(wall.ay_mm, -40000.0);
    EXPECT_DOUBLE_EQ(wall.by_mm, 40000.0);
    EXPECT_DOUBLE_EQ(wall.half_width_mm, 2000.0);

    Region const& polygon = spec.regions[2];
    EXPECT_EQ(polygon.shape, RegionShape::k_polygon);
    EXPECT_EQ(polygon.sign, RegionSign::k_solid);
    ASSERT_EQ(polygon.point_count, 3u);
    ASSERT_EQ(spec.region_points.size(), 3u);
    EXPECT_DOUBLE_EQ(spec.region_points[0].x_mm, 10000.0);
    EXPECT_DOUBLE_EQ(spec.region_points[2].y_mm, 50000.0);
}

TEST(MapCompileParse, RejectsUnknownRegionShape) {
    constexpr char const* k_text = R"json(
    { "cell_size_mm": 1000, "layers": [ { "heightmap": "l.png", "z_zero_mm": 0, "z_step_mm": 1 } ],
      "regions": [ { "shape": "hexagon", "sign": "void", "extent": "layer_gap",
                     "base_layer": 0 } ] })json";
    EXPECT_THROW(parseManifest(k_text), std::runtime_error);
}

TEST(MapCompileParse, RejectsUnknownRegionSign) {
    constexpr char const* k_text = R"json(
    { "cell_size_mm": 1000, "layers": [ { "heightmap": "l.png", "z_zero_mm": 0, "z_step_mm": 1 } ],
      "regions": [ { "shape": "circle", "sign": "maybe", "extent": "layer_gap", "base_layer": 0,
                     "center_mm": [0,0], "radius_mm": 1 } ] })json";
    EXPECT_THROW(parseManifest(k_text), std::runtime_error);
}

TEST(MapCompileParse, RejectsUnknownRegionExtent) {
    constexpr char const* k_text = R"json(
    { "cell_size_mm": 1000, "layers": [ { "heightmap": "l.png", "z_zero_mm": 0, "z_step_mm": 1 } ],
      "regions": [ { "shape": "circle", "sign": "void", "extent": "orbit", "base_layer": 0,
                     "center_mm": [0,0], "radius_mm": 1 } ] })json";
    EXPECT_THROW(parseManifest(k_text), std::runtime_error);
}

// --- bake: region validation --------------------------------------------------

// A flat, hole-free 3-layer 5x5 map (floor 0, ceiling 3m, top 4m; cell 4m, so
// the map spans [-8000, 8000] mm on each axis) -- a bare slab to hang region
// validation tests on.
std::vector<LayerImage> flatSlabImages() {
    return {makeImage(5, 5, std::vector<std::uint16_t>(25, 0)),
            makeImage(5, 5, std::vector<std::uint16_t>(25, 3000)),
            makeImage(5, 5, std::vector<std::uint16_t>(25, 4000))};
}

ManifestSpec flatSlabSpec() { return specWithLayers(4000.0, {{0.0, 1.0}, {0.0, 1.0}, {0.0, 1.0}}); }

Region makeCircleRegion(double cx, double cy, double radius, RegionSign sign = RegionSign::k_void,
                        RegionExtent extent = RegionExtent::k_layer_gap,
                        std::uint32_t base_layer = 1) {
    Region r;
    r.shape = RegionShape::k_circle;
    r.sign = sign;
    r.extent = extent;
    r.base_layer = base_layer;
    r.center_x_mm = cx;
    r.center_y_mm = cy;
    r.radius_mm = radius;
    return r;
}

void addRegion(ManifestSpec* spec, Region const& r, RegionPlacement placement = {}) {
    spec->regions.push_back(r);
    spec->region_placements.push_back(placement);
}

TEST(MapCompileRegionBake, CircleShaftThroughSlabBakes) {
    ManifestSpec spec = flatSlabSpec();
    addRegion(&spec, makeCircleRegion(0.0, 0.0, 3000.0));
    GameMap const map = bakeMap(spec, flatSlabImages());
    ASSERT_EQ(map.regions.size(), 1u);
    EXPECT_FALSE(map.region_index_offsets.empty());
}

TEST(MapCompileRegionBake, RejectsBaseLayerWithNoLayerAbove) {
    ManifestSpec spec = flatSlabSpec();
    // base_layer 2 needs layer 3, which this 3-layer map doesn't have.
    addRegion(&spec,
              makeCircleRegion(0.0, 0.0, 3000.0, RegionSign::k_void, RegionExtent::k_layer_gap, 2));
    EXPECT_THROW(bakeMap(spec, flatSlabImages()), std::runtime_error);
}

TEST(MapCompileRegionBake, RejectsNonPositiveRadius) {
    ManifestSpec spec = flatSlabSpec();
    addRegion(&spec, makeCircleRegion(0.0, 0.0, 0.0));
    EXPECT_THROW(bakeMap(spec, flatSlabImages()), std::runtime_error);
}

TEST(MapCompileRegionBake, RejectsNonPositiveWallHalfWidth) {
    ManifestSpec spec = flatSlabSpec();
    Region wall;
    wall.shape = RegionShape::k_wall;
    wall.sign = RegionSign::k_solid;
    wall.extent = RegionExtent::k_layer_offset;
    wall.base_layer = 0;
    wall.z_min_mm = 0.0;
    wall.z_max_mm = 1000.0;
    wall.ax_mm = -1000.0;
    wall.bx_mm = 1000.0;
    wall.half_width_mm = 0.0;
    addRegion(&spec, wall);
    EXPECT_THROW(bakeMap(spec, flatSlabImages()), std::runtime_error);
}

TEST(MapCompileRegionBake, RejectsZMinNotLessThanZMax) {
    ManifestSpec spec = flatSlabSpec();
    Region r = makeCircleRegion(0.0, 0.0, 1000.0, RegionSign::k_void, RegionExtent::k_z_span, 0);
    r.z_min_mm = 500.0;
    r.z_max_mm = 500.0;
    addRegion(&spec, r);
    EXPECT_THROW(bakeMap(spec, flatSlabImages()), std::runtime_error);
}

TEST(MapCompileRegionBake, RejectsPolygonWithFewerThanThreePoints) {
    ManifestSpec spec = flatSlabSpec();
    Region poly;
    poly.shape = RegionShape::k_polygon;
    poly.sign = RegionSign::k_solid;
    poly.extent = RegionExtent::k_layer_gap;
    poly.base_layer = 0;
    poly.first_point = static_cast<std::uint32_t>(spec.region_points.size());
    poly.point_count = 2;
    spec.region_points.push_back({0.0, 0.0});
    spec.region_points.push_back({1000.0, 0.0});
    addRegion(&spec, poly);
    EXPECT_THROW(bakeMap(spec, flatSlabImages()), std::runtime_error);
}

TEST(MapCompileRegionBake, RejectsSelfIntersectingPolygon) {
    ManifestSpec spec = flatSlabSpec();
    Region poly;
    poly.shape = RegionShape::k_polygon;
    poly.sign = RegionSign::k_solid;
    poly.extent = RegionExtent::k_layer_gap;
    poly.base_layer = 0;
    poly.first_point = static_cast<std::uint32_t>(spec.region_points.size());
    // A bowtie: edges (0-1) and (2-3) cross in the middle.
    spec.region_points.push_back({0.0, 0.0});
    spec.region_points.push_back({1000.0, 1000.0});
    spec.region_points.push_back({1000.0, 0.0});
    spec.region_points.push_back({0.0, 1000.0});
    poly.point_count = 4;
    addRegion(&spec, poly);
    EXPECT_THROW(bakeMap(spec, flatSlabImages()), std::runtime_error);
}

TEST(MapCompileRegionBake, AcceptsSimpleQuadPolygon) {
    ManifestSpec spec = flatSlabSpec();
    Region poly;
    poly.shape = RegionShape::k_polygon;
    poly.sign = RegionSign::k_solid;
    poly.extent = RegionExtent::k_layer_gap;
    poly.base_layer = 0;
    poly.first_point = static_cast<std::uint32_t>(spec.region_points.size());
    spec.region_points.push_back({0.0, 0.0});
    spec.region_points.push_back({1000.0, 0.0});
    spec.region_points.push_back({1000.0, 1000.0});
    spec.region_points.push_back({0.0, 1000.0});
    poly.point_count = 4;
    addRegion(&spec, poly);
    EXPECT_NO_THROW(bakeMap(spec, flatSlabImages()));
}

TEST(MapCompileRegionBake, RejectsShapeEntirelyOutsideMapExtent) {
    ManifestSpec spec = flatSlabSpec();
    addRegion(&spec, makeCircleRegion(1'000'000.0, 1'000'000.0, 500.0));
    EXPECT_THROW(bakeMap(spec, flatSlabImages()), std::runtime_error);
}

TEST(MapCompileRegionBake, WarnsOnRedundantVoidInsideVoidSameInterval) {
    ManifestSpec spec = flatSlabSpec();
    addRegion(&spec, makeCircleRegion(0.0, 0.0, 3000.0));  // outer
    addRegion(&spec, makeCircleRegion(0.0, 0.0, 1000.0));  // fully inside, same interval

    std::ostringstream warnings;
    bakeMap(spec, flatSlabImages(), std::nullopt, warnings);
    std::string const err = warnings.str();
    EXPECT_NE(err.find("redundant"), std::string::npos);
}

TEST(MapCompileRegionBake, NoWarningForVoidsInDifferentIntervals) {
    ManifestSpec spec = flatSlabSpec();
    addRegion(&spec,
              makeCircleRegion(0.0, 0.0, 3000.0, RegionSign::k_void, RegionExtent::k_layer_gap, 1));
    addRegion(&spec,
              makeCircleRegion(0.0, 0.0, 1000.0, RegionSign::k_void, RegionExtent::k_layer_gap, 0));

    std::ostringstream warnings;
    bakeMap(spec, flatSlabImages(), std::nullopt, warnings);
    std::string const err = warnings.str();
    EXPECT_EQ(err.find("redundant"), std::string::npos);
}

// --- bake: skybox --------------------------------------------------------------

SkyboxImage makeSkyImage(std::uint32_t w, std::uint32_t h, std::vector<std::uint8_t> rgba) {
    SkyboxImage img;
    img.width = w;
    img.height = h;
    img.rgba = std::move(rgba);
    return img;
}

std::uint8_t skyFacePixel(Skybox const& sky, int face_index, std::uint32_t row, std::uint32_t col,
                          int channel) {
    std::size_t const face_bytes = static_cast<std::size_t>(sky.face_size) * sky.face_size * 4;
    std::size_t const offset = static_cast<std::size_t>(face_index) * face_bytes +
                               (static_cast<std::size_t>(row) * sky.face_size + col) * 4 +
                               static_cast<std::size_t>(channel);
    return sky.rgba.at(offset);
}

TEST(MapCompileSkyboxBake, SingleColourYieldsSixSingleColourFaces) {
    std::uint32_t const w = 8, h = 4;
    std::vector<std::uint8_t> rgba(static_cast<std::size_t>(w) * h * 4);
    for (std::size_t p = 0; p < static_cast<std::size_t>(w) * h; ++p) {
        rgba[p * 4 + 0] = 200;
        rgba[p * 4 + 1] = 100;
        rgba[p * 4 + 2] = 50;
        rgba[p * 4 + 3] = 255;
    }
    Skybox const sky = bakeSkybox(makeSkyImage(w, h, rgba), 64, 0.0);

    EXPECT_EQ(sky.face_size, 64u);
    ASSERT_EQ(sky.rgba.size(), 6u * 64u * 64u * 4u);
    for (int f = 0; f < 6; ++f) {
        for (std::uint32_t row = 0; row < 64; ++row) {
            for (std::uint32_t col = 0; col < 64; ++col) {
                EXPECT_EQ(skyFacePixel(sky, f, row, col, 0), 200);
                EXPECT_EQ(skyFacePixel(sky, f, row, col, 1), 100);
                EXPECT_EQ(skyFacePixel(sky, f, row, col, 2), 50);
                EXPECT_EQ(skyFacePixel(sky, f, row, col, 3), 255);
            }
        }
    }
}

// Top-half-white/bottom-half-black equirect: +Z (zenith) reads all white,
// -Z (nadir) all black, and every side face splits white above/black below
// its own mid-row -- the header's own worked example (bakeSkybox's
// \detail). Source resolution is high (256 rows) so the transition is a
// sharp edge in v, and rows immediately adjacent to a face's own equator
// (where a side face's sampled latitude genuinely nears 0, so bilinear
// legitimately blends white and black) are excluded, matching the
// \detail's own "exact equator row aside" carve-out -- widened by a few
// rows since that blend band has nonzero width, not just the single
// mathematical row.
TEST(MapCompileSkyboxBake, TopWhiteBottomBlackMatchesZenithNadirAndSideSplit) {
    std::uint32_t const w = 4, h = 256;
    std::vector<std::uint8_t> rgba(static_cast<std::size_t>(w) * h * 4);
    for (std::uint32_t row = 0; row < h; ++row) {
        std::uint8_t const v = row < h / 2 ? 255 : 0;
        for (std::uint32_t col = 0; col < w; ++col) {
            std::size_t const p = (static_cast<std::size_t>(row) * w + col) * 4;
            rgba[p + 0] = v;
            rgba[p + 1] = v;
            rgba[p + 2] = v;
            rgba[p + 3] = 255;
        }
    }
    std::uint32_t const face_size = 64;
    std::uint32_t const equator_margin = 8;  // excludes rows [24, 40) around row 32
    Skybox const sky = bakeSkybox(makeSkyImage(w, h, rgba), face_size, 0.0);

    for (std::uint32_t row = 0; row < face_size; ++row) {
        for (std::uint32_t col = 0; col < face_size; ++col) {
            EXPECT_EQ(skyFacePixel(sky, 4, row, col, 0), 255);  // +Z: all white
            EXPECT_EQ(skyFacePixel(sky, 5, row, col, 0), 0);    // -Z: all black
        }
    }
    for (int f = 0; f < 4; ++f) {  // +X,-X,+Y,-Y
        for (std::uint32_t row = 0; row < face_size; ++row) {
            if (row + equator_margin >= face_size / 2 && row < face_size / 2 + equator_margin) {
                continue;
            }
            std::uint8_t const expected = row < face_size / 2 ? 255 : 0;
            for (std::uint32_t col = 0; col < face_size; ++col) {
                EXPECT_EQ(skyFacePixel(sky, f, row, col, 0), expected)
                    << "face " << f << " row " << row;
            }
        }
    }
}

// A narrow band centred on longitude 0 (the +X face's whole un-rotated range,
// clear of +Y's) painted red on a blue field: at yaw 0 that band is exactly
// +X's dominant colour and +Y reads pure blue; rotating yaw by +90 degrees
// swaps them, per bakeSkybox's \detail.
TEST(MapCompileSkyboxBake, YawNinetySwapsPlusXPlusYDominantColour) {
    std::uint32_t const w = 2048, h = 8;
    std::vector<std::uint8_t> rgba(static_cast<std::size_t>(w) * h * 4);
    for (std::uint32_t col = 0; col < w; ++col) {
        double const u = (static_cast<double>(col) + 0.5) / static_cast<double>(w);
        double const lon_deg = (0.5 - u) * 360.0;
        bool const red = std::abs(lon_deg) <= 45.0;
        for (std::uint32_t row = 0; row < h; ++row) {
            std::size_t const p = (static_cast<std::size_t>(row) * w + col) * 4;
            rgba[p + 0] = red ? 255 : 0;
            rgba[p + 1] = 0;
            rgba[p + 2] = red ? 0 : 255;
            rgba[p + 3] = 255;
        }
    }
    SkyboxImage const img = makeSkyImage(w, h, rgba);
    std::uint32_t const face_size = 64;
    Skybox const sky0 = bakeSkybox(img, face_size, 0.0);
    Skybox const sky90 = bakeSkybox(img, face_size, 90.0);

    auto const is_all_colour = [&](Skybox const& sky, int face, bool red) {
        for (std::uint32_t row = 0; row < face_size; ++row) {
            for (std::uint32_t col = 0; col < face_size; ++col) {
                std::uint8_t const r = skyFacePixel(sky, face, row, col, 0);
                std::uint8_t const b = skyFacePixel(sky, face, row, col, 2);
                bool const matches = red ? (r == 255 && b == 0) : (r == 0 && b == 255);
                if (!matches) return false;
            }
        }
        return true;
    };

    EXPECT_TRUE(is_all_colour(sky0, 0, true));    // +X red at yaw 0
    EXPECT_TRUE(is_all_colour(sky0, 2, false));   // +Y blue at yaw 0
    EXPECT_TRUE(is_all_colour(sky90, 0, false));  // +X blue at yaw 90 -- swapped
    EXPECT_TRUE(is_all_colour(sky90, 2, true));   // +Y red at yaw 90 -- swapped
}

// --- bake: skybox wiring (bakeMap) ----------------------------------------------

TEST(MapCompileBake, BakesSkyboxWhenSpecAndImageBothPresent) {
    ManifestSpec spec = specWithLayers(4000.0, {{0.0, 1.0}});
    SkyboxSource src;
    src.equirect_path = "sky.jpg";
    src.face_size = 64;
    spec.skybox = src;

    SkyboxImage sky_img;
    sky_img.width = 4;
    sky_img.height = 2;
    sky_img.rgba.assign(4 * 2 * 4, 128);

    GameMap const map = bakeMap(spec, {makeImage(2, 2, {0, 0, 0, 0})}, sky_img);
    EXPECT_EQ(map.skybox.face_size, 64u);
    EXPECT_EQ(map.skybox.rgba.size(), 6u * 64u * 64u * 4u);
}

TEST(MapCompileBake, LeavesSkyboxDefaultWhenSpecHasNone) {
    ManifestSpec const spec = specWithLayers(4000.0, {{0.0, 1.0}});
    GameMap const map = bakeMap(spec, {makeImage(2, 2, {0, 0, 0, 0})});
    EXPECT_EQ(map.skybox.face_size, 0u);
    EXPECT_TRUE(map.skybox.rgba.empty());
}

TEST(MapCompileBake, RejectsSkyboxSpecWithoutImage) {
    ManifestSpec spec = specWithLayers(4000.0, {{0.0, 1.0}});
    SkyboxSource src;
    src.equirect_path = "sky.jpg";
    spec.skybox = src;
    EXPECT_THROW(bakeMap(spec, {makeImage(2, 2, {0, 0, 0, 0})}), std::runtime_error);
}

TEST(MapCompileBake, RejectsSkyboxImageWithoutSpec) {
    ManifestSpec const spec = specWithLayers(4000.0, {{0.0, 1.0}});
    SkyboxImage sky_img;
    sky_img.width = 2;
    sky_img.height = 2;
    sky_img.rgba.assign(2 * 2 * 4, 0);
    EXPECT_THROW(bakeMap(spec, {makeImage(2, 2, {0, 0, 0, 0})}, sky_img), std::runtime_error);
}

// --- skybox.stars ---------------------------------------------------------------

std::string manifestWithSkybox(std::string const& skybox_body) {
    return R"json({ "cell_size_mm": 1000,
      "layers": [ { "heightmap": "l.png", "z_zero_mm": 0, "z_step_mm": 1 } ],
      "skybox": { )json" +
           skybox_body + " } }";
}

SkyboxImage smallSkyImage() {
    SkyboxImage img;
    img.width = 4;
    img.height = 2;
    img.rgba.assign(4 * 2 * 4, 128);
    return img;
}

TEST(MapCompileParse, SkyboxStarsAbsentIsTheFullLevel) {
    ManifestSpec const spec = parseManifest(manifestWithSkybox(R"("equirect": "sky.jpg")"));
    ASSERT_TRUE(spec.skybox.has_value());
    EXPECT_DOUBLE_EQ(spec.skybox->stars, 1.0);
}

TEST(MapCompileParse, SkyboxStarsTrueIsOne) {
    ManifestSpec const spec =
        parseManifest(manifestWithSkybox(R"("equirect": "sky.jpg", "stars": true)"));
    ASSERT_TRUE(spec.skybox.has_value());
    EXPECT_DOUBLE_EQ(spec.skybox->stars, 1.0);
}

TEST(MapCompileParse, SkyboxStarsFalseIsZero) {
    ManifestSpec const spec =
        parseManifest(manifestWithSkybox(R"("equirect": "sky.jpg", "stars": false)"));
    ASSERT_TRUE(spec.skybox.has_value());
    EXPECT_DOUBLE_EQ(spec.skybox->stars, 0.0);
}

TEST(MapCompileParse, SkyboxStarsKeepsANumberInTheUnitInterval) {
    struct Case {
        char const* text;
        double level;
    };
    for (Case const& c : {Case{"0", 0.0}, Case{"1", 1.0}, Case{"0.35", 0.35}}) {
        std::string const body = std::string(R"("equirect": "sky.jpg", "stars": )") + c.text;
        ManifestSpec const spec = parseManifest(manifestWithSkybox(body));
        ASSERT_TRUE(spec.skybox.has_value()) << c.text;
        EXPECT_DOUBLE_EQ(spec.skybox->stars, c.level) << c.text;
    }
}

TEST(MapCompileParse, RejectsSkyboxStarsThatIsNotABoolOrALevel) {
    for (char const* value : {"-0.001", "1.001", "\"false\"", "null", "[]"}) {
        std::string const body = std::string(R"("equirect": "sky.jpg", "stars": )") + value;
        try {
            (void)parseManifest(manifestWithSkybox(body));
            ADD_FAILURE() << "expected a throw for stars " << value;
        } catch (std::runtime_error const& e) {
            EXPECT_NE(std::string(e.what()).find(
                          "manifest.skybox.stars must be a bool or a number in [0, 1]"),
                      std::string::npos)
                << value << " -> " << e.what();
        }
    }
}

TEST(MapCompileParse, ASkyboxWithoutEquirectKeepsItsStarsAndSun) {
    ManifestSpec const spec = parseManifest(
        manifestWithSkybox(R"("stars": 0.5, "sun": { "azimuth_deg": 30, "elevation_deg": 20 })"));
    ASSERT_TRUE(spec.skybox.has_value());
    EXPECT_TRUE(spec.skybox->equirect_path.empty());
    EXPECT_DOUBLE_EQ(spec.skybox->stars, 0.5);
    ASSERT_TRUE(spec.skybox->sun.has_value());
    EXPECT_DOUBLE_EQ(spec.skybox->sun->azimuth_deg, 30.0);
    EXPECT_DOUBLE_EQ(spec.skybox->sun->elevation_deg, 20.0);
}

TEST(MapCompileParse, AnEmptySkyboxTakesEveryDefault) {
    ManifestSpec const spec = parseManifest(manifestWithSkybox(""));
    ASSERT_TRUE(spec.skybox.has_value());
    SkyboxSource const defaults;
    EXPECT_TRUE(spec.skybox->equirect_path.empty());
    EXPECT_EQ(spec.skybox->face_size, defaults.face_size);
    EXPECT_DOUBLE_EQ(spec.skybox->yaw_deg, defaults.yaw_deg);
    EXPECT_DOUBLE_EQ(spec.skybox->stars, 1.0);
    EXPECT_FALSE(spec.skybox->sun.has_value());
}

TEST(MapCompileParse, RejectsSkyboxFaceSizeOrYawWithoutEquirect) {
    for (char const* key : {"face_size", "yaw_deg"}) {
        std::string const body = std::string(R"("stars": false, ")") + key + R"(": 64)";
        try {
            (void)parseManifest(manifestWithSkybox(body));
            ADD_FAILURE() << "expected a throw for " << key << " without equirect";
        } catch (std::runtime_error const& e) {
            std::string const want =
                std::string("manifest.skybox: \"") + key + "\" needs \"equirect\"";
            EXPECT_NE(std::string(e.what()).find(want), std::string::npos)
                << key << " -> " << e.what();
        }
    }
}

TEST(MapCompileExport, SerializeWritesStarsZeroAsFalseAndRoundTripsIt) {
    ManifestSpec spec = specWithLayers(4000.0, {{0.0, 1.0}});
    SkyboxSource src;
    src.equirect_path = "sky.jpg";
    src.stars = 0.0;
    spec.skybox = src;
    std::string const json = serializeManifest(spec);
    std::string compact;
    for (char const ch : json)
        if (ch != ' ' && ch != '\n' && ch != '\t') compact += ch;
    EXPECT_NE(compact.find(R"("stars":false)"), std::string::npos) << json;
    ManifestSpec const p = parseManifest(json);
    ASSERT_TRUE(p.skybox.has_value());
    EXPECT_DOUBLE_EQ(p.skybox->stars, 0.0);
    EXPECT_EQ(p.skybox->equirect_path, "sky.jpg");
}

TEST(MapCompileExport, SerializeRoundTripsLayerZExactly) {
    ManifestSpec const spec =
        specWithLayers(4000.0, {{-1234.5, 0.25}, {7.0, 3.0}, {1e-3, 1.0 / 3.0}});
    ManifestSpec const p = parseManifest(serializeManifest(spec));
    ASSERT_EQ(p.layers.size(), spec.layers.size());
    for (std::size_t i = 0; i < spec.layers.size(); ++i) {
        SCOPED_TRACE(::testing::Message() << "layer " << i);
        EXPECT_EQ(p.layers[i].z_zero_mm, spec.layers[i].z_zero_mm);
        EXPECT_EQ(p.layers[i].z_step_mm, spec.layers[i].z_step_mm);
    }
}

TEST(MapCompileExport, SerializeOmitsSkyboxStarsWhenOn) {
    ManifestSpec spec = specWithLayers(4000.0, {{0.0, 1.0}});
    SkyboxSource src;
    src.equirect_path = "sky.jpg";
    spec.skybox = src;
    std::string const json = serializeManifest(spec);
    EXPECT_EQ(json.find("stars"), std::string::npos) << json;
    ManifestSpec const p = parseManifest(json);
    ASSERT_TRUE(p.skybox.has_value());
    EXPECT_DOUBLE_EQ(p.skybox->stars, 1.0);
}

// Every SkyboxSource field survives serialize then parse, for each stars class, with and
// without an equirect.
TEST(MapCompileExport, SerializeRoundTripsEverySkyboxField) {
    for (bool const with_equirect : {false, true}) {
        for (double const stars : {1.0, 0.0, 0.4}) {
            ManifestSpec spec = specWithLayers(4000.0, {{0.0, 1.0}});
            SkyboxSource src;
            if (with_equirect) {
                src.equirect_path = "sky.jpg";
                src.face_size = 128;
                src.yaw_deg = 12.5;
            }
            src.stars = stars;
            spec.skybox = src;
            ManifestSpec const p = parseManifest(serializeManifest(spec));
            SCOPED_TRACE(::testing::Message()
                         << "equirect " << with_equirect << " stars " << stars);
            ASSERT_TRUE(p.skybox.has_value());
            EXPECT_EQ(p.skybox->equirect_path, src.equirect_path);
            if (with_equirect) EXPECT_EQ(p.skybox->face_size, src.face_size);
            EXPECT_DOUBLE_EQ(p.skybox->yaw_deg, src.yaw_deg);
            EXPECT_DOUBLE_EQ(p.skybox->stars, stars);
            EXPECT_FALSE(p.skybox->sun.has_value());
        }
    }
}

TEST(MapCompileBake, BakedSkyboxTakesTheSpecsStars) {
    for (double const stars : {1.0, 0.0, 0.3}) {
        ManifestSpec spec = specWithLayers(4000.0, {{0.0, 1.0}});
        SkyboxSource src;
        src.equirect_path = "sky.jpg";
        src.face_size = 64;
        src.stars = stars;
        spec.skybox = src;
        GameMap const map = bakeMap(spec, {makeImage(2, 2, {0, 0, 0, 0})}, smallSkyImage());
        EXPECT_FLOAT_EQ(map.skybox.stars, static_cast<float>(stars));
        EXPECT_GT(map.skybox.face_size, 0u);
    }
}

// No spec.skybox: the map's skybox equals a default Skybox.
TEST(MapCompileBake, ASpecWithoutASkyboxBakesADefaultSkybox) {
    GameMap const map =
        bakeMap(specWithLayers(4000.0, {{0.0, 1.0}}), {makeImage(2, 2, {0, 0, 0, 0})});
    Skybox const defaults;
    EXPECT_EQ(map.skybox.face_size, defaults.face_size);
    EXPECT_EQ(map.skybox.rgba, defaults.rgba);
    EXPECT_EQ(map.skybox.stars, defaults.stars);
    EXPECT_EQ(map.skybox.sun.has_value(), defaults.sun.has_value());
}

// End to end through the compile pipeline and the file format. render::drawsStars/drawsSkybox
// cannot be linked from this package (render depends on world), so this asserts their documented
// inputs: a loaded map has no sky colour, a skybox, and stars off.
TEST(MapCompileSmoke, StarsOffSurvivesParseBakeSaveLoad) {
    std::string const text = R"json({ "cell_size_mm": 4000,
      "layers": [ { "heightmap": "l.png", "z_zero_mm": 0, "z_step_mm": 1 } ],
      "skybox": { "equirect": "sky.jpg", "face_size": 64, "stars": false } })json";
    ManifestSpec const spec = parseManifest(text);
    GameMap const baked = bakeMap(spec, {makeImage(2, 2, {0, 0, 0, 0})}, smallSkyImage());
    char const* dir = std::getenv("TEST_TMPDIR");
    std::string const path = std::string(dir != nullptr ? dir : ".") + "/stars_smoke.ubdmap";
    saveMap(baked, path);
    GameMap const loaded = loadMap(path);
    EXPECT_FALSE(loaded.sky_color.has_value());
    EXPECT_EQ(loaded.skybox.stars, 0.0f);
    EXPECT_EQ(loaded.skybox.face_size, baked.skybox.face_size);
    EXPECT_GT(loaded.skybox.face_size, 0u);
    EXPECT_EQ(loaded.skybox.rgba, baked.skybox.rgba);
}

// --- skybox.sun -----------------------------------------------------------------

double degToRad(double deg) { return deg * k_pi / 180.0; }

// Distance between two angles on the circle, in [0, pi].
double angleDistance(double a, double b) { return std::abs(std::remainder(a - b, 2.0 * k_pi)); }

std::string manifestWithSun(std::string const& sun_body) {
    return manifestWithSkybox(R"("equirect": "sky.jpg", "sun": { )" + sun_body + " }");
}

TEST(MapCompileParse, SkyboxWithoutSunHasNoSun) {
    ManifestSpec const spec = parseManifest(manifestWithSkybox(R"("equirect": "sky.jpg")"));
    ASSERT_TRUE(spec.skybox.has_value());
    EXPECT_FALSE(spec.skybox->sun.has_value());
}

TEST(MapCompileParse, SunWithTheRequiredKeysTakesTheDefaultDiameter) {
    ManifestSpec const spec =
        parseManifest(manifestWithSun(R"("azimuth_deg": 20, "elevation_deg": 50)"));
    ASSERT_TRUE(spec.skybox.has_value());
    ASSERT_TRUE(spec.skybox->sun.has_value());
    EXPECT_DOUBLE_EQ(spec.skybox->sun->azimuth_deg, 20.0);
    EXPECT_DOUBLE_EQ(spec.skybox->sun->elevation_deg, 50.0);
    EXPECT_DOUBLE_EQ(spec.skybox->sun->diameter_deg, k_default_sun_diameter_deg);
}

TEST(MapCompileParse, SunWithAnExplicitDiameterKeepsIt) {
    ManifestSpec const spec = parseManifest(
        manifestWithSun(R"("azimuth_deg": 20, "elevation_deg": 50, "diameter_deg": 2.5)"));
    ASSERT_TRUE(spec.skybox->sun.has_value());
    EXPECT_DOUBLE_EQ(spec.skybox->sun->diameter_deg, 2.5);
}

TEST(MapCompileParse, SunAcceptsTheRangeBoundsAndAnyFiniteAzimuth) {
    for (char const* body :
         {R"("azimuth_deg": 0, "elevation_deg": 0)", R"("azimuth_deg": 0, "elevation_deg": 90)",
          R"("azimuth_deg": 0, "elevation_deg": 10, "diameter_deg": 10)",
          R"("azimuth_deg": -135, "elevation_deg": 10)",
          R"("azimuth_deg": 725.5, "elevation_deg": 10)"}) {
        EXPECT_NO_THROW(parseManifest(manifestWithSun(body))) << body;
    }
    ManifestSpec const spec =
        parseManifest(manifestWithSun(R"("azimuth_deg": 725.5, "elevation_deg": 10)"));
    EXPECT_DOUBLE_EQ(spec.skybox->sun->azimuth_deg, 725.5);
}

TEST(MapCompileParse, RejectsASunThatBreaksItsRules) {
    for (char const* body : {
             R"("elevation_deg": 10)",                                          // no azimuth
             R"("azimuth_deg": 10)",                                            // no elevation
             R"("azimuth_deg": 10, "elevation_deg": 10, "size_deg": 1)",        // unknown key
             R"("azimuth_deg": "10", "elevation_deg": 10)",                     // string
             R"("azimuth_deg": 10, "elevation_deg": "10")",                     // string
             R"("azimuth_deg": 10, "elevation_deg": 10, "diameter_deg": "1")",  // string
             R"("azimuth_deg": 10, "elevation_deg": -0.001)",
             R"("azimuth_deg": 10, "elevation_deg": 90.001)",
             R"("azimuth_deg": 10, "elevation_deg": 10, "diameter_deg": -0.001)",
             R"("azimuth_deg": 10, "elevation_deg": 10, "diameter_deg": 10.001)",
         }) {
        EXPECT_THROW(parseManifest(manifestWithSun(body)), std::runtime_error) << body;
    }
}

// A rejected sun's message names the offending key.
TEST(MapCompileParse, ARejectedSunNamesTheOffendingKey) {
    struct Case {
        char const* body;
        char const* key;
    };
    for (Case const& c : {
             Case{R"("elevation_deg": 10)", "azimuth_deg"},
             Case{R"("azimuth_deg": 10)", "elevation_deg"},
             Case{R"("azimuth_deg": 10, "elevation_deg": 10, "size_deg": 1)", "size_deg"},
             Case{R"("azimuth_deg": "10", "elevation_deg": 10)", "azimuth_deg"},
             Case{R"("azimuth_deg": 10, "elevation_deg": 90.001)", "elevation_deg"},
             Case{R"("azimuth_deg": 10, "elevation_deg": 10, "diameter_deg": -0.001)",
                  "diameter_deg"},
         }) {
        try {
            (void)parseManifest(manifestWithSun(c.body));
            ADD_FAILURE() << "expected a throw for " << c.body;
        } catch (std::runtime_error const& e) {
            EXPECT_NE(std::string(e.what()).find(c.key), std::string::npos)
                << c.body << " -> " << e.what();
        }
    }
}

ManifestSpec specWithSun(SkySunSource const& sun) {
    ManifestSpec spec = specWithLayers(4000.0, {{0.0, 1.0}});
    SkyboxSource src;
    src.equirect_path = "sky.jpg";
    src.face_size = 64;
    src.sun = sun;
    spec.skybox = src;
    return spec;
}

TEST(MapCompileExport, SerializeOmitsTheDefaultSunDiameter) {
    SkySunSource sun;
    sun.azimuth_deg = 20.0;
    sun.elevation_deg = 50.0;
    std::string const json = serializeManifest(specWithSun(sun));
    EXPECT_EQ(json.find("diameter_deg"), std::string::npos) << json;
    ManifestSpec const p = parseManifest(json);
    ASSERT_TRUE(p.skybox.has_value());
    ASSERT_TRUE(p.skybox->sun.has_value());
    EXPECT_DOUBLE_EQ(p.skybox->sun->azimuth_deg, 20.0);
    EXPECT_DOUBLE_EQ(p.skybox->sun->elevation_deg, 50.0);
    EXPECT_DOUBLE_EQ(p.skybox->sun->diameter_deg, k_default_sun_diameter_deg);
}

TEST(MapCompileExport, SerializeRoundTripsASunWithAnotherDiameter) {
    SkySunSource sun;
    sun.azimuth_deg = -37.25;
    sun.elevation_deg = 12.5;
    sun.diameter_deg = 1.5;
    ManifestSpec const p = parseManifest(serializeManifest(specWithSun(sun)));
    ASSERT_TRUE(p.skybox->sun.has_value());
    EXPECT_DOUBLE_EQ(p.skybox->sun->azimuth_deg, -37.25);
    EXPECT_DOUBLE_EQ(p.skybox->sun->elevation_deg, 12.5);
    EXPECT_DOUBLE_EQ(p.skybox->sun->diameter_deg, 1.5);
}

TEST(OrientedAzimuthTest, NoFlipNoTurnReturnsTheInput) {
    for (double const a : {0.0, 0.3, -1.2, 3.0, -3.0}) {
        EXPECT_NEAR(angleDistance(orientedAzimuthRad(a, false, 0), a), 0.0, 1e-9) << a;
    }
}

TEST(OrientedAzimuthTest, FlipMirrorsX) {
    EXPECT_NEAR(angleDistance(orientedAzimuthRad(0.0, true, 0), k_pi), 0.0, 1e-9);
    EXPECT_NEAR(angleDistance(orientedAzimuthRad(k_pi / 2, true, 0), k_pi / 2), 0.0, 1e-9);
}

TEST(OrientedAzimuthTest, EachQuarterTurnAddsAQuarter) {
    for (double const a : {0.0, 0.7, -2.5}) {
        for (bool const flip : {false, true}) {
            for (int turns = 0; turns < 3; ++turns) {
                double const step = orientedAzimuthRad(a, flip, turns + 1);
                double const here = orientedAzimuthRad(a, flip, turns);
                EXPECT_NEAR(angleDistance(step, here + k_pi / 2), 0.0, 1e-9)
                    << a << " flip " << flip << " turns " << turns;
            }
        }
    }
}

TEST(OrientedAzimuthTest, TheFlipComesBeforeTheTurns) {
    EXPECT_NEAR(angleDistance(orientedAzimuthRad(0.0, true, 1), -k_pi / 2), 0.0, 1e-9);
}

TEST(OrientedAzimuthTest, ResultsStayWithinPlusMinusPi) {
    for (double a = -20.0; a <= 20.0; a += 0.37) {
        for (bool const flip : {false, true}) {
            for (int turns = 0; turns <= 3; ++turns) {
                double const r = orientedAzimuthRad(a, flip, turns);
                EXPECT_GE(r, -k_pi);
                EXPECT_LE(r, k_pi);
            }
        }
    }
}

TEST(MapCompileBake, BakedSunIsTheOrientedAzimuthWithTheAuthoredElevationAndDiameter) {
    SkySunSource sun;
    sun.azimuth_deg = 25.0;
    sun.elevation_deg = 40.0;
    sun.diameter_deg = 1.5;
    ManifestSpec spec = specWithSun(sun);
    spec.flip_x = true;
    spec.rotate_quarter_turns = 1;
    GameMap const map = bakeMap(spec, {makeImage(2, 2, {0, 0, 0, 0})}, smallSkyImage());
    ASSERT_TRUE(map.skybox.sun.has_value());
    EXPECT_NEAR(
        angleDistance(map.skybox.sun->azimuth_rad, orientedAzimuthRad(degToRad(25.0), true, 1)),
        0.0, 1e-9);
    EXPECT_NEAR(map.skybox.sun->elevation_rad, degToRad(40.0), 1e-12);
    EXPECT_NEAR(map.skybox.sun->diameter_rad, degToRad(1.5), 1e-12);
}

TEST(MapCompileBake, SkyboxYawDoesNotMoveTheSun) {
    SkySunSource sun;
    sun.azimuth_deg = -90.0;
    sun.elevation_deg = 40.0;
    ManifestSpec spec = specWithSun(sun);
    spec.rotate_quarter_turns = 1;
    GameMap const plain = bakeMap(spec, {makeImage(2, 2, {0, 0, 0, 0})}, smallSkyImage());
    spec.skybox->yaw_deg = 73.0;
    GameMap const yawed = bakeMap(spec, {makeImage(2, 2, {0, 0, 0, 0})}, smallSkyImage());
    ASSERT_TRUE(plain.skybox.sun.has_value());
    ASSERT_TRUE(yawed.skybox.sun.has_value());
    EXPECT_NEAR(angleDistance(plain.skybox.sun->azimuth_rad, 0.0), 0.0, 1e-9);
    EXPECT_NEAR(angleDistance(yawed.skybox.sun->azimuth_rad, plain.skybox.sun->azimuth_rad), 0.0,
                1e-12);
    EXPECT_EQ(yawed.skybox.sun->elevation_rad, plain.skybox.sun->elevation_rad);
    EXPECT_EQ(yawed.skybox.sun->diameter_rad, plain.skybox.sun->diameter_rad);
}

// End to end: a manifest sun with a flip and a quarter turn survives parse, bake, save and load.
TEST(MapCompileSmoke, SunSurvivesParseBakeSaveLoad) {
    std::string const text = R"json({ "cell_size_mm": 4000, "flip_x": true,
      "rotate_quarter_turns": 1,
      "layers": [ { "heightmap": "l.png", "z_zero_mm": 0, "z_step_mm": 1 } ],
      "skybox": { "equirect": "sky.jpg", "face_size": 64,
                  "sun": { "azimuth_deg": 25, "elevation_deg": 40 } } })json";
    ManifestSpec const spec = parseManifest(text);
    GameMap const baked = bakeMap(spec, {makeImage(2, 2, {0, 0, 0, 0})}, smallSkyImage());
    char const* dir = std::getenv("TEST_TMPDIR");
    std::string const path = std::string(dir != nullptr ? dir : ".") + "/sun_smoke.ubdmap";
    saveMap(baked, path);
    GameMap const loaded = loadMap(path);
    ASSERT_TRUE(loaded.skybox.sun.has_value());
    EXPECT_NEAR(
        angleDistance(loaded.skybox.sun->azimuth_rad, orientedAzimuthRad(degToRad(25.0), true, 1)),
        0.0, 1e-9);
    EXPECT_NEAR(loaded.skybox.sun->elevation_rad, degToRad(40.0), 1e-12);
    EXPECT_NEAR(loaded.skybox.sun->diameter_rad, degToRad(k_default_sun_diameter_deg), 1e-12);
}

TEST(MapCompileBake, ASpecWithoutASunBakesNone) {
    ManifestSpec spec = specWithLayers(4000.0, {{0.0, 1.0}});
    SkyboxSource src;
    src.equirect_path = "sky.jpg";
    src.face_size = 64;
    spec.skybox = src;
    GameMap const with_sky = bakeMap(spec, {makeImage(2, 2, {0, 0, 0, 0})}, smallSkyImage());
    EXPECT_FALSE(with_sky.skybox.sun.has_value());
    GameMap const no_sky =
        bakeMap(specWithLayers(4000.0, {{0.0, 1.0}}), {makeImage(2, 2, {0, 0, 0, 0})});
    EXPECT_FALSE(no_sky.skybox.sun.has_value());
}

// --- skybox.sun: colour, intensity, ambient ------------------------------------------

std::string sunWith(std::string const& extra) {
    return manifestWithSun(R"("azimuth_deg": 10, "elevation_deg": 10, )" + extra);
}

TEST(MapCompileParse, ASunWithOnlyTheRequiredKeysTakesEveryDocumentedDefault) {
    ManifestSpec const spec =
        parseManifest(manifestWithSun(R"("azimuth_deg": 10, "elevation_deg": 10)"));
    ASSERT_TRUE(spec.skybox.has_value());
    ASSERT_TRUE(spec.skybox->sun.has_value());
    SkySunSource const& sun = *spec.skybox->sun;
    EXPECT_DOUBLE_EQ(sun.diameter_deg, k_default_sun_diameter_deg);
    for (int c = 0; c < 3; ++c) {
        EXPECT_FLOAT_EQ(static_cast<float>(sun.color[c]), k_default_sun_color[c]) << c;
    }
    EXPECT_DOUBLE_EQ(sun.intensity, 1.0);
    EXPECT_DOUBLE_EQ(sun.ambient, 1.0);
}

TEST(MapCompileParse, SunDiameterKeepsTheClosedRangeZeroToTen) {
    for (char const* d : {"0", "10", "4.25"}) {
        ManifestSpec const spec = parseManifest(sunWith(std::string("\"diameter_deg\": ") + d));
        ASSERT_TRUE(spec.skybox->sun.has_value()) << d;
        EXPECT_DOUBLE_EQ(spec.skybox->sun->diameter_deg, std::stod(d));
    }
}

TEST(MapCompileParse, SunIntensityAndAmbientKeepTheClosedRangeZeroToFour) {
    for (std::string const key : {"intensity", "ambient"}) {
        for (char const* v : {"0", "4", "0.75"}) {
            ManifestSpec const spec = parseManifest(sunWith("\"" + key + "\": " + v));
            ASSERT_TRUE(spec.skybox->sun.has_value()) << key << " " << v;
            SkySunSource const& sun = *spec.skybox->sun;
            double const got = key == "intensity" ? sun.intensity : sun.ambient;
            double const other = key == "intensity" ? sun.ambient : sun.intensity;
            EXPECT_DOUBLE_EQ(got, std::stod(v)) << key;
            EXPECT_DOUBLE_EQ(other, 1.0) << key;
        }
    }
}

TEST(MapCompileParse, RejectsASunNumberOutsideItsRangeNamingTheKey) {
    struct Case {
        char const* extra;
        char const* message;
    };
    for (Case const& c : {
             Case{R"("diameter_deg": -0.001)", "manifest.skybox.sun.diameter_deg"},
             Case{R"("diameter_deg": 10.001)", "manifest.skybox.sun.diameter_deg"},
             Case{R"("intensity": -0.001)", "manifest.skybox.sun.intensity"},
             Case{R"("intensity": 4.001)", "manifest.skybox.sun.intensity"},
             Case{R"("intensity": "1")", "manifest.skybox.sun.intensity"},
             Case{R"("ambient": -0.001)", "manifest.skybox.sun.ambient"},
             Case{R"("ambient": 4.001)", "manifest.skybox.sun.ambient"},
             Case{R"("ambient": "1")", "manifest.skybox.sun.ambient"},
         }) {
        try {
            (void)parseManifest(sunWith(c.extra));
            ADD_FAILURE() << "expected a throw for " << c.extra;
        } catch (std::runtime_error const& e) {
            EXPECT_NE(std::string(e.what()).find(c.message), std::string::npos)
                << c.extra << " -> " << e.what();
        }
    }
}

TEST(MapCompileParse, SunColourKeepsThreeChannelsInTheUnitInterval) {
    struct Case {
        char const* text;
        std::array<double, 3> rgb;
    };
    for (Case const& c : {Case{"[0, 0, 0]", {0.0, 0.0, 0.0}}, Case{"[1, 1, 1]", {1.0, 1.0, 1.0}},
                          Case{"[0.9, 0.5, 0.25]", {0.9, 0.5, 0.25}}}) {
        ManifestSpec const spec = parseManifest(sunWith(std::string("\"color\": ") + c.text));
        ASSERT_TRUE(spec.skybox->sun.has_value()) << c.text;
        for (int i = 0; i < 3; ++i) {
            EXPECT_DOUBLE_EQ(spec.skybox->sun->color[i], c.rgb[i]) << c.text << " channel " << i;
        }
    }
}

TEST(MapCompileParse, RejectsABadSunColourWithTheColourMessage) {
    for (char const* value : {"[1, 1]", "[1, 1, 1, 1]", "[1, -0.001, 1]", "[1, 1, 1.001]",
                              R"([1, "1", 1])", "1", R"("white")"}) {
        try {
            (void)parseManifest(sunWith(std::string("\"color\": ") + value));
            ADD_FAILURE() << "expected a throw for color " << value;
        } catch (std::runtime_error const& e) {
            EXPECT_NE(std::string(e.what()).find(
                          "manifest.skybox.sun.color: expected [r, g, b] in [0, 1]"),
                      std::string::npos)
                << value << " -> " << e.what();
        }
    }
}

TEST(MapCompileParse, RejectsASeventhSunKeyAsUnknown) {
    std::string const six_and_one =
        R"("diameter_deg": 1, "color": [1, 1, 1], "intensity": 1, "ambient": 1, "glow": 1)";
    try {
        (void)parseManifest(sunWith(six_and_one));
        FAIL() << "expected a throw for the seventh key";
    } catch (std::runtime_error const& e) {
        EXPECT_NE(std::string(e.what()).find(R"(manifest.skybox.sun: unknown field "glow")"),
                  std::string::npos)
            << e.what();
    }
}

void expectSameSun(SkySunSource const& a, SkySunSource const& b) {
    EXPECT_DOUBLE_EQ(a.azimuth_deg, b.azimuth_deg);
    EXPECT_DOUBLE_EQ(a.elevation_deg, b.elevation_deg);
    EXPECT_DOUBLE_EQ(a.diameter_deg, b.diameter_deg);
    for (int c = 0; c < 3; ++c) EXPECT_DOUBLE_EQ(a.color[c], b.color[c]) << "channel " << c;
    EXPECT_DOUBLE_EQ(a.intensity, b.intensity);
    EXPECT_DOUBLE_EQ(a.ambient, b.ambient);
}

ManifestSpec withoutEquirect(ManifestSpec spec) {
    spec.skybox->equirect_path.clear();
    spec.skybox->face_size = SkyboxSource{}.face_size;
    return spec;
}

TEST(MapCompileExport, SerializeRoundTripsASunAtDefaultsAndWritesNoOptionalKey) {
    SkySunSource sun;
    sun.azimuth_deg = 20.0;
    sun.elevation_deg = 50.0;
    for (bool const with_equirect : {false, true}) {
        ManifestSpec const spec =
            with_equirect ? specWithSun(sun) : withoutEquirect(specWithSun(sun));
        std::string const json = serializeManifest(spec);
        for (char const* key : {"diameter_deg", "color", "intensity", "ambient"}) {
            EXPECT_EQ(json.find(std::string("\"") + key + "\""), std::string::npos)
                << key << " in " << json;
        }
        ManifestSpec const p = parseManifest(json);
        ASSERT_TRUE(p.skybox.has_value());
        ASSERT_TRUE(p.skybox->sun.has_value());
        expectSameSun(*p.skybox->sun, sun);
    }
}

TEST(MapCompileExport, SerializeRoundTripsASunWithEveryOptionalKeySet) {
    SkySunSource sun;
    sun.azimuth_deg = -37.25;
    sun.elevation_deg = 12.5;
    sun.diameter_deg = 2.75;
    sun.color = {0.8, 0.85, 0.95};
    sun.intensity = 0.6;
    sun.ambient = 1.7;
    for (bool const with_equirect : {false, true}) {
        for (double const stars : {1.0, 0.0, 0.45}) {
            ManifestSpec spec =
                with_equirect ? specWithSun(sun) : withoutEquirect(specWithSun(sun));
            spec.skybox->stars = stars;
            ManifestSpec const p = parseManifest(serializeManifest(spec));
            SCOPED_TRACE(::testing::Message()
                         << "equirect " << with_equirect << " stars " << stars);
            ASSERT_TRUE(p.skybox.has_value());
            EXPECT_EQ(p.skybox->equirect_path, spec.skybox->equirect_path);
            EXPECT_DOUBLE_EQ(p.skybox->stars, stars);
            ASSERT_TRUE(p.skybox->sun.has_value());
            expectSameSun(*p.skybox->sun, sun);
        }
    }
}

// A skybox with stars and a sun but no equirect bakes without an image: no faces, the stars
// and the sun copied.
TEST(MapCompileBake, ASkyboxWithoutEquirectBakesWithoutAnImage) {
    SkySunSource sun;
    sun.azimuth_deg = 0.0;
    sun.elevation_deg = 30.0;
    sun.diameter_deg = 2.0;
    sun.color = {0.5, 0.6, 0.7};
    sun.intensity = 0.5;
    sun.ambient = 2.0;
    ManifestSpec spec = specWithLayers(4000.0, {{0.0, 1.0}});
    SkyboxSource src;
    src.stars = 0.25;
    src.sun = sun;
    spec.skybox = src;
    GameMap const map = bakeMap(spec, {makeImage(2, 2, {0, 0, 0, 0})});
    EXPECT_EQ(map.skybox.face_size, 0u);
    EXPECT_TRUE(map.skybox.rgba.empty());
    EXPECT_FLOAT_EQ(map.skybox.stars, 0.25f);
    ASSERT_TRUE(map.skybox.sun.has_value());
    EXPECT_NEAR(angleDistance(map.skybox.sun->azimuth_rad, orientedAzimuthRad(0.0, false, 0)), 0.0,
                1e-9);
    EXPECT_NEAR(map.skybox.sun->elevation_rad, degToRad(30.0), 1e-12);
    EXPECT_NEAR(map.skybox.sun->diameter_rad, degToRad(2.0), 1e-12);
    for (int c = 0; c < 3; ++c) {
        EXPECT_FLOAT_EQ(map.skybox.sun->color[c], static_cast<float>(sun.color[c])) << c;
    }
    EXPECT_FLOAT_EQ(map.skybox.sun->intensity, 0.5f);
    EXPECT_FLOAT_EQ(map.skybox.sun->ambient, 2.0f);
}

TEST(MapCompileBake, RejectsAnEquirectWithoutAnImageAndAnImageWithoutAnEquirect) {
    std::string const message =
        "bake: manifest skybox image and skybox equirect must both be present or both absent";
    ManifestSpec with_path = specWithLayers(4000.0, {{0.0, 1.0}});
    SkyboxSource src;
    src.equirect_path = "sky.jpg";
    with_path.skybox = src;
    ManifestSpec without_path = specWithLayers(4000.0, {{0.0, 1.0}});
    without_path.skybox = SkyboxSource{};
    struct Case {
        char const* what;
        ManifestSpec const* spec;
        std::optional<SkyboxImage> image;
    };
    for (Case const& c : {Case{"path, no image", &with_path, std::nullopt},
                          Case{"image, no path", &without_path, smallSkyImage()}}) {
        try {
            (void)bakeMap(*c.spec, {makeImage(2, 2, {0, 0, 0, 0})}, c.image);
            ADD_FAILURE() << "expected a throw for " << c.what;
        } catch (std::runtime_error const& e) {
            EXPECT_NE(std::string(e.what()).find(message), std::string::npos)
                << c.what << " -> " << e.what();
        }
    }
}

// Orientation moves the sun's azimuth only: colour, intensity and ambient bake unchanged.
TEST(MapCompileBake, OrientationTurnsTheSunButNotItsColourOrLevels) {
    SkySunSource sun;
    sun.azimuth_deg = 25.0;
    sun.elevation_deg = 40.0;
    sun.color = {0.7, 0.8, 0.9};
    sun.intensity = 1.5;
    sun.ambient = 0.4;
    for (bool const flip : {false, true}) {
        for (int turns = 0; turns <= 3; ++turns) {
            ManifestSpec spec = specWithSun(sun);
            spec.flip_x = flip;
            spec.rotate_quarter_turns = turns;
            GameMap const map = bakeMap(spec, {makeImage(2, 2, {0, 0, 0, 0})}, smallSkyImage());
            SCOPED_TRACE(::testing::Message() << "flip " << flip << " turns " << turns);
            ASSERT_TRUE(map.skybox.sun.has_value());
            EXPECT_NEAR(angleDistance(map.skybox.sun->azimuth_rad,
                                      orientedAzimuthRad(degToRad(25.0), flip, turns)),
                        0.0, 1e-9);
            for (int c = 0; c < 3; ++c) {
                EXPECT_FLOAT_EQ(map.skybox.sun->color[c], static_cast<float>(sun.color[c]));
            }
            EXPECT_FLOAT_EQ(map.skybox.sun->intensity, 1.5f);
            EXPECT_FLOAT_EQ(map.skybox.sun->ambient, 0.4f);
        }
    }
}

TEST(MapCompileParse, ParsesMirrorAndPlacementFlags) {
    constexpr char const* k_text = R"json(
    { "cell_size_mm": 1000, "mirror": "ne",
      "layers": [ { "heightmap": "l.png", "z_zero_mm": 0, "z_step_mm": 1 } ],
      "structures": [ { "kind": "box", "center_mm": [1000, 0, 0], "half_mm": [1, 1, 1],
                        "ground_relative": true, "mirror": false } ] })json";
    ManifestSpec const spec = parseManifest(k_text);
    EXPECT_EQ(spec.mirror, MirrorMode::k_ne);
    ASSERT_EQ(spec.placements.size(), 1u);
    EXPECT_TRUE(spec.placements[0].ground_relative);
    EXPECT_FALSE(spec.placements[0].mirror);
}

// --- bake: mirroring + placement --------------------------------------------

TEST(MapCompileMirror, ExpandsTerrainWithSharedSeam) {
    // Heights rise east; an "e" mirror makes the authored image the west half.
    std::vector<std::uint16_t> samples = {100, 110, 120, 130, 100, 110, 120, 130};  // 4x2
    ManifestSpec spec = specWithLayers(1000.0, {{0.0, 1.0}});
    spec.mirror = MirrorMode::k_e;
    GameMap const map = bakeMap(spec, {makeImage(4, 2, samples)});

    MapLayer const& layer = map.layers.at(0);
    EXPECT_EQ(layer.grid_width, 7u);  // 2*4 - 1 (shared seam)
    EXPECT_EQ(layer.grid_height, 2u);
    EXPECT_DOUBLE_EQ(map.width_m, 6.0);  // (7 - 1) * 1 m
    for (std::uint32_t fx = 0; fx < 7; ++fx) {
        EXPECT_FLOAT_EQ(layer.heights_m[fx], layer.heights_m[6 - fx]);  // symmetric row
    }
    EXPECT_NEAR(layer.normals_xyz_m[3 * 3 + 0], 0.0f, 1e-6f);  // seam column: no x tilt
}

TEST(MapCompileMirror, ReflectsStructureAcrossSeam) {
    ManifestSpec spec = specWithLayers(1000.0, {{0.0, 1.0}});
    spec.mirror = MirrorMode::k_e;
    addStructure(&spec, makeBox(2000.0, 500.0, 3000.0, 0.3), {});
    GameMap const map = bakeMap(spec, {makeImage(2, 2, {10, 10, 10, 10})});

    ASSERT_EQ(map.structures.size(), 2u);
    EXPECT_DOUBLE_EQ(map.structures[0].center_x_mm, 2000.0);
    EXPECT_DOUBLE_EQ(map.structures[1].center_x_mm, -2000.0);
    EXPECT_DOUBLE_EQ(map.structures[1].center_y_mm, 500.0);
    EXPECT_DOUBLE_EQ(map.structures[1].center_z_mm, 3000.0);
    EXPECT_NEAR(map.structures[1].yaw_rad, k_pi - 0.3, 1e-12);
}

TEST(MapCompileMirror, CornerMirrorQuadruplesStructures) {
    ManifestSpec spec = specWithLayers(1000.0, {{0.0, 1.0}});
    spec.mirror = MirrorMode::k_ne;
    addStructure(&spec, makeBox(2000.0, 1000.0, 0.0, 0.0), {});
    GameMap const map = bakeMap(spec, {makeImage(2, 2, {10, 10, 10, 10})});
    EXPECT_EQ(map.structures.size(), 4u);
}

TEST(MapCompileMirror, PerStructureOptOutSuppressesCopy) {
    ManifestSpec spec = specWithLayers(1000.0, {{0.0, 1.0}});
    spec.mirror = MirrorMode::k_e;
    StructurePlacement no_mirror;
    no_mirror.mirror = false;
    addStructure(&spec, makeBox(2000.0, 0.0, 0.0, 0.0), no_mirror);
    GameMap const map = bakeMap(spec, {makeImage(2, 2, {10, 10, 10, 10})});
    EXPECT_EQ(map.structures.size(), 1u);
}

TEST(MapCompileMirror, BakesEffectiveStructureStyleFromMapDefaultAndOverrides) {
    ManifestSpec spec = specWithLayers(1000.0, {{0.0, 1.0}});
    spec.mirror = MirrorMode::k_e;
    spec.structure_style.fill_color = LayerRgba{0.1f, 0.2f, 0.3f, 1.0f};
    addStructure(&spec, makeBox(2000.0, 0.0, 0.0, 0.0), {});  // A: no override
    StructurePlacement grid_override;
    grid_override.grid_color = LayerRgba{0.9f, 0.9f, 0.9f, 1.0f};
    addStructure(&spec, makeBox(3000.0, 500.0, 0.0, 0.0), grid_override);  // B: grid override
    GameMap const map = bakeMap(spec, {makeImage(2, 2, {10, 10, 10, 10})});

    ASSERT_EQ(map.structures.size(), 4u);
    for (StructurePrimitive const& s : map.structures) {
        EXPECT_EQ(s.style.fill_color, spec.structure_style.fill_color);
        EXPECT_EQ(s.style.outline_color, spec.structure_style.outline_color);
    }
    // A and its mirror copy: full map default (no grid override).
    EXPECT_EQ(map.structures[0].style.grid_color, spec.structure_style.grid_color);
    EXPECT_EQ(map.structures[1].style.grid_color, spec.structure_style.grid_color);
    // B and its mirror copy: the overridden grid colour.
    EXPECT_EQ(map.structures[2].style.grid_color, *grid_override.grid_color);
    EXPECT_EQ(map.structures[3].style.grid_color, *grid_override.grid_color);
}

TEST(MapCompilePlacement, GroundRelativeAddsTerrainHeight) {
    // Flat terrain at 5 m (px 0, z_zero 5000); the box z offset is added to it.
    ManifestSpec spec = specWithLayers(1000.0, {{5000.0, 1.0}});
    StructurePlacement grounded;
    grounded.ground_relative = true;
    grounded.mirror = false;
    addStructure(&spec, makeBox(0.0, 0.0, 2000.0, 0.0), grounded);
    GameMap const map = bakeMap(spec, {makeImage(2, 2, {0, 0, 0, 0})});
    ASSERT_EQ(map.structures.size(), 1u);
    EXPECT_DOUBLE_EQ(map.structures[0].center_z_mm, 7000.0);  // 2000 offset + 5000 terrain
}

// --- bake: region mirroring --------------------------------------------------

TEST(MapCompileParse, ParsesRegionMirrorOptOut) {
    constexpr char const* k_text = R"json(
    { "cell_size_mm": 1000, "mirror": "e",
      "layers": [ { "heightmap": "l.png", "z_zero_mm": 0, "z_step_mm": 1 },
                  { "heightmap": "l.png", "z_zero_mm": 0, "z_step_mm": 1 } ],
      "regions": [ { "shape": "circle", "sign": "void", "extent": "layer_gap", "base_layer": 0,
                     "center_mm": [0, 0], "radius_mm": 1000, "mirror": false } ] })json";
    ManifestSpec const spec = parseManifest(k_text);
    ASSERT_EQ(spec.region_placements.size(), 1u);
    EXPECT_FALSE(spec.region_placements[0].mirror);
}

TEST(MapCompileRegionMirror, CircleReflectsAcrossEdgeSeam) {
    ManifestSpec spec = flatSlabSpec();
    spec.mirror = MirrorMode::k_e;
    addRegion(&spec, makeCircleRegion(2000.0, 500.0, 800.0));
    GameMap const map = bakeMap(spec, flatSlabImages());

    ASSERT_EQ(map.regions.size(), 2u);
    EXPECT_DOUBLE_EQ(map.regions[0].center_x_mm, 2000.0);
    EXPECT_DOUBLE_EQ(map.regions[0].center_y_mm, 500.0);
    EXPECT_DOUBLE_EQ(map.regions[1].center_x_mm, -2000.0);
    EXPECT_DOUBLE_EQ(map.regions[1].center_y_mm, 500.0);
    EXPECT_DOUBLE_EQ(map.regions[1].radius_mm, 800.0);  // invariant
}

TEST(MapCompileRegionMirror, WallReflectsBothEndpointsAcrossNorthSeamHalfWidthInvariant) {
    ManifestSpec spec = flatSlabSpec();
    spec.mirror = MirrorMode::k_n;
    Region wall;
    wall.shape = RegionShape::k_wall;
    wall.sign = RegionSign::k_solid;
    wall.extent = RegionExtent::k_layer_offset;
    wall.base_layer = 0;
    wall.z_min_mm = 0.0;
    wall.z_max_mm = 1000.0;
    wall.ax_mm = -1000.0;
    wall.ay_mm = 1000.0;
    wall.bx_mm = 1000.0;
    wall.by_mm = 3000.0;
    wall.half_width_mm = 250.0;
    addRegion(&spec, wall);
    GameMap const map = bakeMap(spec, flatSlabImages());

    ASSERT_EQ(map.regions.size(), 2u);
    Region const& mirrored = map.regions[1];
    EXPECT_DOUBLE_EQ(mirrored.ax_mm, -1000.0);  // x invariant under an n/s reflection
    EXPECT_DOUBLE_EQ(mirrored.ay_mm, -1000.0);
    EXPECT_DOUBLE_EQ(mirrored.bx_mm, 1000.0);
    EXPECT_DOUBLE_EQ(mirrored.by_mm, -3000.0);
    EXPECT_DOUBLE_EQ(mirrored.half_width_mm, 250.0);
}

TEST(MapCompileRegionMirror, PolygonReflectsVerticesAndReversesWinding) {
    ManifestSpec spec = flatSlabSpec();
    spec.mirror = MirrorMode::k_e;
    Region poly;
    poly.shape = RegionShape::k_polygon;
    poly.sign = RegionSign::k_solid;
    poly.extent = RegionExtent::k_layer_gap;
    poly.base_layer = 0;
    poly.first_point = static_cast<std::uint32_t>(spec.region_points.size());
    spec.region_points.push_back({1000.0, 0.0});
    spec.region_points.push_back({2000.0, 0.0});
    spec.region_points.push_back({1500.0, 1000.0});
    poly.point_count = 3;
    addRegion(&spec, poly);
    GameMap const map = bakeMap(spec, flatSlabImages());

    ASSERT_EQ(map.regions.size(), 2u);
    Region const& mirrored = map.regions[1];
    ASSERT_EQ(mirrored.point_count, 3u);
    // Authored winding (1000,0) -> (2000,0) -> (1500,1000); reflecting x and
    // reversing order gives (-1500,1000) -> (-2000,0) -> (-1000,0).
    EXPECT_DOUBLE_EQ(map.region_points[mirrored.first_point + 0].x_mm, -1500.0);
    EXPECT_DOUBLE_EQ(map.region_points[mirrored.first_point + 0].y_mm, 1000.0);
    EXPECT_DOUBLE_EQ(map.region_points[mirrored.first_point + 1].x_mm, -2000.0);
    EXPECT_DOUBLE_EQ(map.region_points[mirrored.first_point + 1].y_mm, 0.0);
    EXPECT_DOUBLE_EQ(map.region_points[mirrored.first_point + 2].x_mm, -1000.0);
    EXPECT_DOUBLE_EQ(map.region_points[mirrored.first_point + 2].y_mm, 0.0);
}

TEST(MapCompileRegionMirror, CornerMirrorQuadruplesRegionAtEachReflection) {
    ManifestSpec spec = flatSlabSpec();
    spec.mirror = MirrorMode::k_ne;
    addRegion(&spec, makeCircleRegion(1500.0, 2500.0, 500.0));
    GameMap const map = bakeMap(spec, flatSlabImages());

    ASSERT_EQ(map.regions.size(), 4u);
    EXPECT_DOUBLE_EQ(map.regions[0].center_x_mm, 1500.0);
    EXPECT_DOUBLE_EQ(map.regions[0].center_y_mm, 2500.0);
    EXPECT_DOUBLE_EQ(map.regions[1].center_x_mm, -1500.0);
    EXPECT_DOUBLE_EQ(map.regions[1].center_y_mm, 2500.0);
    EXPECT_DOUBLE_EQ(map.regions[2].center_x_mm, 1500.0);
    EXPECT_DOUBLE_EQ(map.regions[2].center_y_mm, -2500.0);
    EXPECT_DOUBLE_EQ(map.regions[3].center_x_mm, -1500.0);
    EXPECT_DOUBLE_EQ(map.regions[3].center_y_mm, -2500.0);
}

TEST(MapCompileRegionMirror, PerRegionOptOutSuppressesCopy) {
    ManifestSpec spec = flatSlabSpec();
    spec.mirror = MirrorMode::k_e;
    RegionPlacement no_mirror;
    no_mirror.mirror = false;
    addRegion(&spec, makeCircleRegion(2000.0, 0.0, 500.0), no_mirror);
    GameMap const map = bakeMap(spec, flatSlabImages());
    EXPECT_EQ(map.regions.size(), 1u);
}

TEST(MapCompileRegionMirror, MirroredMapRegionIndexSatisfiesSupersetProperty) {
    ManifestSpec spec = flatSlabSpec();
    spec.mirror = MirrorMode::k_ne;
    addRegion(&spec, makeCircleRegion(2500.0, 1500.0, 900.0));
    Region wall;
    wall.shape = RegionShape::k_wall;
    wall.sign = RegionSign::k_solid;
    wall.extent = RegionExtent::k_layer_offset;
    wall.base_layer = 0;
    wall.z_min_mm = 0.0;
    wall.z_max_mm = 1000.0;
    wall.ax_mm = 500.0;
    wall.ay_mm = 500.0;
    wall.bx_mm = 3000.0;
    wall.by_mm = 2000.0;
    wall.half_width_mm = 300.0;
    addRegion(&spec, wall);

    GameMap const map = bakeMap(spec, flatSlabImages());
    ASSERT_EQ(map.regions.size(), 8u);  // 2 authored regions, each quadrupled
    EXPECT_TRUE(regionIndexIsSupersetOfExactOverlap(map));
}

TEST(MapCompileExport, SerializeRoundTripsRegionMirrorOptOut) {
    ManifestSpec spec = flatSlabSpec();
    RegionPlacement no_mirror;
    no_mirror.mirror = false;
    addRegion(&spec, makeCircleRegion(0.0, 0.0, 1000.0), no_mirror);

    ManifestSpec const p = parseManifest(serializeManifest(spec));
    ASSERT_EQ(p.region_placements.size(), 1u);
    EXPECT_FALSE(p.region_placements[0].mirror);
}

// --- rotatePointQuarterTurns / transformMapOrientation -----------------------

TEST(MapCompileOrientation, RotatePointQuarterTurnsMapsEachTurn) {
    RegionPoint const p{1000.0, 0.0};
    RegionPoint const k1 = rotatePointQuarterTurns(p, 1);
    EXPECT_DOUBLE_EQ(k1.x_mm, 0.0);
    EXPECT_DOUBLE_EQ(k1.y_mm, 1000.0);

    RegionPoint const k2 = rotatePointQuarterTurns(p, 2);
    EXPECT_DOUBLE_EQ(k2.x_mm, -1000.0);
    EXPECT_DOUBLE_EQ(k2.y_mm, 0.0);

    RegionPoint const k3 = rotatePointQuarterTurns(p, 3);
    EXPECT_DOUBLE_EQ(k3.x_mm, 0.0);
    EXPECT_DOUBLE_EQ(k3.y_mm, -1000.0);

    RegionPoint const k0 = rotatePointQuarterTurns(p, 0);
    EXPECT_DOUBLE_EQ(k0.x_mm, p.x_mm);
    EXPECT_DOUBLE_EQ(k0.y_mm, p.y_mm);
}

TEST(MapCompileOrientation, RotatePointQuarterTurnsRejectsOutOfRange) {
    RegionPoint const p{1000.0, 0.0};
    EXPECT_THROW(rotatePointQuarterTurns(p, 4), std::invalid_argument);
    EXPECT_THROW(rotatePointQuarterTurns(p, -1), std::invalid_argument);
}

// A 3-wide, 2-high layer with a distinct value per cell (heights_m[iy*3+ix] = ix*10 + iy) so the
// index rule for a turn/flip can be pinned exactly, plus a normal not aligned to either axis.
MapLayer threeByTwoLayer() {
    MapLayer layer;
    layer.grid_width = 3;
    layer.grid_height = 2;
    layer.heights_m = {0.0f, 10.0f, 20.0f, 1.0f, 11.0f, 21.0f};
    layer.normals_xyz_m.resize(layer.heights_m.size() * 3);
    for (std::size_t i = 0; i < layer.heights_m.size(); ++i) {
        layer.normals_xyz_m[i * 3 + 0] = 0.6f;
        layer.normals_xyz_m[i * 3 + 1] = 0.0f;
        layer.normals_xyz_m[i * 3 + 2] = 0.8f;
    }
    return layer;
}

GameMap threeByTwoMap() {
    GameMap map;
    map.cell_size_m = 1.0;
    map.width_m = 2.0;  // (3 - 1) * 1 m
    map.depth_m = 1.0;  // (2 - 1) * 1 m
    map.layers.push_back(threeByTwoLayer());
    buildRegionIndex(&map);
    return map;
}

// A flat, single-layer map just big enough to hold the structures/regions/zones/objectives the
// orientation tests below place on it -- the grid content itself is irrelevant to those.
GameMap minimalMapWithLayer() {
    GameMap map;
    map.cell_size_m = 1.0;
    map.width_m = 8.0;
    map.depth_m = 8.0;
    MapLayer layer;
    layer.grid_width = 9;
    layer.grid_height = 9;
    layer.heights_m.assign(81, 0.0f);
    layer.normals_xyz_m.assign(81 * 3, 0.0f);
    for (std::size_t i = 0; i < 81; ++i) layer.normals_xyz_m[i * 3 + 2] = 1.0f;
    map.layers.push_back(std::move(layer));
    buildRegionIndex(&map);
    return map;
}

TEST(MapCompileOrientation, IdentityLeavesGridStructuresAndPointsUnchanged) {
    GameMap map = threeByTwoMap();
    map.structures.push_back(makeBox(500.0, -300.0, 100.0, 0.4));
    map.region_points = {{100.0, 200.0}, {300.0, 400.0}};
    Region circle;
    circle.shape = RegionShape::k_circle;
    circle.center_x_mm = 100.0;
    circle.center_y_mm = -50.0;
    circle.radius_mm = 40.0;
    map.regions.push_back(circle);
    map.objectives.push_back(MapObjective{ObjectiveKind::k_flag_stand, 1, 10.0, 20.0, 30.0});

    GameMap const original = map;
    GameMap const result = transformMapOrientation(std::move(map), false, 0);

    EXPECT_EQ(result.layers[0].heights_m, original.layers[0].heights_m);
    EXPECT_EQ(result.layers[0].normals_xyz_m, original.layers[0].normals_xyz_m);
    EXPECT_DOUBLE_EQ(result.width_m, original.width_m);
    EXPECT_DOUBLE_EQ(result.depth_m, original.depth_m);

    ASSERT_EQ(result.structures.size(), 1u);
    EXPECT_DOUBLE_EQ(result.structures[0].center_x_mm, original.structures[0].center_x_mm);
    EXPECT_DOUBLE_EQ(result.structures[0].center_y_mm, original.structures[0].center_y_mm);
    EXPECT_DOUBLE_EQ(result.structures[0].yaw_rad, original.structures[0].yaw_rad);

    ASSERT_EQ(result.region_points.size(), original.region_points.size());
    for (std::size_t i = 0; i < original.region_points.size(); ++i) {
        EXPECT_DOUBLE_EQ(result.region_points[i].x_mm, original.region_points[i].x_mm);
        EXPECT_DOUBLE_EQ(result.region_points[i].y_mm, original.region_points[i].y_mm);
    }

    ASSERT_EQ(result.objectives.size(), 1u);
    EXPECT_DOUBLE_EQ(result.objectives[0].x_mm, original.objectives[0].x_mm);
    EXPECT_DOUBLE_EQ(result.objectives[0].y_mm, original.objectives[0].y_mm);
}

TEST(MapCompileOrientation, OneTurnRemapsA3x2GridToA2x3GridByTheIndexRule) {
    GameMap const map = threeByTwoMap();
    GameMap const result = transformMapOrientation(map, false, 1);

    ASSERT_EQ(result.layers.size(), 1u);
    MapLayer const& layer = result.layers[0];
    EXPECT_EQ(layer.grid_width, 2u);
    EXPECT_EQ(layer.grid_height, 3u);
    EXPECT_DOUBLE_EQ(result.width_m, 1.0);  // swapped: old depth_m
    EXPECT_DOUBLE_EQ(result.depth_m, 2.0);  // swapped: old width_m

    std::vector<float> const expected_heights = {1.0f, 0.0f, 11.0f, 10.0f, 21.0f, 20.0f};
    ASSERT_EQ(layer.heights_m.size(), expected_heights.size());
    for (std::size_t i = 0; i < expected_heights.size(); ++i) {
        EXPECT_FLOAT_EQ(layer.heights_m[i], expected_heights[i]) << "cell " << i;
        // normal (0.6, 0, 0.8) -> (0, 0.6, 0.8) per (nx, ny) -> (-ny, nx).
        EXPECT_NEAR(layer.normals_xyz_m[i * 3 + 0], 0.0f, 1e-6f) << i;
        EXPECT_NEAR(layer.normals_xyz_m[i * 3 + 1], 0.6f, 1e-6f) << i;
        EXPECT_NEAR(layer.normals_xyz_m[i * 3 + 2], 0.8f, 1e-6f) << i;
    }
}

TEST(MapCompileOrientation, FlipReversesColumnsAndKeepsWidth) {
    GameMap const map = threeByTwoMap();
    GameMap const result = transformMapOrientation(map, true, 0);

    ASSERT_EQ(result.layers.size(), 1u);
    MapLayer const& layer = result.layers[0];
    EXPECT_EQ(layer.grid_width, 3u);
    EXPECT_EQ(layer.grid_height, 2u);
    EXPECT_DOUBLE_EQ(result.width_m, map.width_m);
    EXPECT_DOUBLE_EQ(result.depth_m, map.depth_m);

    std::vector<float> const expected_heights = {20.0f, 10.0f, 0.0f, 21.0f, 11.0f, 1.0f};
    ASSERT_EQ(layer.heights_m.size(), expected_heights.size());
    for (std::size_t i = 0; i < expected_heights.size(); ++i) {
        EXPECT_FLOAT_EQ(layer.heights_m[i], expected_heights[i]) << "cell " << i;
        // normal (0.6, 0, 0.8) -> (-0.6, 0, 0.8): nx negates, y/z untouched by a flip.
        EXPECT_NEAR(layer.normals_xyz_m[i * 3 + 0], -0.6f, 1e-6f) << i;
        EXPECT_NEAR(layer.normals_xyz_m[i * 3 + 1], 0.0f, 1e-6f) << i;
        EXPECT_NEAR(layer.normals_xyz_m[i * 3 + 2], 0.8f, 1e-6f) << i;
    }
}

TEST(MapCompileOrientation, FourQuarterTurnsComposeToIdentity) {
    GameMap map = threeByTwoMap();
    map.structures.push_back(makeBox(500.0, -300.0, 100.0, 0.4));
    map.region_points = {{100.0, 200.0}, {300.0, 400.0}};

    GameMap const original = map;
    GameMap result = map;
    for (int i = 0; i < 4; ++i) {
        result = transformMapOrientation(std::move(result), false, 1);
    }

    ASSERT_EQ(result.layers.size(), 1u);
    EXPECT_EQ(result.layers[0].grid_width, original.layers[0].grid_width);
    EXPECT_EQ(result.layers[0].grid_height, original.layers[0].grid_height);
    ASSERT_EQ(result.layers[0].heights_m.size(), original.layers[0].heights_m.size());
    for (std::size_t i = 0; i < original.layers[0].heights_m.size(); ++i) {
        EXPECT_FLOAT_EQ(result.layers[0].heights_m[i], original.layers[0].heights_m[i]) << i;
    }
    EXPECT_DOUBLE_EQ(result.width_m, original.width_m);
    EXPECT_DOUBLE_EQ(result.depth_m, original.depth_m);

    ASSERT_EQ(result.structures.size(), 1u);
    EXPECT_NEAR(result.structures[0].center_x_mm, original.structures[0].center_x_mm, 1e-6);
    EXPECT_NEAR(result.structures[0].center_y_mm, original.structures[0].center_y_mm, 1e-6);
    EXPECT_NEAR(result.structures[0].yaw_rad, original.structures[0].yaw_rad, 1e-9);

    ASSERT_EQ(result.region_points.size(), original.region_points.size());
    for (std::size_t i = 0; i < original.region_points.size(); ++i) {
        EXPECT_NEAR(result.region_points[i].x_mm, original.region_points[i].x_mm, 1e-6);
        EXPECT_NEAR(result.region_points[i].y_mm, original.region_points[i].y_mm, 1e-6);
    }
}

TEST(MapCompileOrientation, StructureCentreAndYawUnderOneTurn) {
    GameMap map = minimalMapWithLayer();
    StructurePrimitive box = makeBox(1000.0, 2000.0, 500.0, 0.3);
    box.style.outline_color = LayerRgba{0.75f, 0.0f, 1.0f, 1.0f};
    map.structures.push_back(box);
    GameMap const result = transformMapOrientation(std::move(map), false, 1);
    ASSERT_EQ(result.structures.size(), 1u);
    EXPECT_NEAR(result.structures[0].center_x_mm, -2000.0, 1e-9);
    EXPECT_NEAR(result.structures[0].center_y_mm, 1000.0, 1e-9);
    EXPECT_NEAR(result.structures[0].yaw_rad, 0.3 + k_pi / 2.0, 1e-9);
    EXPECT_EQ(result.structures[0].style, box.style);
}

TEST(MapCompileOrientation, StructureCentreAndYawUnderFlip) {
    GameMap map = minimalMapWithLayer();
    map.structures.push_back(makeBox(1000.0, 2000.0, 500.0, 0.3));
    GameMap const result = transformMapOrientation(std::move(map), true, 0);
    ASSERT_EQ(result.structures.size(), 1u);
    EXPECT_NEAR(result.structures[0].center_x_mm, -1000.0, 1e-9);
    EXPECT_NEAR(result.structures[0].center_y_mm, 2000.0, 1e-9);
    EXPECT_NEAR(result.structures[0].yaw_rad, k_pi - 0.3, 1e-9);
}

TEST(MapCompileOrientation, TwoTurnsNegateAStructuresCentre) {
    GameMap map = minimalMapWithLayer();
    map.structures.push_back(makeBox(1000.0, 2000.0, 500.0, 0.3));
    GameMap const result = transformMapOrientation(std::move(map), false, 2);
    ASSERT_EQ(result.structures.size(), 1u);
    EXPECT_NEAR(result.structures[0].center_x_mm, -1000.0, 1e-9);
    EXPECT_NEAR(result.structures[0].center_y_mm, -2000.0, 1e-9);
}

TEST(MapCompileOrientation, YawWrapsIntoTheHalfOpenPiRange) {
    GameMap map = minimalMapWithLayer();
    map.structures.push_back(makeBox(0.0, 0.0, 0.0, 3.0));
    GameMap const result = transformMapOrientation(std::move(map), false, 1);
    ASSERT_EQ(result.structures.size(), 1u);
    double const yaw = result.structures[0].yaw_rad;
    EXPECT_GT(yaw, -k_pi);
    EXPECT_LE(yaw, k_pi);
    EXPECT_NEAR(yaw, std::remainder(3.0 + k_pi / 2.0, 2.0 * k_pi), 1e-9);
}

TEST(MapCompileOrientation, StructureContainsPointAgreesBeforeAndAfterOneTurn) {
    StructurePrimitive box;
    box.kind = StructureKind::k_box;
    box.center_x_mm = 3000.0;
    box.center_y_mm = 1000.0;
    box.center_z_mm = 500.0;
    box.half_x_mm = 800.0;
    box.half_y_mm = 400.0;
    box.half_z_mm = 500.0;

    GameMap map = minimalMapWithLayer();
    map.structures.push_back(box);
    GameMap const result = transformMapOrientation(std::move(map), false, 1);
    ASSERT_EQ(result.structures.size(), 1u);
    StructurePrimitive const& rotated_box = result.structures[0];

    Vec3<double> const inside{3000.0, 1000.0, 500.0};
    Vec3<double> const outside{3000.0, 1000.0, 5000.0};              // well above the box's top
    Vec3<double> const inside_after{-inside.y, inside.x, inside.z};  // T(p) for k=1
    Vec3<double> const outside_after{-outside.y, outside.x, outside.z};

    EXPECT_TRUE(structureContainsPoint(box, inside));
    EXPECT_TRUE(structureContainsPoint(rotated_box, inside_after));
    EXPECT_FALSE(structureContainsPoint(box, outside));
    EXPECT_FALSE(structureContainsPoint(rotated_box, outside_after));
}

TEST(MapCompileOrientation, RegionCircleWallAndObjectiveTransformByThePointRule) {
    GameMap map = minimalMapWithLayer();

    Region circle;
    circle.shape = RegionShape::k_circle;
    circle.sign = RegionSign::k_void;
    circle.extent = RegionExtent::k_z_span;
    circle.center_x_mm = 1000.0;
    circle.center_y_mm = 2000.0;
    circle.radius_mm = 500.0;
    circle.z_min_mm = 10.0;
    circle.z_max_mm = 20.0;
    map.regions.push_back(circle);

    Region wall;
    wall.shape = RegionShape::k_wall;
    wall.sign = RegionSign::k_solid;
    wall.extent = RegionExtent::k_layer_offset;
    wall.ax_mm = -500.0;
    wall.ay_mm = 1000.0;
    wall.bx_mm = 1500.0;
    wall.by_mm = 3000.0;
    wall.half_width_mm = 250.0;
    map.regions.push_back(wall);

    map.objectives.push_back(MapObjective{ObjectiveKind::k_flag_stand, 2, -2000.0, 500.0, 900.0});

    GameMap const result = transformMapOrientation(std::move(map), false, 1);

    ASSERT_EQ(result.regions.size(), 2u);
    Region const& rc = result.regions[0];
    EXPECT_DOUBLE_EQ(rc.center_x_mm, -2000.0);
    EXPECT_DOUBLE_EQ(rc.center_y_mm, 1000.0);
    EXPECT_DOUBLE_EQ(rc.radius_mm, 500.0);
    EXPECT_DOUBLE_EQ(rc.z_min_mm, 10.0);
    EXPECT_DOUBLE_EQ(rc.z_max_mm, 20.0);

    Region const& rw = result.regions[1];
    EXPECT_DOUBLE_EQ(rw.ax_mm, -1000.0);
    EXPECT_DOUBLE_EQ(rw.ay_mm, -500.0);
    EXPECT_DOUBLE_EQ(rw.bx_mm, -3000.0);
    EXPECT_DOUBLE_EQ(rw.by_mm, 1500.0);
    EXPECT_DOUBLE_EQ(rw.half_width_mm, 250.0);

    ASSERT_EQ(result.objectives.size(), 1u);
    MapObjective const& ro = result.objectives[0];
    EXPECT_DOUBLE_EQ(ro.x_mm, -500.0);
    EXPECT_DOUBLE_EQ(ro.y_mm, -2000.0);
    EXPECT_DOUBLE_EQ(ro.z_mm, 900.0);
    EXPECT_EQ(ro.team_id, 2);
}

TEST(MapCompileOrientation, PolygonVertexOrderPreservedUnderRotationReversedUnderFlip) {
    GameMap map = minimalMapWithLayer();
    map.region_points = {{0.0, 0.0}, {1000.0, 0.0}, {500.0, 1000.0}};
    SpawnZone zone;
    zone.footprint.shape = RegionShape::k_polygon;
    zone.footprint.first_point = 0;
    zone.footprint.point_count = 3;
    zone.team_id = 1;
    map.spawn_zones.push_back(zone);

    GameMap const rotated = transformMapOrientation(map, false, 1);
    ASSERT_EQ(rotated.region_points.size(), 3u);
    for (int i = 0; i < 3; ++i) {
        RegionPoint const expected = rotatePointQuarterTurns(map.region_points[i], 1);
        EXPECT_DOUBLE_EQ(rotated.region_points[i].x_mm, expected.x_mm) << i;
        EXPECT_DOUBLE_EQ(rotated.region_points[i].y_mm, expected.y_mm) << i;
    }

    GameMap const flipped = transformMapOrientation(map, true, 0);
    ASSERT_EQ(flipped.region_points.size(), 3u);
    for (int i = 0; i < 3; ++i) {
        RegionPoint const& original = map.region_points[2 - i];
        EXPECT_DOUBLE_EQ(flipped.region_points[i].x_mm, -original.x_mm) << i;
        EXPECT_DOUBLE_EQ(flipped.region_points[i].y_mm, original.y_mm) << i;
    }
}

TEST(MapCompileOrientation, RigidInvariantPreservesSampleGroundAndNormalUnderOneTurn) {
    constexpr std::uint32_t k_n = 7;
    constexpr double k_cell_mm = 1000.0;
    constexpr double k_slope_x = 0.15;
    constexpr double k_slope_y = -0.05;
    GameMap map;
    map_fixtures_detail::initExtent(&map, k_n, k_n, k_cell_mm);
    map.layers.push_back(map_fixtures_detail::buildTiltedLayer(
        k_n, k_n, k_cell_mm, k_slope_x, k_slope_y,
        [](double x_mm, double y_mm) { return k_slope_x * x_mm + k_slope_y * y_mm; }));
    buildRegionIndex(&map);

    GameMap const result = transformMapOrientation(map, false, 1);

    std::vector<std::pair<double, double>> const points = {
        {0.0, 0.0}, {1500.0, -800.0}, {-2000.0, 500.0}, {700.0, 2100.0}, {-1200.0, -1600.0}};
    for (auto const [x_mm, y_mm] : points) {
        double const rx_mm = -y_mm;
        double const ry_mm = x_mm;
        GroundSample const before = sampleGround(map, x_mm * mm, y_mm * mm);
        GroundSample const after = sampleGround(result, rx_mm * mm, ry_mm * mm);
        EXPECT_QUANTITY_NEAR(before.height_mm, after.height_mm, 1e-6 * mm);
        EXPECT_NEAR(after.normal_x, -before.normal_y, 1e-6);
        EXPECT_NEAR(after.normal_y, before.normal_x, 1e-6);
        EXPECT_NEAR(after.normal_z, before.normal_z, 1e-6);
    }
}

TEST(MapCompileOrientation, RegionIndexSatisfiesSupersetPropertyAfterOneTurn) {
    ManifestSpec spec = flatSlabSpec();
    addRegion(&spec, makeCircleRegion(1000.0, -500.0, 1500.0));
    Region wall;
    wall.shape = RegionShape::k_wall;
    wall.sign = RegionSign::k_solid;
    wall.extent = RegionExtent::k_layer_offset;
    wall.base_layer = 0;
    wall.z_min_mm = 0.0;
    wall.z_max_mm = 1000.0;
    wall.ax_mm = -2000.0;
    wall.ay_mm = -2000.0;
    wall.bx_mm = 2000.0;
    wall.by_mm = 2000.0;
    wall.half_width_mm = 300.0;
    addRegion(&spec, wall);

    GameMap const map = bakeMap(spec, flatSlabImages());
    GameMap const result = transformMapOrientation(map, false, 1);
    EXPECT_TRUE(regionIndexIsSupersetOfExactOverlap(result));
}

TEST(MapCompileOrientation, RejectsOutOfRangeQuarterTurns) {
    GameMap const map = minimalMapWithLayer();
    EXPECT_THROW(transformMapOrientation(map, false, 4), std::invalid_argument);
    EXPECT_THROW(transformMapOrientation(map, false, -1), std::invalid_argument);
}

TEST(MapCompileOrientation, RejectsMismatchedLayerGridSizes) {
    GameMap map = minimalMapWithLayer();
    MapLayer mismatched;
    mismatched.grid_width = 4;
    mismatched.grid_height = 4;
    mismatched.heights_m.assign(16, 0.0f);
    mismatched.normals_xyz_m.assign(16 * 3, 0.0f);
    map.layers.push_back(mismatched);
    EXPECT_THROW(transformMapOrientation(map, false, 1), std::invalid_argument);
}

TEST(MapCompileOrientation, FlipXNegatesPlayBoundsX) {
    GameMap map = minimalMapWithLayer();
    map.play_bounds = PlayBoundsMm{-10000.0, 20000.0, -5000.0, 5000.0};
    GameMap const result = transformMapOrientation(std::move(map), true, 0);
    ASSERT_TRUE(result.play_bounds.has_value());
    EXPECT_DOUBLE_EQ(result.play_bounds->min_x_mm, -20000.0);
    EXPECT_DOUBLE_EQ(result.play_bounds->max_x_mm, 10000.0);
    EXPECT_DOUBLE_EQ(result.play_bounds->min_y_mm, -5000.0);
    EXPECT_DOUBLE_EQ(result.play_bounds->max_y_mm, 5000.0);
}

TEST(MapCompileOrientation, OneQuarterTurnSwapsPlayBoundsAxes) {
    GameMap map = minimalMapWithLayer();
    map.play_bounds = PlayBoundsMm{-10000.0, 20000.0, -5000.0, 5000.0};
    GameMap const result = transformMapOrientation(std::move(map), false, 1);
    ASSERT_TRUE(result.play_bounds.has_value());
    EXPECT_DOUBLE_EQ(result.play_bounds->min_x_mm, -5000.0);
    EXPECT_DOUBLE_EQ(result.play_bounds->max_x_mm, 5000.0);
    EXPECT_DOUBLE_EQ(result.play_bounds->min_y_mm, -10000.0);
    EXPECT_DOUBLE_EQ(result.play_bounds->max_y_mm, 20000.0);
}

TEST(MapCompileOrientation, FullExtentPlayBoundsOnNonSquareMapTracksTheNewExtentAfterOneTurn) {
    GameMap map;
    map.cell_size_m = 1.0;
    map.width_m = 8.0;
    map.depth_m = 4.0;
    MapLayer layer;
    layer.grid_width = 9;
    layer.grid_height = 5;
    layer.heights_m.assign(45, 0.0f);
    layer.normals_xyz_m.assign(45 * 3, 0.0f);
    for (std::size_t i = 0; i < 45; ++i) layer.normals_xyz_m[i * 3 + 2] = 1.0f;
    map.layers.push_back(std::move(layer));
    buildRegionIndex(&map);
    map.play_bounds = PlayBoundsMm{-4000.0, 4000.0, -2000.0, 2000.0};  // the map's own extent

    GameMap const result = transformMapOrientation(std::move(map), false, 1);
    EXPECT_DOUBLE_EQ(result.width_m, 4.0);
    EXPECT_DOUBLE_EQ(result.depth_m, 8.0);
    ASSERT_TRUE(result.play_bounds.has_value());
    EXPECT_EQ(*result.play_bounds, (PlayBoundsMm{-2000.0, 2000.0, -4000.0, 4000.0}));
}

// --- bake: orientation wiring (bakeMap applies transformMapOrientation) ------

TEST(MapCompileBake, RotateQuarterTurnsAppliesToStructuresZonesAndExtent) {
    ManifestSpec spec = specWithLayers(4000.0, {{0.0, 1.0}});
    spec.rotate_quarter_turns = 1;
    addStructure(&spec, makeBox(1000.0, 2000.0, 3000.0, 0.0), {});

    SpawnZone zone;
    zone.footprint.shape = RegionShape::k_circle;
    zone.footprint.center_x_mm = 500.0;
    zone.footprint.center_y_mm = -1000.0;
    zone.footprint.radius_mm = 200.0;
    zone.team_id = 1;
    spec.spawn_zones.push_back(zone);
    spec.zone_placements.push_back(ZonePlacement{});

    std::uint32_t const w = 5, h = 3;
    GameMap const map = bakeMap(
        spec, {makeImage(w, h, std::vector<std::uint16_t>(static_cast<std::size_t>(w) * h, 0))});

    EXPECT_DOUBLE_EQ(map.width_m, 8.0);   // swapped: old depth_m, (3 - 1) * 4 m
    EXPECT_DOUBLE_EQ(map.depth_m, 16.0);  // swapped: old width_m, (5 - 1) * 4 m

    ASSERT_EQ(map.structures.size(), 1u);
    EXPECT_NEAR(map.structures[0].center_x_mm, -2000.0, 1e-6);
    EXPECT_NEAR(map.structures[0].center_y_mm, 1000.0, 1e-6);

    ASSERT_EQ(map.spawn_zones.size(), 1u);
    EXPECT_NEAR(map.spawn_zones[0].footprint.center_x_mm, 1000.0, 1e-6);
    EXPECT_NEAR(map.spawn_zones[0].footprint.center_y_mm, 500.0, 1e-6);
}

TEST(MapCompileBake, RotateQuarterTurnsCompensatesSkyboxYaw) {
    // The same left/right-split red/blue equirect as
    // MapCompileSkyboxBake.YawNinetySwapsPlusXPlusYDominantColour.
    std::uint32_t const w = 2048, h = 8;
    std::vector<std::uint8_t> rgba(static_cast<std::size_t>(w) * h * 4);
    for (std::uint32_t col = 0; col < w; ++col) {
        double const u = (static_cast<double>(col) + 0.5) / static_cast<double>(w);
        double const lon_deg = (0.5 - u) * 360.0;
        bool const red = std::abs(lon_deg) <= 45.0;
        for (std::uint32_t row = 0; row < h; ++row) {
            std::size_t const p = (static_cast<std::size_t>(row) * w + col) * 4;
            rgba[p + 0] = red ? 255 : 0;
            rgba[p + 1] = 0;
            rgba[p + 2] = red ? 0 : 255;
            rgba[p + 3] = 255;
        }
    }
    SkyboxImage const sky_img = makeSkyImage(w, h, rgba);
    std::uint32_t const face_size = 64;

    ManifestSpec plain = specWithLayers(4000.0, {{0.0, 1.0}});
    SkyboxSource src90;
    src90.equirect_path = "sky.jpg";
    src90.face_size = face_size;
    src90.yaw_deg = 90.0;
    plain.skybox = src90;
    GameMap const baseline = bakeMap(plain, {makeImage(2, 2, {0, 0, 0, 0})}, sky_img);

    ManifestSpec rotated = specWithLayers(4000.0, {{0.0, 1.0}});
    SkyboxSource src0;
    src0.equirect_path = "sky.jpg";
    src0.face_size = face_size;
    src0.yaw_deg = 0.0;
    rotated.skybox = src0;
    rotated.rotate_quarter_turns = 1;
    GameMap const turned = bakeMap(rotated, {makeImage(2, 2, {0, 0, 0, 0})}, sky_img);

    auto const is_all_colour = [&](Skybox const& sky, int face, bool red) {
        for (std::uint32_t row = 0; row < face_size; ++row) {
            for (std::uint32_t col = 0; col < face_size; ++col) {
                std::uint8_t const r = skyFacePixel(sky, face, row, col, 0);
                std::uint8_t const b = skyFacePixel(sky, face, row, col, 2);
                bool const matches = red ? (r == 255 && b == 0) : (r == 0 && b == 255);
                if (!matches) return false;
            }
        }
        return true;
    };
    EXPECT_TRUE(is_all_colour(baseline.skybox, 0, false));  // +X blue at yaw 90
    EXPECT_TRUE(is_all_colour(turned.skybox, 0, false));    // rotate_quarter_turns:1 compensates
    EXPECT_TRUE(is_all_colour(baseline.skybox, 2, true));   // +Y red at yaw 90
    EXPECT_TRUE(is_all_colour(turned.skybox, 2, true));
}

// --- decode: skybox equirect image (loadSkyboxImage) --------------------------

TEST(MapCompileSkyboxImage, LoadsAnRgbPngWidenedToRgba) {
    std::uint32_t const w = 2, h = 2;
    std::vector<std::uint8_t> const pixels = {
        10, 20, 30, 40,  50,  60,   // row 0: (10,20,30) (40,50,60)
        70, 80, 90, 100, 110, 120,  // row 1
    };
    std::string const path = tempDir() + "/sky_rgb.png";
    writeRgbaTestPng(path, w, h, 3, pixels);

    SkyboxImage const img = loadSkyboxImage(path);
    EXPECT_EQ(img.width, w);
    EXPECT_EQ(img.height, h);
    ASSERT_EQ(img.rgba.size(), static_cast<std::size_t>(w) * h * 4);
    EXPECT_EQ(img.rgba[0], 10);
    EXPECT_EQ(img.rgba[1], 20);
    EXPECT_EQ(img.rgba[2], 30);
    EXPECT_EQ(img.rgba[3], 255);  // widened: opaque alpha (stb_image's fill value)
    EXPECT_EQ(img.rgba[4], 40);
    EXPECT_EQ(img.rgba[5], 50);
    EXPECT_EQ(img.rgba[6], 60);
    EXPECT_EQ(img.rgba[7], 255);
}

TEST(MapCompileSkyboxImage, LoadsAnRgbaPngUnchanged) {
    std::uint32_t const w = 2, h = 1;
    std::vector<std::uint8_t> const pixels = {1, 2, 3, 4, 5, 6, 7, 8};
    std::string const path = tempDir() + "/sky_rgba.png";
    writeRgbaTestPng(path, w, h, 4, pixels);

    SkyboxImage const img = loadSkyboxImage(path);
    EXPECT_EQ(img.width, w);
    EXPECT_EQ(img.height, h);
    ASSERT_EQ(img.rgba.size(), pixels.size());
    EXPECT_EQ(img.rgba, pixels);
}

TEST(MapCompileSkyboxImage, ThrowsOnMissingFile) {
    EXPECT_THROW(loadSkyboxImage(tempDir() + "/does_not_exist.png"), std::runtime_error);
}

TEST(MapCompileSkyboxImage, ThrowsOnInvalidImageBytes) {
    std::string const path = tempDir() + "/garbage.png";
    std::ofstream out(path, std::ios::binary);
    out << "not a real image";
    out.close();
    EXPECT_THROW(loadSkyboxImage(path), std::runtime_error);
}

// --- export: PNG / manifest / round-trip ------------------------------------

TEST(MapCompileExport, PngRoundTripsSamples) {
    LayerImage const img = makeImage(3, 2, {0, 12345, 65535, 1, 40000, 7});
    std::string const path = tempDir() + "/rt.png";
    writeHeightmapPng(path, img);
    LayerImage const back = loadHeightmapPng(path);
    EXPECT_EQ(back.width, 3u);
    EXPECT_EQ(back.height, 2u);
    ASSERT_EQ(back.samples.size(), img.samples.size());
    for (std::size_t i = 0; i < img.samples.size(); ++i) {
        EXPECT_EQ(back.samples[i], img.samples[i]);
    }
}

TEST(MapCompileExport, QuantizeDecodesWithinHalfStep) {
    MapLayer layer;
    layer.grid_width = 4;
    layer.grid_height = 3;
    layer.heights_m.resize(12);
    layer.normals_xyz_m.assign(36, 0.0f);
    for (std::size_t i = 0; i < 12; ++i) layer.heights_m[i] = static_cast<float>(-5.0 + i * 1.37);
    QuantizedLayer const q = quantizeLayer(layer);
    for (std::size_t i = 0; i < 12; ++i) {
        double const decoded = q.z_zero_mm + q.image.samples[i] * q.z_step_mm;
        double const orig = static_cast<double>(layer.heights_m[i]) * 1000.0;
        EXPECT_LE(std::abs(decoded - orig), q.z_step_mm / 2.0 + 1e-6);
    }
}

TEST(MapCompileExport, SerializeRoundTripsThroughParse) {
    ManifestSpec spec = specWithLayers(4000.0, {{-20000.0, 2.0}});
    spec.layers[0].heightmap_path = "g0.png";
    spec.mirror = MirrorMode::k_se;
    addStructure(&spec, makeBox(1000.0, 2000.0, 3000.0, 0.5), {});
    StructurePrimitive arc;
    arc.kind = StructureKind::k_arc;
    arc.center_x_mm = -5000.0;
    arc.center_z_mm = 4000.0;
    arc.radius_mm = 2000.0;
    arc.sweep_start_rad = 0.25;
    arc.sweep_rad = 1.5;
    arc.length_mm = 8000.0;
    arc.arc_concave = false;
    arc.thickness_mm = 450.0;
    arc.arc_edge = ArcEdge::k_rounded;
    StructurePlacement grounded;
    grounded.ground_relative = true;
    addStructure(&spec, arc, grounded);

    ManifestSpec const p = parseManifest(serializeManifest(spec));
    EXPECT_EQ(p.mirror, MirrorMode::k_se);
    EXPECT_DOUBLE_EQ(p.cell_size_mm, 4000.0);
    ASSERT_EQ(p.structures.size(), 2u);
    EXPECT_EQ(p.structures[0].kind, StructureKind::k_box);
    EXPECT_DOUBLE_EQ(p.structures[0].center_y_mm, 2000.0);
    EXPECT_NEAR(p.structures[0].yaw_rad, 0.5, 1e-9);
    EXPECT_EQ(p.structures[1].kind, StructureKind::k_arc);
    EXPECT_DOUBLE_EQ(p.structures[1].radius_mm, 2000.0);
    EXPECT_NEAR(p.structures[1].sweep_start_rad, 0.25, 1e-9);
    EXPECT_DOUBLE_EQ(p.structures[1].thickness_mm, 450.0);
    EXPECT_EQ(p.structures[1].arc_edge, ArcEdge::k_rounded);
    EXPECT_FALSE(p.structures[1].arc_concave);
    EXPECT_TRUE(p.placements[1].ground_relative);
}

TEST(MapCompileExport, SerializeOmitsDefaultStyleAndOrientationKeys) {
    ManifestSpec const spec = specWithLayers(4000.0, {{0.0, 1.0}});
    std::string const json = serializeManifest(spec);
    for (char const* key : {"fill_color", "grid_color", "height_line_color", "flip_x",
                            "rotate_quarter_turns", "play_bounds", "structure_fill_color",
                            "structure_grid_color", "structure_outline_color"}) {
        EXPECT_EQ(json.find(key), std::string::npos) << "unexpected key " << key;
    }
}

TEST(MapCompileExport, SerializeRoundTripsStructureStyle) {
    ManifestSpec spec = specWithLayers(4000.0, {{0.0, 1.0}});
    spec.structure_style.fill_color = LayerRgba{0.1f, 0.2f, 0.3f, 1.0f};
    spec.structure_style.outline_color = LayerRgba{0.75f, 0.0f, 1.0f, 1.0f};
    StructurePlacement placement;
    placement.outline_color = LayerRgba{1.0f, 1.0f, 0.0f, 1.0f};
    addStructure(&spec, makeBox(1000.0, 0.0, 0.0, 0.0), placement);

    std::string const json = serializeManifest(spec);
    EXPECT_NE(json.find("structure_fill_color"), std::string::npos);
    EXPECT_NE(json.find("structure_outline_color"), std::string::npos);
    EXPECT_EQ(json.find("structure_grid_color"), std::string::npos);  // left at default

    ManifestSpec const p = parseManifest(json);
    EXPECT_EQ(p.structure_style, spec.structure_style);
    ASSERT_EQ(p.placements.size(), 1u);
    EXPECT_FALSE(p.placements[0].fill_color.has_value());
    ASSERT_TRUE(p.placements[0].outline_color.has_value());
    EXPECT_EQ(*p.placements[0].outline_color, *placement.outline_color);
}

TEST(MapCompileExport, SerializeRoundTripsPlayBoundsAndStyle) {
    ManifestSpec spec = specWithLayers(4000.0, {{0.0, 1.0}});
    spec.play_bounds = PlayBoundsMm{-20000.0, 20000.0, -15000.0, 15000.0};
    spec.bounds_style.color = LayerRgba{0.2f, 0.9f, 1.0f, 0.8f};
    spec.bounds_style.grid_spacing_mm = 2000.0;

    ManifestSpec const p = parseManifest(serializeManifest(spec));
    ASSERT_TRUE(p.play_bounds.has_value());
    EXPECT_EQ(*p.play_bounds, *spec.play_bounds);
    EXPECT_EQ(p.bounds_style, spec.bounds_style);
}

TEST(MapCompileExport, DefaultPurpleBoundsColourIsOmittedAndYellowIsKept) {
    ManifestSpec spec = specWithLayers(4000.0, {{0.0, 1.0}});
    spec.play_bounds = PlayBoundsMm{-20000.0, 20000.0, -15000.0, 15000.0};

    std::string const default_json = serializeManifest(spec);
    EXPECT_NE(default_json.find("\"play_bounds\""), std::string::npos);
    EXPECT_EQ(default_json.find("\"color\""), std::string::npos) << default_json;
    EXPECT_EQ(parseManifest(default_json).bounds_style, BoundsStyle{});

    spec.bounds_style.color = LayerRgba{1.0f, 0.85f, 0.2f, 1.0f};  // yellow, an authored choice
    std::string const yellow_json = serializeManifest(spec);
    EXPECT_NE(yellow_json.find("\"color\""), std::string::npos) << yellow_json;
    EXPECT_EQ(parseManifest(yellow_json).bounds_style, spec.bounds_style);
}

TEST(MapCompileExport, SerializeRoundTripsStyleAndOrientation) {
    ManifestSpec spec = specWithLayers(4000.0, {{0.0, 1.0}});
    spec.layers[0].style.fill_color = LayerRgba{0.11f, 0.22f, 0.33f, 0.44f};
    spec.layers[0].style.grid_color = LayerRgba{0.55f, 0.66f, 0.77f, 0.88f};
    spec.layers[0].style.height_line_color = LayerRgba{0.15f, 0.25f, 0.35f, 0.45f};
    spec.flip_x = true;
    spec.rotate_quarter_turns = 2;

    ManifestSpec const p = parseManifest(serializeManifest(spec));
    ASSERT_EQ(p.layers.size(), 1u);
    EXPECT_TRUE(p.layers[0].style == spec.layers[0].style);
    EXPECT_EQ(p.flip_x, spec.flip_x);
    EXPECT_EQ(p.rotate_quarter_turns, spec.rotate_quarter_turns);
}

TEST(MapCompileExport, SerializeRoundTripsRegions) {
    ManifestSpec spec = flatSlabSpec();
    spec.regions.push_back(makeCircleRegion(500.0, -1500.0, 2500.0));

    Region wall;
    wall.shape = RegionShape::k_wall;
    wall.sign = RegionSign::k_solid;
    wall.extent = RegionExtent::k_layer_offset;
    wall.base_layer = 0;
    wall.z_min_mm = 0.0;
    wall.z_max_mm = 1500.0;
    wall.ax_mm = -2000.0;
    wall.ay_mm = 0.0;
    wall.bx_mm = 2000.0;
    wall.by_mm = 0.0;
    wall.half_width_mm = 300.0;
    spec.regions.push_back(wall);

    Region poly;
    poly.shape = RegionShape::k_polygon;
    poly.sign = RegionSign::k_solid;
    poly.extent = RegionExtent::k_z_span;
    poly.z_min_mm = -200.0;
    poly.z_max_mm = 200.0;
    poly.first_point = static_cast<std::uint32_t>(spec.region_points.size());
    poly.point_count = 3;
    spec.region_points.push_back({1000.0, 1000.0});
    spec.region_points.push_back({3000.0, 1000.0});
    spec.region_points.push_back({2000.0, 3000.0});
    spec.regions.push_back(poly);

    ManifestSpec const p = parseManifest(serializeManifest(spec));
    ASSERT_EQ(p.regions.size(), 3u);

    EXPECT_EQ(p.regions[0].shape, RegionShape::k_circle);
    EXPECT_DOUBLE_EQ(p.regions[0].center_x_mm, 500.0);
    EXPECT_DOUBLE_EQ(p.regions[0].radius_mm, 2500.0);

    EXPECT_EQ(p.regions[1].shape, RegionShape::k_wall);
    EXPECT_EQ(p.regions[1].extent, RegionExtent::k_layer_offset);
    EXPECT_DOUBLE_EQ(p.regions[1].z_max_mm, 1500.0);
    EXPECT_DOUBLE_EQ(p.regions[1].half_width_mm, 300.0);

    EXPECT_EQ(p.regions[2].shape, RegionShape::k_polygon);
    EXPECT_EQ(p.regions[2].extent, RegionExtent::k_z_span);
    ASSERT_EQ(p.regions[2].point_count, 3u);
    ASSERT_EQ(p.region_points.size(), 3u);
    EXPECT_DOUBLE_EQ(p.region_points[p.regions[2].first_point + 2].y_mm, 3000.0);
}

TEST(MapCompileExport, ExportCompileRoundTripsRegions) {
    ManifestSpec spec = flatSlabSpec();
    addRegion(&spec, makeCircleRegion(0.0, 0.0, 3000.0));
    GameMap const src = bakeMap(spec, flatSlabImages());

    std::string const dir = tempDir() + "/exp_regions";
    exportMap(src, dir, "r");
    GameMap const re = compileMap(dir + "/r.json");

    ASSERT_EQ(re.regions.size(), 1u);
    EXPECT_EQ(re.regions[0].shape, RegionShape::k_circle);
    EXPECT_DOUBLE_EQ(re.regions[0].radius_mm, 3000.0);
    EXPECT_EQ(re.region_index_offsets, src.region_index_offsets);
    EXPECT_EQ(re.region_index_ids, src.region_index_ids);
}

TEST(MapCompileExport, ExportCompileRoundTripsMap) {
    // A sloped single-layer map + a structure, exported to source and recompiled.
    std::uint32_t const w = 6;
    std::uint32_t const h = 5;
    std::vector<std::uint16_t> samples(static_cast<std::size_t>(w) * h);
    for (std::uint32_t iy = 0; iy < h; ++iy) {
        for (std::uint32_t ix = 0; ix < w; ++ix) {
            samples[iy * w + ix] = static_cast<std::uint16_t>(1000 + ix * 300 + iy * 120);
        }
    }
    ManifestSpec src_spec = specWithLayers(4000.0, {{-3000.0, 3.0}});
    addStructure(&src_spec, makeBox(2000.0, -1000.0, 3000.0, 0.4), {});
    GameMap const src = bakeMap(src_spec, {makeImage(w, h, samples)});

    std::string const dir = tempDir() + "/exp";
    exportMap(src, dir, "m");
    GameMap const re = compileMap(dir + "/m.json");

    ASSERT_EQ(re.layers.size(), 1u);
    EXPECT_EQ(re.layers[0].grid_width, w);
    EXPECT_EQ(re.layers[0].grid_height, h);
    for (std::size_t i = 0; i < src.layers[0].heights_m.size(); ++i) {
        double const delta_mm =
            std::abs(static_cast<double>(re.layers[0].heights_m[i] - src.layers[0].heights_m[i])) *
            1000.0;
        EXPECT_LE(delta_mm, 3.0);
    }
    ASSERT_EQ(re.structures.size(), 1u);
    EXPECT_NEAR(re.structures[0].center_x_mm, 2000.0, 1e-6);
    EXPECT_NEAR(re.structures[0].center_y_mm, -1000.0, 1e-6);
    EXPECT_NEAR(re.structures[0].yaw_rad, 0.4, 1e-9);
}

TEST(MapCompileExport, ExportCompileRoundTripsInsetPlayBoundsAndStyle) {
    ManifestSpec spec = specWithLayers(4000.0, {{0.0, 1.0}});
    spec.play_bounds = PlayBoundsMm{-6000.0, 6000.0, -5000.0, 5000.0};
    spec.bounds_style.color = LayerRgba{0.2f, 0.9f, 1.0f, 0.8f};
    spec.bounds_style.grid_spacing_mm = 2000.0;
    GameMap const src = bakeMap(spec, {makeImage(5, 5, std::vector<std::uint16_t>(25, 0))});

    std::string const dir = tempDir() + "/exp_bounds";
    exportMap(src, dir, "b");
    GameMap const re = compileMap(dir + "/b.json");

    ASSERT_TRUE(re.play_bounds.has_value());
    EXPECT_EQ(*re.play_bounds, *src.play_bounds);
    EXPECT_EQ(re.bounds_style, src.bounds_style);
}

TEST(MapCompileExport, ExportCompileRoundTripsStructureStyle) {
    ManifestSpec spec = specWithLayers(4000.0, {{0.0, 1.0}});  // structure_style left at default
    StructurePlacement placement;
    placement.fill_color = LayerRgba{1.0f, 0.0f, 0.0f, 1.0f};
    addStructure(&spec, makeBox(1000.0, 0.0, 0.0, 0.0), placement);
    GameMap const src = bakeMap(spec, {makeImage(5, 5, std::vector<std::uint16_t>(25, 0))});

    std::string const dir = tempDir() + "/exp_structure_style";
    exportMap(src, dir, "s");

    std::ifstream manifest_file(dir + "/s.json");
    std::stringstream manifest_text;
    manifest_text << manifest_file.rdbuf();
    std::string const manifest = manifest_text.str();
    EXPECT_EQ(manifest.find("structure_fill_color"), std::string::npos);
    EXPECT_EQ(manifest.find("structure_grid_color"), std::string::npos);
    EXPECT_EQ(manifest.find("structure_outline_color"), std::string::npos);
    std::size_t const first = manifest.find("fill_color");
    ASSERT_NE(first, std::string::npos);
    EXPECT_EQ(manifest.find("fill_color", first + 1), std::string::npos);  // exactly one

    GameMap const re = compileMap(dir + "/s.json");
    ASSERT_EQ(re.structures.size(), 1u);
    EXPECT_EQ(re.structures[0].style, src.structures[0].style);
    EXPECT_TRUE(re.structure_style == src.structure_style);
}

// The full disk pipeline (compileMap): a manifest naming a skybox loads that
// equirect image (resolved relative to the manifest's directory) and bakes
// it, exactly as it loads a heightmap layer.
TEST(MapCompileExport, CompileMapLoadsAndBakesASkyboxFromDisk) {
    std::string const dir = tempDir() + "/compile_sky";
    std::filesystem::create_directories(dir);

    LayerImage const heightmap = makeImage(2, 2, {0, 0, 0, 0});
    writeHeightmapPng(dir + "/ground.png", heightmap);
    writeRgbaTestPng(dir + "/sky.png", 4, 2, 4, std::vector<std::uint8_t>(4 * 2 * 4, 77));

    std::ofstream manifest(dir + "/m.json");
    manifest << R"json({
        "cell_size_mm": 4000,
        "layers": [ { "heightmap": "ground.png", "z_zero_mm": 0, "z_step_mm": 1 } ],
        "skybox": { "equirect": "sky.png", "face_size": 64 }
    })json";
    manifest.close();

    GameMap const map = compileMap(dir + "/m.json");
    EXPECT_EQ(map.skybox.face_size, 64u);
    ASSERT_EQ(map.skybox.rgba.size(), 6u * 64u * 64u * 4u);
    for (std::uint8_t byte : map.skybox.rgba) EXPECT_EQ(byte, 77);  // uniform source colour
}

// Map-side mode data ---------------------------------------------------------

SpawnZone makeCircleZone(double cx, double cy, double radius, std::uint8_t team) {
    SpawnZone z;
    z.footprint.shape = RegionShape::k_circle;
    z.footprint.center_x_mm = cx;
    z.footprint.center_y_mm = cy;
    z.footprint.radius_mm = radius;
    z.team_id = team;
    return z;
}

void addZone(ManifestSpec* spec, SpawnZone const& z, ZonePlacement placement = {}) {
    spec->spawn_zones.push_back(z);
    spec->zone_placements.push_back(placement);
}

void addObjective(ManifestSpec* spec, MapObjective const& o, ObjectivePlacement placement = {}) {
    spec->objectives.push_back(o);
    spec->objective_placements.push_back(placement);
}

TEST(MapCompileZones, ManifestZonesAndObjectivesReachTheBakedMap) {
    ManifestSpec spec = flatSlabSpec();
    addZone(&spec, makeCircleZone(-5000.0, 0.0, 1500.0, 1));
    addZone(&spec, makeCircleZone(5000.0, 0.0, 1500.0, 2));
    addObjective(&spec, MapObjective{ObjectiveKind::k_flag_stand, 1, -5000.0, 0.0, 900.0});

    GameMap const map = bakeMap(spec, flatSlabImages());
    ASSERT_EQ(map.spawn_zones.size(), 2u);
    EXPECT_EQ(map.spawn_zones[0].team_id, 1);
    EXPECT_EQ(map.spawn_zones[1].team_id, 2);
    EXPECT_DOUBLE_EQ(map.spawn_zones[1].footprint.center_x_mm, 5000.0);
    ASSERT_EQ(map.objectives.size(), 1u);
    EXPECT_EQ(map.objectives[0].kind, ObjectiveKind::k_flag_stand);
    EXPECT_DOUBLE_EQ(map.objectives[0].z_mm, 900.0);
}

TEST(MapCompileZones, JsonZonesAndObjectivesParse) {
    ManifestSpec const spec = parseManifest(R"({
        "cell_size_mm": 4000,
        "layers": [{"heightmap": "l.png", "z_zero_mm": 0, "z_step_mm": 1}],
        "spawn_zones": [
            {"shape": "circle", "center_mm": [-5000, 0], "radius_mm": 1500, "team": 1},
            {"shape": "polygon", "points_mm": [[3000, -1000], [7000, -1000], [5000, 3000]],
             "team": 2, "mirror": true}
        ],
        "objectives": [
            {"kind": "flag_stand", "team": 2, "position_mm": [5000, 0, 0]}
        ]
    })");
    ASSERT_EQ(spec.spawn_zones.size(), 2u);
    EXPECT_EQ(spec.spawn_zones[0].team_id, 1);
    EXPECT_FALSE(spec.zone_placements[0].mirror);  // mirroring is opt-in for a zone
    EXPECT_EQ(spec.spawn_zones[1].footprint.shape, RegionShape::k_polygon);
    EXPECT_EQ(spec.spawn_zones[1].footprint.point_count, 3u);
    EXPECT_TRUE(spec.zone_placements[1].mirror);
    ASSERT_EQ(spec.objectives.size(), 1u);
    EXPECT_EQ(spec.objectives[0].team_id, 2);
    EXPECT_DOUBLE_EQ(spec.objectives[0].x_mm, 5000.0);
}

// -- An objective's own ground_relative placement flag, parallel to a structure's. --

TEST(MapCompileParse, ParsesObjectiveGroundRelativeFlag) {
    constexpr char const* k_text = R"json(
    { "cell_size_mm": 4000,
      "layers": [ { "heightmap": "l.png", "z_zero_mm": 0, "z_step_mm": 1 } ],
      "objectives": [
          {"kind": "flag_stand", "team": 1, "position_mm": [0, 0, 200], "ground_relative": true}
      ] })json";
    ManifestSpec const spec = parseManifest(k_text);
    ASSERT_EQ(spec.objective_placements.size(), 1u);
    EXPECT_TRUE(spec.objective_placements[0].ground_relative);
}

TEST(MapCompileParse, ObjectiveGroundRelativeDefaultsToFalse) {
    ManifestSpec const spec = parseManifest(R"({
        "cell_size_mm": 4000,
        "layers": [{"heightmap": "l.png", "z_zero_mm": 0, "z_step_mm": 1}],
        "objectives": [ {"kind": "flag_stand", "team": 2, "position_mm": [5000, 0, 0]} ]
    })");
    ASSERT_EQ(spec.objective_placements.size(), 1u);
    EXPECT_FALSE(spec.objective_placements[0].ground_relative);
}

// Unknown-field discipline as for a structure (world/map_compile_lib.hpp's own Design doc).
TEST(MapCompileParse, RejectsUnknownObjectiveField) {
    constexpr char const* k_text = R"json(
    { "cell_size_mm": 4000,
      "layers": [ { "heightmap": "l.png", "z_zero_mm": 0, "z_step_mm": 1 } ],
      "objectives": [
          {"kind": "flag_stand", "team": 1, "position_mm": [0, 0, 0], "bogus_key": 1}
      ] })json";
    EXPECT_THROW(parseManifest(k_text), std::runtime_error);
}

// Mirrors MapCompilePlacement.GroundRelativeAddsTerrainHeight for a structure: a ground_relative
// objective's z_mm becomes terrain height (at its x/y) plus the authored offset.
TEST(MapCompilePlacement, GroundRelativeObjectiveAddsTerrainHeight) {
    ManifestSpec spec = specWithLayers(1000.0, {{5000.0, 1.0}});  // flat terrain at 5 m
    spec.objectives.push_back(MapObjective{ObjectiveKind::k_flag_stand, 1, 0.0, 0.0, 2000.0});
    ObjectivePlacement grounded;
    grounded.ground_relative = true;
    spec.objective_placements.push_back(grounded);

    GameMap const map = bakeMap(spec, {makeImage(2, 2, {0, 0, 0, 0})});
    ASSERT_EQ(map.objectives.size(), 1u);
    EXPECT_DOUBLE_EQ(map.objectives[0].z_mm, 7000.0);  // 2000 offset + 5000 terrain
}

// Without the key, z stays exactly the authored absolute value -- terrain height is never added.
TEST(MapCompilePlacement, ObjectiveWithoutGroundRelativeStaysAbsolute) {
    ManifestSpec spec = specWithLayers(1000.0, {{5000.0, 1.0}});  // flat terrain at 5 m
    spec.objectives.push_back(MapObjective{ObjectiveKind::k_flag_stand, 1, 0.0, 0.0, 2000.0});
    spec.objective_placements.push_back(ObjectivePlacement{});  // ground_relative defaults false

    GameMap const map = bakeMap(spec, {makeImage(2, 2, {0, 0, 0, 0})});
    ASSERT_EQ(map.objectives.size(), 1u);
    EXPECT_DOUBLE_EQ(map.objectives[0].z_mm, 2000.0);
}

TEST(MapCompileZones, BakeRejectsABadTeamId) {
    ManifestSpec spec = flatSlabSpec();
    addZone(&spec, makeCircleZone(0.0, 0.0, 1500.0, k_spectator_team));
    EXPECT_THROW(bakeMap(spec, flatSlabImages()), std::runtime_error);

    ManifestSpec objective_spec = flatSlabSpec();
    objective_spec.objectives.push_back(MapObjective{
        ObjectiveKind::k_flag_stand, static_cast<std::uint8_t>(k_max_teams + 1), 0.0, 0.0, 0.0});
    EXPECT_THROW(bakeMap(objective_spec, flatSlabImages()), std::runtime_error);
}

TEST(MapCompileZones, BakeRejectsADegenerateZoneShape) {
    ManifestSpec zero_radius = flatSlabSpec();
    addZone(&zero_radius, makeCircleZone(0.0, 0.0, 0.0, 1));
    EXPECT_THROW(bakeMap(zero_radius, flatSlabImages()), std::runtime_error);

    ManifestSpec off_map = flatSlabSpec();
    addZone(&off_map, makeCircleZone(90000.0, 0.0, 1000.0, 1));
    EXPECT_THROW(bakeMap(off_map, flatSlabImages()), std::runtime_error);

    // A chevron: simple, but its vertex average falls in the notch, outside the
    // footprint -- a spawn there would land beside the zone, not in it.
    ManifestSpec chevron = flatSlabSpec();
    SpawnZone z;
    z.footprint.shape = RegionShape::k_polygon;
    z.footprint.first_point = 0;
    z.footprint.point_count = 6;
    chevron.region_points = {{-4000.0, -4000.0}, {0.0, -1000.0}, {4000.0, -4000.0},
                             {4000.0, -2000.0},  {0.0, 1000.0},  {-4000.0, -2000.0}};
    z.team_id = 1;
    addZone(&chevron, z);
    try {
        bakeMap(chevron, flatSlabImages());
        FAIL() << "expected the chevron zone's anchor to be rejected";
    } catch (std::runtime_error const& e) {
        EXPECT_NE(std::string(e.what()).find("anchor"), std::string::npos) << e.what();
    }
}

TEST(MapCompileZones, BakeRejectsMismatchedZonePlacementCount) {
    ManifestSpec spec = flatSlabSpec();
    spec.spawn_zones.push_back(makeCircleZone(0.0, 0.0, 1500.0, 1));  // no matching placement
    EXPECT_THROW(bakeMap(spec, flatSlabImages()), std::runtime_error);
}

// --- bake: play bounds ---------------------------------------------------------

TEST(MapCompilePlayBounds, RejectsBoundsOneMmBeyondTheExtent) {
    ManifestSpec spec = flatSlabSpec();  // extent is +-8000mm on both axes
    spec.play_bounds = PlayBoundsMm{-8000.1, 8000.0, -8000.0, 8000.0};
    EXPECT_THROW(bakeMap(spec, flatSlabImages()), std::runtime_error);
}

TEST(MapCompilePlayBounds, AcceptsBoundsExactlyOnTheExtent) {
    ManifestSpec spec = flatSlabSpec();
    spec.play_bounds = PlayBoundsMm{-8000.0, 8000.0, -8000.0, 8000.0};
    EXPECT_NO_THROW(bakeMap(spec, flatSlabImages()));
}

TEST(MapCompilePlayBounds, RejectsZoneAnchorOutsideTheBounds) {
    ManifestSpec spec = flatSlabSpec();
    spec.play_bounds = PlayBoundsMm{-3000.0, 3000.0, -3000.0, 3000.0};
    addZone(&spec, makeCircleZone(5000.0, 0.0, 1000.0, 1));
    try {
        bakeMap(spec, flatSlabImages());
        FAIL() << "expected the zone anchor outside play_bounds to be rejected";
    } catch (std::runtime_error const& e) {
        EXPECT_NE(std::string(e.what()).find("spawn_zone 0 has its anchor outside the play bounds"),
                  std::string::npos)
            << e.what();
    }
}

TEST(MapCompilePlayBounds, RejectsObjectiveOutsideTheBounds) {
    ManifestSpec spec = flatSlabSpec();
    spec.play_bounds = PlayBoundsMm{-3000.0, 3000.0, -3000.0, 3000.0};
    addObjective(&spec, MapObjective{ObjectiveKind::k_flag_stand, 1, 5000.0, 0.0, 0.0});
    try {
        bakeMap(spec, flatSlabImages());
        FAIL() << "expected the objective outside play_bounds to be rejected";
    } catch (std::runtime_error const& e) {
        EXPECT_NE(std::string(e.what()).find("objective 0 stands outside the play bounds"),
                  std::string::npos)
            << e.what();
    }
}

// mirror: "e" doubles the x extent to +-16000mm before validation runs -- bounds authored beyond
// the UNMIRRORED half (+-8000mm) but inside the mirror-expanded one must still bake.
TEST(MapCompilePlayBounds, BoundsInsideMirrorExpandedExtentBakes) {
    ManifestSpec spec = flatSlabSpec();
    spec.mirror = MirrorMode::k_e;
    spec.play_bounds = PlayBoundsMm{-12000.0, 12000.0, -5000.0, 5000.0};
    EXPECT_NO_THROW(bakeMap(spec, flatSlabImages()));
}

TEST(MapCompileZones, MirroredZoneIsCopiedOnlyWhenOptedIn) {
    ManifestSpec spec = flatSlabSpec();
    spec.mirror = MirrorMode::k_e;
    addZone(&spec, makeCircleZone(-5000.0, 1000.0, 1500.0, 1));  // team-bound: not mirrored
    ZonePlacement mirrored;
    mirrored.mirror = true;
    addZone(&spec, makeCircleZone(-5000.0, -1000.0, 1500.0, 0), mirrored);

    GameMap const map = bakeMap(spec, flatSlabImages());
    ASSERT_EQ(map.spawn_zones.size(), 3u);
    EXPECT_EQ(map.spawn_zones[0].team_id, 1);
    EXPECT_DOUBLE_EQ(map.spawn_zones[1].footprint.center_x_mm, -5000.0);
    EXPECT_DOUBLE_EQ(map.spawn_zones[2].footprint.center_x_mm, 5000.0);
    EXPECT_EQ(map.spawn_zones[2].team_id, 0);
}

TEST(MapCompileZones, SerializeRoundTripsZonesAndObjectives) {
    ManifestSpec spec = flatSlabSpec();
    addZone(&spec, makeCircleZone(-5000.0, 0.0, 1500.0, 1));
    SpawnZone poly;
    poly.footprint.shape = RegionShape::k_polygon;
    poly.footprint.first_point = static_cast<std::uint32_t>(spec.region_points.size());
    poly.footprint.point_count = 3;
    spec.region_points.push_back({3000.0, -1000.0});
    spec.region_points.push_back({7000.0, -1000.0});
    spec.region_points.push_back({5000.0, 3000.0});
    poly.team_id = 2;
    ZonePlacement mirrored;
    mirrored.mirror = true;
    addZone(&spec, poly, mirrored);
    spec.objectives.push_back(MapObjective{ObjectiveKind::k_flag_stand, 2, 5000.0, 0.0, 250.0});

    ManifestSpec const p = parseManifest(serializeManifest(spec));
    ASSERT_EQ(p.spawn_zones.size(), 2u);
    EXPECT_EQ(p.spawn_zones[0].team_id, 1);
    EXPECT_DOUBLE_EQ(p.spawn_zones[0].footprint.radius_mm, 1500.0);
    EXPECT_EQ(p.spawn_zones[1].footprint.shape, RegionShape::k_polygon);
    ASSERT_EQ(p.spawn_zones[1].footprint.point_count, 3u);
    EXPECT_DOUBLE_EQ(p.region_points[p.spawn_zones[1].footprint.first_point + 2].y_mm, 3000.0);
    EXPECT_TRUE(p.zone_placements[1].mirror);
    ASSERT_EQ(p.objectives.size(), 1u);
    EXPECT_EQ(p.objectives[0].team_id, 2);
    EXPECT_DOUBLE_EQ(p.objectives[0].z_mm, 250.0);
}

// The full authoring loop: manifest -> bake -> .ubdmap -> load -> export ->
// recompile, with both lists intact at every hop.
TEST(MapCompileZones, ExportCompileRoundTripsZonesAndObjectivesThroughTheBinary) {
    ManifestSpec spec = flatSlabSpec();
    addZone(&spec, makeCircleZone(-5000.0, 0.0, 1500.0, 1));
    SpawnZone wall;
    wall.footprint.shape = RegionShape::k_wall;
    wall.footprint.ax_mm = 2000.0;
    wall.footprint.ay_mm = -2000.0;
    wall.footprint.bx_mm = 6000.0;
    wall.footprint.by_mm = 2000.0;
    wall.footprint.half_width_mm = 700.0;
    wall.team_id = 2;
    addZone(&spec, wall);
    addObjective(&spec, MapObjective{ObjectiveKind::k_flag_stand, 1, -5000.0, 0.0, 100.0});
    GameMap const src = bakeMap(spec, flatSlabImages());

    std::string const dir = tempDir() + "/exp_zones";
    std::string const binary = dir + "/z.ubdmap";
    std::filesystem::create_directories(dir);
    saveMap(src, binary);
    GameMap const loaded = loadMap(binary);
    ASSERT_EQ(loaded.spawn_zones.size(), 2u);
    EXPECT_EQ(loaded.spawn_zones[1].team_id, 2);
    EXPECT_DOUBLE_EQ(loaded.spawn_zones[1].footprint.half_width_mm, 700.0);
    ASSERT_EQ(loaded.objectives.size(), 1u);
    EXPECT_DOUBLE_EQ(loaded.objectives[0].x_mm, -5000.0);

    exportMap(loaded, dir, "z");
    GameMap const re = compileMap(dir + "/z.json");
    ASSERT_EQ(re.spawn_zones.size(), 2u);
    EXPECT_EQ(re.spawn_zones[0].team_id, 1);
    EXPECT_DOUBLE_EQ(re.spawn_zones[0].footprint.radius_mm, 1500.0);
    EXPECT_EQ(re.spawn_zones[1].footprint.shape, RegionShape::k_wall);
    EXPECT_DOUBLE_EQ(re.spawn_zones[1].footprint.by_mm, 2000.0);
    ASSERT_EQ(re.objectives.size(), 1u);
    EXPECT_EQ(re.objectives[0].team_id, 1);
    EXPECT_DOUBLE_EQ(re.objectives[0].z_mm, 100.0);
}

// --- Map zones (MapZone) --------------------------------

MapZone makeMapZone(std::string name, std::uint8_t owner, double cx, double cy, double radius) {
    MapZone zone;
    zone.footprint.shape = RegionShape::k_circle;
    zone.footprint.center_x_mm = cx;
    zone.footprint.center_y_mm = cy;
    zone.footprint.radius_mm = radius;
    zone.owner_team = owner;
    zone.name = std::move(name);
    return zone;
}

TEST(MapCompileMapZone, ParsesAllKeysWithFootprintKindOwnerName) {
    constexpr char const* k_text = R"json(
    { "cell_size_mm": 4000,
      "layers": [ { "heightmap": "l.png", "z_zero_mm": 0, "z_step_mm": 1 } ],
      "zones": [
          { "shape": "circle", "center_mm": [1000, 2000], "radius_mm": 500,
            "kind": "capture", "owner": 2, "name": "west" }
      ] })json";
    ManifestSpec const spec = parseManifest(k_text);
    ASSERT_EQ(spec.zones.size(), 1u);
    MapZone const& zone = spec.zones[0];
    EXPECT_EQ(zone.footprint.shape, RegionShape::k_circle);
    EXPECT_DOUBLE_EQ(zone.footprint.center_x_mm, 1000.0);
    EXPECT_DOUBLE_EQ(zone.footprint.radius_mm, 500.0);
    EXPECT_EQ(zone.kind, MapZoneKind::k_capture);
    EXPECT_EQ(zone.owner_team, 2);
    EXPECT_EQ(zone.name, "west");
}

TEST(MapCompileMapZone, OwnerAbsentDefaultsToZero) {
    constexpr char const* k_text = R"json(
    { "cell_size_mm": 4000,
      "layers": [ { "heightmap": "l.png", "z_zero_mm": 0, "z_step_mm": 1 } ],
      "zones": [
          { "shape": "circle", "center_mm": [0, 0], "radius_mm": 500,
            "kind": "capture", "name": "neutral" }
      ] })json";
    ManifestSpec const spec = parseManifest(k_text);
    ASSERT_EQ(spec.zones.size(), 1u);
    EXPECT_EQ(spec.zones[0].owner_team, 0);
}

TEST(MapCompileMapZone, RejectsMissingOrWrongKind) {
    constexpr char const* k_missing = R"json(
    { "cell_size_mm": 4000,
      "layers": [ { "heightmap": "l.png", "z_zero_mm": 0, "z_step_mm": 1 } ],
      "zones": [ { "shape": "circle", "center_mm": [0, 0], "radius_mm": 500, "name": "a" } ] })json";
    try {
        parseManifest(k_missing);
        FAIL() << "expected a rejection for a missing zone.kind";
    } catch (std::runtime_error const& e) {
        EXPECT_NE(std::string(e.what()).find("zone.kind"), std::string::npos) << e.what();
    }

    constexpr char const* k_wrong = R"json(
    { "cell_size_mm": 4000,
      "layers": [ { "heightmap": "l.png", "z_zero_mm": 0, "z_step_mm": 1 } ],
      "zones": [ { "shape": "circle", "center_mm": [0, 0], "radius_mm": 500, "kind": "flag",
                   "name": "a" } ] })json";
    try {
        parseManifest(k_wrong);
        FAIL() << "expected a rejection for zone.kind \"flag\"";
    } catch (std::runtime_error const& e) {
        EXPECT_NE(std::string(e.what()).find("zone.kind"), std::string::npos) << e.what();
    }
}

TEST(MapCompileMapZone, RejectsEmptyOrMissingName) {
    constexpr char const* k_empty = R"json(
    { "cell_size_mm": 4000,
      "layers": [ { "heightmap": "l.png", "z_zero_mm": 0, "z_step_mm": 1 } ],
      "zones": [ { "shape": "circle", "center_mm": [0, 0], "radius_mm": 500, "kind": "capture",
                   "name": "" } ] })json";
    try {
        parseManifest(k_empty);
        FAIL() << "expected a rejection for an empty zone name";
    } catch (std::runtime_error const& e) {
        EXPECT_NE(std::string(e.what()).find("zone.name"), std::string::npos) << e.what();
    }

    constexpr char const* k_missing = R"json(
    { "cell_size_mm": 4000,
      "layers": [ { "heightmap": "l.png", "z_zero_mm": 0, "z_step_mm": 1 } ],
      "zones": [ { "shape": "circle", "center_mm": [0, 0], "radius_mm": 500,
                   "kind": "capture" } ] })json";
    EXPECT_THROW(parseManifest(k_missing), std::runtime_error);
}

TEST(MapCompileMapZone, RejectsOwnerAboveMaxTeams) {
    constexpr char const* k_text = R"json(
    { "cell_size_mm": 4000,
      "layers": [ { "heightmap": "l.png", "z_zero_mm": 0, "z_step_mm": 1 } ],
      "zones": [ { "shape": "circle", "center_mm": [0, 0], "radius_mm": 500, "kind": "capture",
                   "owner": 5, "name": "a" } ] })json";
    try {
        parseManifest(k_text);
        FAIL() << "expected a rejection for owner 5 (k_max_teams is 4)";
    } catch (std::runtime_error const& e) {
        EXPECT_NE(std::string(e.what()).find("zone.owner"), std::string::npos) << e.what();
    }
}

TEST(MapCompileMapZone, RejectsUnknownFieldIncludingMirror) {
    constexpr char const* k_text = R"json(
    { "cell_size_mm": 4000,
      "layers": [ { "heightmap": "l.png", "z_zero_mm": 0, "z_step_mm": 1 } ],
      "zones": [ { "shape": "circle", "center_mm": [0, 0], "radius_mm": 500, "kind": "capture",
                   "name": "a", "mirror": false } ] })json";
    try {
        parseManifest(k_text);
        FAIL() << "expected a rejection for zones' unknown \"mirror\" key";
    } catch (std::runtime_error const& e) {
        EXPECT_NE(std::string(e.what()).find("unknown field"), std::string::npos) << e.what();
    }
}

// -- Course zones and z spans ------------------------------------

std::string parseError(char const* text) {
    try {
        parseManifest(text);
    } catch (std::runtime_error const& e) {
        return e.what();
    }
    return "";
}

std::string bakeError(ManifestSpec const& spec) {
    try {
        (void)bakeMap(spec, flatSlabImages());
    } catch (std::runtime_error const& e) {
        return e.what();
    }
    return "";
}

TEST(MapCompileCourseZone, CourseKindAndZSpansParseOnZonesAndSpawnZones) {
    constexpr char const* k_text = R"json(
    { "cell_size_mm": 4000,
      "layers": [ { "heightmap": "l.png", "z_zero_mm": 0, "z_step_mm": 1 } ],
      "zones": [ { "shape": "circle", "center_mm": [0, 0], "radius_mm": 1000, "kind": "course",
                   "name": "step", "z_span_mm": [-500, 2500] },
                 { "shape": "circle", "center_mm": [0, 0], "radius_mm": 1000, "kind": "capture",
                   "name": "plain" } ],
      "spawn_zones": [ { "shape": "circle", "center_mm": [0, 0], "radius_mm": 500, "zone": 0,
                         "z_span_mm": [100, 900] },
                       { "shape": "circle", "center_mm": [0, 0], "radius_mm": 500 } ] })json";
    ManifestSpec const spec = parseManifest(k_text);
    ASSERT_EQ(spec.zones.size(), 2u);
    EXPECT_EQ(spec.zones[0].kind, MapZoneKind::k_course);
    ASSERT_TRUE(spec.zones[0].z_span.has_value());
    EXPECT_DOUBLE_EQ(spec.zones[0].z_span->min_mm, -500.0);
    EXPECT_DOUBLE_EQ(spec.zones[0].z_span->max_mm, 2500.0);
    EXPECT_EQ(spec.zones[1].kind, MapZoneKind::k_capture);
    EXPECT_FALSE(spec.zones[1].z_span.has_value());
    ASSERT_EQ(spec.spawn_zones.size(), 2u);
    ASSERT_TRUE(spec.spawn_zones[0].z_span.has_value());
    EXPECT_DOUBLE_EQ(spec.spawn_zones[0].z_span->min_mm, 100.0);
    EXPECT_DOUBLE_EQ(spec.spawn_zones[0].z_span->max_mm, 900.0);
    EXPECT_FALSE(spec.spawn_zones[1].z_span.has_value());
}

TEST(MapCompileCourseZone, AnUnknownKindIsRejectedNamingBothKinds) {
    std::string const error = parseError(R"json(
    { "cell_size_mm": 4000,
      "layers": [ { "heightmap": "l.png", "z_zero_mm": 0, "z_step_mm": 1 } ],
      "zones": [ { "shape": "circle", "center_mm": [0, 0], "radius_mm": 500, "kind": "tutorial",
                   "name": "a" } ] })json");
    EXPECT_NE(error.find("zone.kind: unknown value"), std::string::npos) << error;
    EXPECT_NE(error.find("(expected capture|course)"), std::string::npos) << error;
}

TEST(MapCompileCourseZone, AMalformedZSpanIsRejectedOnZonesAndSpawnZones) {
    std::string const zone_error = parseError(R"json(
    { "cell_size_mm": 4000,
      "layers": [ { "heightmap": "l.png", "z_zero_mm": 0, "z_step_mm": 1 } ],
      "zones": [ { "shape": "circle", "center_mm": [0, 0], "radius_mm": 500, "kind": "course",
                   "name": "a", "z_span_mm": [1, 2, 3] } ] })json");
    EXPECT_NE(zone_error.find("zone.z_span_mm: expected [min, max]"), std::string::npos)
        << zone_error;
    std::string const spawn_error = parseError(R"json(
    { "cell_size_mm": 4000,
      "layers": [ { "heightmap": "l.png", "z_zero_mm": 0, "z_step_mm": 1 } ],
      "spawn_zones": [ { "shape": "circle", "center_mm": [0, 0], "radius_mm": 500,
                         "z_span_mm": 7 } ] })json");
    EXPECT_NE(spawn_error.find("spawn_zone.z_span_mm: expected [min, max]"), std::string::npos)
        << spawn_error;
}

TEST(MapCompileCourseZone, AnUnknownKeyOnACourseZoneIsStillRejected) {
    std::string const error = parseError(R"json(
    { "cell_size_mm": 4000,
      "layers": [ { "heightmap": "l.png", "z_zero_mm": 0, "z_step_mm": 1 } ],
      "zones": [ { "shape": "circle", "center_mm": [0, 0], "radius_mm": 500, "kind": "course",
                   "name": "a", "z_span": [0, 1] } ] })json");
    EXPECT_NE(error.find("unknown field"), std::string::npos) << error;
}

TEST(MapCompileCourseZone, BakeRejectsAZoneSpanWithMinNotBelowMax) {
    for (ZSpanMm const bad : {ZSpanMm{1000.0, 1000.0}, ZSpanMm{2000.0, 1000.0}}) {
        ManifestSpec spec = flatSlabSpec();
        spec.zones.push_back(makeMapZone("ok", 0, 0.0, 2000.0, 1000.0));
        MapZone zone = makeMapZone("bad", 0, 0.0, -2000.0, 1000.0);
        zone.kind = MapZoneKind::k_course;
        zone.z_span = bad;
        spec.zones.push_back(zone);
        std::string const error = bakeError(spec);
        EXPECT_NE(error.find("bake: zone 1 z_span_mm needs min < max"), std::string::npos)
            << bad.min_mm << " " << bad.max_mm << ": " << error;
    }
}

TEST(MapCompileCourseZone, BakeRejectsASpawnZoneSpanWithMinNotBelowMax) {
    for (ZSpanMm const bad : {ZSpanMm{1000.0, 1000.0}, ZSpanMm{2000.0, 1000.0}}) {
        ManifestSpec spec = flatSlabSpec();
        addZone(&spec, makeCircleZone(-2000.0, 0.0, 800.0, 0));
        SpawnZone zone = makeCircleZone(2000.0, 0.0, 800.0, 0);
        zone.z_span = bad;
        addZone(&spec, zone);
        std::string const error = bakeError(spec);
        EXPECT_NE(error.find("bake: spawn_zone 1 z_span_mm needs min < max"), std::string::npos)
            << bad.min_mm << " " << bad.max_mm << ": " << error;
    }
}

TEST(MapCompileCourseZone, AValidSpanBakesAndAMirroredSpawnZoneKeepsIt) {
    ManifestSpec spec = flatSlabSpec();
    spec.mirror = MirrorMode::k_e;
    SpawnZone zone = makeCircleZone(-5000.0, -1000.0, 1500.0, 0);
    zone.z_span = ZSpanMm{250.0, 3250.0};
    ZonePlacement mirrored;
    mirrored.mirror = true;
    addZone(&spec, zone, mirrored);

    GameMap const map = bakeMap(spec, flatSlabImages());
    ASSERT_EQ(map.spawn_zones.size(), 2u);
    for (SpawnZone const& baked : map.spawn_zones) {
        ASSERT_TRUE(baked.z_span.has_value());
        EXPECT_DOUBLE_EQ(baked.z_span->min_mm, 250.0);
        EXPECT_DOUBLE_EQ(baked.z_span->max_mm, 3250.0);
    }
}

TEST(MapCompileCourseZone, SerializeEmitsKindAndSpansOnlyWhenSetAndParsesBackUnchanged) {
    ManifestSpec spec = flatSlabSpec();
    MapZone course = makeMapZone("gap", 0, 0.0, 2000.0, 1000.0);
    course.kind = MapZoneKind::k_course;
    course.z_span = ZSpanMm{-1000.0, 4000.5};
    spec.zones.push_back(course);
    spec.zones.push_back(makeMapZone("plain", 0, 0.0, -2000.0, 1000.0));
    SpawnZone linked = makeCircleZone(0.0, 2000.0, 500.0, 0);
    linked.zone_index = 0;
    linked.z_span = ZSpanMm{0.0, 3000.0};
    addZone(&spec, linked);
    addZone(&spec, makeCircleZone(0.0, -2000.0, 500.0, 1));

    std::string const json = serializeManifest(spec);
    EXPECT_NE(json.find("\"course\""), std::string::npos);
    std::size_t const first = json.find("\"z_span_mm\"");
    ASSERT_NE(first, std::string::npos);
    std::size_t const second = json.find("\"z_span_mm\"", first + 1);
    ASSERT_NE(second, std::string::npos);
    EXPECT_EQ(json.find("\"z_span_mm\"", second + 1), std::string::npos)
        << "only the two set spans are emitted";

    ManifestSpec const p = parseManifest(json);
    ASSERT_EQ(p.zones.size(), 2u);
    EXPECT_EQ(p.zones[0].kind, MapZoneKind::k_course);
    ASSERT_TRUE(p.zones[0].z_span.has_value());
    EXPECT_DOUBLE_EQ(p.zones[0].z_span->min_mm, -1000.0);
    EXPECT_DOUBLE_EQ(p.zones[0].z_span->max_mm, 4000.5);
    EXPECT_EQ(p.zones[1].kind, MapZoneKind::k_capture);
    EXPECT_FALSE(p.zones[1].z_span.has_value());
    ASSERT_EQ(p.spawn_zones.size(), 2u);
    ASSERT_TRUE(p.spawn_zones[0].z_span.has_value());
    EXPECT_DOUBLE_EQ(p.spawn_zones[0].z_span->max_mm, 3000.0);
    EXPECT_FALSE(p.spawn_zones[1].z_span.has_value());
}

// Manifest -> bake -> .ubdmap -> export -> compile keeps kind and spans unchanged.
TEST(MapCompileCourseZone, CourseZonesAndSpansSurviveBakeUbdmapExportAndRecompile) {
    ManifestSpec spec = flatSlabSpec();
    MapZone course = makeMapZone("gap", 0, 0.0, 2000.0, 1000.0);
    course.kind = MapZoneKind::k_course;
    course.z_span = ZSpanMm{-1000.0, 4000.0};
    spec.zones.push_back(course);
    SpawnZone linked = makeCircleZone(0.0, 2000.0, 500.0, 0);
    linked.zone_index = 0;
    linked.z_span = ZSpanMm{0.0, 3000.0};
    addZone(&spec, linked);

    std::string const dir = tempDir() + "/course_zone_round_trip";
    std::filesystem::create_directories(dir);
    saveMap(bakeMap(spec, flatSlabImages()), dir + "/baked.ubdmap");
    GameMap const loaded = loadMap(dir + "/baked.ubdmap");
    exportMap(loaded, dir, "c");
    GameMap const re = compileMap(dir + "/c.json");

    ASSERT_EQ(re.zones.size(), 1u);
    EXPECT_EQ(re.zones[0].name, "gap");
    EXPECT_EQ(re.zones[0].kind, MapZoneKind::k_course);
    ASSERT_TRUE(re.zones[0].z_span.has_value());
    EXPECT_DOUBLE_EQ(re.zones[0].z_span->min_mm, -1000.0);
    EXPECT_DOUBLE_EQ(re.zones[0].z_span->max_mm, 4000.0);
    ASSERT_EQ(re.spawn_zones.size(), 1u);
    EXPECT_EQ(re.spawn_zones[0].zone_index, 0);
    ASSERT_TRUE(re.spawn_zones[0].z_span.has_value());
    EXPECT_DOUBLE_EQ(re.spawn_zones[0].z_span->min_mm, 0.0);
    EXPECT_DOUBLE_EQ(re.spawn_zones[0].z_span->max_mm, 3000.0);
}

TEST(MapCompileMapZone, BakeRejectsDuplicateZoneNames) {
    ManifestSpec spec = flatSlabSpec();
    spec.zones.push_back(makeMapZone("north", 1, 0.0, 2000.0, 1000.0));
    spec.zones.push_back(makeMapZone("north", 2, 0.0, -2000.0, 1000.0));
    try {
        bakeMap(spec, flatSlabImages());
        FAIL() << "expected the duplicate zone name to be rejected";
    } catch (std::runtime_error const& e) {
        EXPECT_NE(std::string(e.what()).find("duplicates the name"), std::string::npos) << e.what();
    }
}

TEST(MapCompileMapZone, BakeRejectsZoneAnchorOutsideItsOwnFootprint) {
    // Same chevron as MapCompileZones.BakeRejectsADegenerateZoneShape, but for a MapZone: simple,
    // but its vertex average falls in the notch, outside the footprint.
    ManifestSpec spec = flatSlabSpec();
    MapZone chevron;
    chevron.footprint.shape = RegionShape::k_polygon;
    chevron.footprint.first_point = 0;
    chevron.footprint.point_count = 6;
    spec.region_points = {{-4000.0, -4000.0}, {0.0, -1000.0}, {4000.0, -4000.0},
                          {4000.0, -2000.0},  {0.0, 1000.0},  {-4000.0, -2000.0}};
    chevron.owner_team = 1;
    chevron.name = "chevron";
    spec.zones.push_back(chevron);
    try {
        bakeMap(spec, flatSlabImages());
        FAIL() << "expected the chevron zone's anchor to be rejected";
    } catch (std::runtime_error const& e) {
        EXPECT_NE(std::string(e.what()).find("anchor"), std::string::npos) << e.what();
    }
}

TEST(MapCompileMapZone, BakeRejectsZoneAnchorOutsideThePlayBounds) {
    ManifestSpec spec = flatSlabSpec();
    spec.play_bounds = PlayBoundsMm{-3000.0, 3000.0, -3000.0, 3000.0};
    spec.zones.push_back(makeMapZone("far", 1, 5000.0, 0.0, 1000.0));
    try {
        bakeMap(spec, flatSlabImages());
        FAIL() << "expected the zone anchor outside play_bounds to be rejected";
    } catch (std::runtime_error const& e) {
        EXPECT_NE(std::string(e.what()).find("zone 0 has its anchor outside the play bounds"),
                  std::string::npos)
            << e.what();
    }
}

// --- Spawn zones linked to a MapZone ---------------------

TEST(MapCompileZoneLink, UnlinkedByDefaultWhenZoneKeyAbsent) {
    constexpr char const* k_text = R"json(
    { "cell_size_mm": 4000,
      "layers": [ { "heightmap": "l.png", "z_zero_mm": 0, "z_step_mm": 1 } ],
      "spawn_zones": [ { "shape": "circle", "center_mm": [0, 0], "radius_mm": 500 } ] })json";
    ManifestSpec const spec = parseManifest(k_text);
    ASSERT_EQ(spec.spawn_zones.size(), 1u);
    EXPECT_EQ(spec.spawn_zones[0].zone_index, k_spawn_zone_unlinked);
}

TEST(MapCompileZoneLink, ZoneWithNoTeamGivesZoneIndexZeroAndTeamIdZero) {
    constexpr char const* k_text = R"json(
    { "cell_size_mm": 4000,
      "layers": [ { "heightmap": "l.png", "z_zero_mm": 0, "z_step_mm": 1 } ],
      "zones": [ { "shape": "circle", "center_mm": [0, 0], "radius_mm": 1000, "kind": "capture",
                   "name": "a" } ],
      "spawn_zones": [ { "shape": "circle", "center_mm": [0, 0], "radius_mm": 500, "zone": 0 } ]
    })json";
    ManifestSpec const spec = parseManifest(k_text);
    ASSERT_EQ(spec.spawn_zones.size(), 1u);
    EXPECT_EQ(spec.spawn_zones[0].zone_index, 0);
    EXPECT_EQ(spec.spawn_zones[0].team_id, 0);
}

TEST(MapCompileZoneLink, ZoneWithExplicitTeamKeepsBoth) {
    constexpr char const* k_text = R"json(
    { "cell_size_mm": 4000,
      "layers": [ { "heightmap": "l.png", "z_zero_mm": 0, "z_step_mm": 1 } ],
      "zones": [ { "shape": "circle", "center_mm": [0, 0], "radius_mm": 1000, "kind": "capture",
                   "name": "a" } ],
      "spawn_zones": [ { "shape": "circle", "center_mm": [0, 0], "radius_mm": 500, "zone": 0,
                        "team": 1 } ]
    })json";
    ManifestSpec const spec = parseManifest(k_text);
    ASSERT_EQ(spec.spawn_zones.size(), 1u);
    EXPECT_EQ(spec.spawn_zones[0].zone_index, 0);
    EXPECT_EQ(spec.spawn_zones[0].team_id, 1);
}

// "the ordinary team range": a linked spawn zone's own team_id is still validated the same way an
// unlinked one's always has been -- the link changes nothing about that check.
TEST(MapCompileZoneLink, BakeRejectsALinkedSpawnZoneTeamOutsideTheOrdinaryRange) {
    ManifestSpec spec = flatSlabSpec();
    spec.zones.push_back(makeMapZone("a", 1, 0.0, 0.0, 1000.0));
    SpawnZone linked;
    linked.footprint.shape = RegionShape::k_circle;
    linked.footprint.center_x_mm = 0.0;
    linked.footprint.center_y_mm = 0.0;
    linked.footprint.radius_mm = 500.0;
    linked.zone_index = 0;
    linked.team_id = 5;  // outside [0, k_max_teams]
    addZone(&spec, linked);
    EXPECT_THROW(bakeMap(spec, flatSlabImages()), std::runtime_error);
}

TEST(MapCompileZoneLink, RejectsNegativeZoneIndex) {
    constexpr char const* k_text = R"json(
    { "cell_size_mm": 4000,
      "layers": [ { "heightmap": "l.png", "z_zero_mm": 0, "z_step_mm": 1 } ],
      "spawn_zones": [ { "shape": "circle", "center_mm": [0, 0], "radius_mm": 500,
                        "zone": -1 } ] })json";
    try {
        parseManifest(k_text);
        FAIL() << "expected a rejection for a negative zone index";
    } catch (std::runtime_error const& e) {
        EXPECT_NE(std::string(e.what()).find("spawn_zone.zone"), std::string::npos) << e.what();
        EXPECT_NE(std::string(e.what()).find(">= 0"), std::string::npos) << e.what();
    }
}

TEST(MapCompileZoneLink, BakeRejectsAZoneIndexPastTheDeclaredZoneCount) {
    ManifestSpec spec = flatSlabSpec();
    spec.zones.push_back(makeMapZone("only", 1, 0.0, 0.0, 1000.0));  // exactly one zone: index 0
    SpawnZone linked;
    linked.footprint.shape = RegionShape::k_circle;
    linked.footprint.center_x_mm = 0.0;
    linked.footprint.center_y_mm = 0.0;
    linked.footprint.radius_mm = 500.0;
    linked.zone_index = 3;
    addZone(&spec, linked);
    try {
        bakeMap(spec, flatSlabImages());
        FAIL() << "expected the out-of-range zone link to be rejected";
    } catch (std::runtime_error const& e) {
        EXPECT_NE(std::string(e.what()).find("links zone"), std::string::npos) << e.what();
    }
}

TEST(MapCompileMapZone, SerializeOmitsOwnerZeroAndZoneKeyWhenUnlinked) {
    ManifestSpec spec = flatSlabSpec();
    spec.zones.push_back(makeMapZone("a", 0, -2000.0, 0.0, 1000.0));  // owner 0: omitted
    spec.zones.push_back(makeMapZone("b", 2, 2000.0, 0.0, 1000.0));   // owner 2: kept

    SpawnZone linked;
    linked.footprint.shape = RegionShape::k_circle;
    linked.footprint.center_x_mm = 2000.0;
    linked.footprint.center_y_mm = 0.0;
    linked.footprint.radius_mm = 500.0;
    linked.zone_index = 1;
    addZone(&spec, linked);  // "zone": 1 kept

    SpawnZone unlinked;
    unlinked.footprint.shape = RegionShape::k_circle;
    unlinked.footprint.center_x_mm = -2000.0;
    unlinked.footprint.center_y_mm = 0.0;
    unlinked.footprint.radius_mm = 500.0;
    unlinked.team_id = 1;
    addZone(&spec, unlinked);  // "zone" key omitted: unlinked

    std::string const json = serializeManifest(spec);
    std::size_t const owner_pos = json.find("\"owner\":");
    ASSERT_NE(owner_pos, std::string::npos);
    EXPECT_EQ(json.find("\"owner\":", owner_pos + 1), std::string::npos)
        << "exactly one zone has a non-zero owner";
    std::size_t const zone_pos = json.find("\"zone\":");
    ASSERT_NE(zone_pos, std::string::npos);
    EXPECT_EQ(json.find("\"zone\":", zone_pos + 1), std::string::npos)
        << "exactly one spawn zone is linked";

    ManifestSpec const p = parseManifest(json);
    ASSERT_EQ(p.zones.size(), 2u);
    EXPECT_EQ(p.zones[0].name, "a");
    EXPECT_EQ(p.zones[0].owner_team, 0);
    EXPECT_EQ(p.zones[1].name, "b");
    EXPECT_EQ(p.zones[1].owner_team, 2);
    ASSERT_EQ(p.spawn_zones.size(), 2u);
    EXPECT_EQ(p.spawn_zones[0].zone_index, 1);
    EXPECT_EQ(p.spawn_zones[1].zone_index, k_spawn_zone_unlinked);
}

// maps/tools/ter_to_source.py's own build_manifest, run against a small
// synthetic Tribes 2 mission and checked into world/testdata/: build_manifest's JSON round-trips
// through parseManifest. This is the one place the converter's manifest
// shape is checked against the real C++ schema; ter_to_source_test.py checks
// build_manifest's own field values.
TEST(MapCompileParse, AcceptsAConverterProducedManifest) {
    std::ifstream in("src/unbound/world/testdata/converted_t2_manifest.json");
    ASSERT_TRUE(in.good());
    std::stringstream buffer;
    buffer << in.rdbuf();

    ManifestSpec const spec = parseManifest(buffer.str());
    EXPECT_EQ(spec.name, "katabatic_t2");
    EXPECT_DOUBLE_EQ(spec.cell_size_mm, 8000.0);
    ASSERT_EQ(spec.layers.size(), 1u);
    EXPECT_DOUBLE_EQ(spec.layers[0].z_step_mm, 31.25);
    EXPECT_DOUBLE_EQ(spec.layers[0].z_zero_mm, 0.0);
    ASSERT_EQ(spec.structures.size(), 3u);
    ASSERT_EQ(spec.objectives.size(), 2u);
    EXPECT_EQ(spec.objectives[0].team_id, 1);
    EXPECT_EQ(spec.objectives[1].team_id, 2);
    ASSERT_EQ(spec.spawn_zones.size(), 2u);
    EXPECT_EQ(spec.spawn_zones[0].team_id, 1);
    EXPECT_EQ(spec.spawn_zones[1].team_id, 2);
    ASSERT_TRUE(spec.skybox.has_value());
    EXPECT_EQ(spec.skybox->equirect_path, "skybox/snowy_park_01.jpg");
    EXPECT_EQ(spec.skybox->face_size, 512u);
}

// A manifest hand-written to the same grammar
// Editor.model.toManifest emits, covering every record kind the browser editor's model can
// produce. Pins the editor's JSON grammar against parseManifest so the two never drift; also
// exercises bakeMap end to end over synthetic images so the fixture stays bakeable.
TEST(MapCompileEditorGrammar, EditorSavedManifestParsesAndBakes) {
    std::ifstream in("src/unbound/world/testdata/editor_saved_manifest.json");
    ASSERT_TRUE(in.good());
    std::stringstream buffer;
    buffer << in.rdbuf();

    ManifestSpec const spec = parseManifest(buffer.str());
    ASSERT_EQ(spec.layers.size(), 3u);
    EXPECT_FALSE(spec.layers[1].style.fill_color == LayerStyle{}.fill_color);
    EXPECT_FALSE(spec.layers[1].style.grid_color == LayerStyle{}.grid_color);
    EXPECT_FALSE(spec.layers[1].style.height_line_color == LayerStyle{}.height_line_color);

    ASSERT_EQ(spec.structures.size(), 3u);
    EXPECT_EQ(spec.structures[0].kind, StructureKind::k_box);
    EXPECT_EQ(spec.structures[1].kind, StructureKind::k_wedge);
    EXPECT_EQ(spec.structures[2].kind, StructureKind::k_arc);
    ASSERT_EQ(spec.placements.size(), 3u);
    EXPECT_TRUE(spec.placements[0].ground_relative);
    EXPECT_FALSE(spec.structures[2].arc_concave);
    EXPECT_EQ(spec.structures[2].arc_edge, ArcEdge::k_rounded);

    ASSERT_EQ(spec.regions.size(), 3u);
    EXPECT_EQ(spec.regions[0].shape, RegionShape::k_circle);
    EXPECT_EQ(spec.regions[0].extent, RegionExtent::k_layer_gap);
    EXPECT_EQ(spec.regions[1].shape, RegionShape::k_wall);
    EXPECT_EQ(spec.regions[1].extent, RegionExtent::k_layer_offset);
    EXPECT_EQ(spec.regions[2].shape, RegionShape::k_polygon);
    EXPECT_EQ(spec.regions[2].extent, RegionExtent::k_z_span);

    ASSERT_EQ(spec.zones.size(), 1u);
    EXPECT_EQ(spec.zones[0].name, "west");
    EXPECT_EQ(spec.zones[0].owner_team, 2);
    EXPECT_EQ(spec.zones[0].kind, MapZoneKind::k_capture);

    ASSERT_EQ(spec.spawn_zones.size(), 4u);
    EXPECT_EQ(spec.spawn_zones[0].team_id, 1);
    EXPECT_EQ(spec.spawn_zones[1].team_id, 2);
    EXPECT_EQ(spec.spawn_zones[1].footprint.point_count, 4u);
    EXPECT_EQ(spec.spawn_zones[2].team_id, 0);
    EXPECT_EQ(spec.spawn_zones[3].zone_index, 0);

    ASSERT_EQ(spec.objectives.size(), 1u);

    ASSERT_TRUE(spec.play_bounds.has_value());
    EXPECT_FALSE(spec.bounds_style == BoundsStyle{});

    GameMap const map = bakeMap(spec, {makeImage(8, 8, std::vector<std::uint16_t>(64, 0)),
                                       makeImage(8, 8, std::vector<std::uint16_t>(64, 1000)),
                                       makeImage(8, 8, std::vector<std::uint16_t>(64, 2000))});
    ASSERT_EQ(map.zones.size(), 1u);
    EXPECT_EQ(map.zones[0].name, "west");
    EXPECT_EQ(map.zones[0].owner_team, 2);
    ASSERT_EQ(map.spawn_zones.size(), 4u);
    EXPECT_EQ(map.spawn_zones[3].zone_index, 0);
}

// --- drop-map: circle play bounds, frustum and sphere structures -----------------

std::string manifestWith(std::string const& tail) {
    return std::string(R"json({ "cell_size_mm": 1000,
      "layers": [ { "heightmap": "l.png", "z_zero_mm": 0, "z_step_mm": 1 } ], )json") +
           tail + " }";
}

void expectParseError(std::string const& text, std::string const& message) {
    try {
        parseManifest(text);
        FAIL() << "expected a rejection containing: " << message;
    } catch (std::runtime_error const& e) {
        EXPECT_NE(std::string(e.what()).find(message), std::string::npos) << e.what();
    }
}

TEST(MapCompileCircleBounds, ParsesACircle) {
    ManifestSpec const spec = parseManifest(manifestWith(
        R"json("play_bounds": { "shape": "circle", "center_mm": [1000, -2000], "radius_mm": 5000 })json"));
    ASSERT_TRUE(spec.play_bounds.has_value());
    EXPECT_EQ(*spec.play_bounds, circleBounds(1000.0, -2000.0, 5000.0));
}

TEST(MapCompileCircleBounds, ExplicitRectangleShapeParsesAsBefore) {
    ManifestSpec const spec = parseManifest(manifestWith(
        R"json("play_bounds": { "shape": "rectangle", "x_mm": [-1000, 1000], "y_mm": [-500, 500] })json"));
    ASSERT_TRUE(spec.play_bounds.has_value());
    EXPECT_EQ(*spec.play_bounds, (PlayBoundsMm{-1000.0, 1000.0, -500.0, 500.0}));
}

TEST(MapCompileCircleBounds, RejectsUnknownShape) {
    expectParseError(
        manifestWith(R"json("play_bounds": { "shape": "hexagon" })json"),
        R"(manifest.play_bounds.shape: unknown value "hexagon" (expected rectangle|circle))");
}

TEST(MapCompileCircleBounds, RejectsNonStringShape) {
    expectParseError(manifestWith(R"json("play_bounds": { "shape": 3 })json"),
                     "manifest.play_bounds.shape: expected a string");
}

TEST(MapCompileCircleBounds, RejectsMalformedCentre) {
    for (char const* centre : {"[1]", "[1, 2, 3]", "\"x\""}) {
        expectParseError(
            manifestWith(
                std::string(R"json("play_bounds": { "shape": "circle", "center_mm": )json") +
                centre + R"json(, "radius_mm": 100 })json"),
            "manifest.play_bounds.center_mm: expected [x, y]");
    }
}

TEST(MapCompileCircleBounds, RejectsNonPositiveRadius) {
    for (char const* r : {"0", "-5"}) {
        expectParseError(
            manifestWith(
                std::string(
                    R"json("play_bounds": { "shape": "circle", "center_mm": [0, 0], "radius_mm": )json") +
                r + " }"),
            "manifest.play_bounds.radius_mm must be > 0");
    }
}

TEST(MapCompileCircleBounds, RejectsACircleMissingCentreOrRadius) {
    expectParseError(
        manifestWith(R"json("play_bounds": { "shape": "circle", "radius_mm": 100 })json"),
        "manifest.play_bounds: a circle needs center_mm and radius_mm");
    expectParseError(
        manifestWith(R"json("play_bounds": { "shape": "circle", "center_mm": [0, 0] })json"),
        "manifest.play_bounds: a circle needs center_mm and radius_mm");
}

TEST(MapCompileCircleBounds, RectangleKeysOnACircleAreRejectedBeforeTheMissingKeyMessage) {
    expectParseError(
        manifestWith(
            R"json("play_bounds": { "shape": "circle", "x_mm": [-1, 1], "y_mm": [-1, 1] })json"),
        "manifest.play_bounds: a circle takes center_mm and radius_mm, not x_mm/y_mm");
}

TEST(MapCompileCircleBounds, CircleKeysOnARectangleAreRejectedBeforeTheXYRules) {
    expectParseError(
        manifestWith(R"json("play_bounds": { "center_mm": [0, 0], "x_mm": [-1, 1] })json"),
        R"(manifest.play_bounds: center_mm and radius_mm need "shape": "circle")");
    expectParseError(manifestWith(R"json("play_bounds": { "radius_mm": 100 })json"),
                     R"(manifest.play_bounds: center_mm and radius_mm need "shape": "circle")");
}

TEST(MapCompileCircleBounds, StyleKeysApplyToACircle) {
    ManifestSpec const spec = parseManifest(manifestWith(
        R"json("play_bounds": { "shape": "circle", "center_mm": [0, 0], "radius_mm": 5000,
                                "color": [0.2, 0.9, 1.0, 0.8], "grid_spacing_mm": 2000 })json"));
    EXPECT_FLOAT_EQ(spec.bounds_style.color.g, 0.9f);
    EXPECT_DOUBLE_EQ(spec.bounds_style.grid_spacing_mm, 2000.0);
}

TEST(MapCompileCircleBounds, SerializeRoundTripsACircleAndARectangle) {
    for (PlayBoundsMm const b :
         {circleBounds(1500.0, -2500.0, 7000.0), PlayBoundsMm{-2000.0, 3000.0, -1000.0, 4000.0}}) {
        ManifestSpec spec = specWithLayers(4000.0, {{0.0, 1.0}});
        spec.play_bounds = b;
        spec.bounds_style.grid_spacing_mm = 1500.0;
        ManifestSpec const p = parseManifest(serializeManifest(spec));
        ASSERT_TRUE(p.play_bounds.has_value());
        EXPECT_EQ(*p.play_bounds, b);
        EXPECT_EQ(p.bounds_style, spec.bounds_style);
    }
}

TEST(MapCompileCircleBounds, BakeRejectsACircleOutsideTheExtentAndAcceptsOneTouchingIt) {
    ManifestSpec outside = flatSlabSpec();  // extent +-8000 mm
    outside.play_bounds = circleBounds(0.0, 0.0, 8000.5);
    try {
        bakeMap(outside, flatSlabImages());
        FAIL() << "expected the circle outside the extent to be rejected";
    } catch (std::runtime_error const& e) {
        EXPECT_NE(std::string(e.what()).find("bake: play_bounds lies outside the map extent"),
                  std::string::npos)
            << e.what();
    }
    ManifestSpec offset = flatSlabSpec();
    offset.play_bounds = circleBounds(3000.0, 0.0, 5500.0);
    EXPECT_THROW(bakeMap(offset, flatSlabImages()), std::runtime_error);

    ManifestSpec touching = flatSlabSpec();
    touching.play_bounds = circleBounds(0.0, 0.0, 8000.0);
    EXPECT_NO_THROW(bakeMap(touching, flatSlabImages()));
}

TEST(MapCompileCircleBounds, BakeValidatesAnchorsAgainstTheCircleNotItsSquare) {
    ManifestSpec spec = flatSlabSpec();
    spec.play_bounds = circleBounds(0.0, 0.0, 5000.0);
    addObjective(&spec, MapObjective{ObjectiveKind::k_flag_stand, 1, 4000.0, 4000.0, 0.0});
    EXPECT_THROW(bakeMap(spec, flatSlabImages()), std::runtime_error);
    ManifestSpec ok = flatSlabSpec();
    ok.play_bounds = circleBounds(0.0, 0.0, 5000.0);
    addObjective(&ok, MapObjective{ObjectiveKind::k_flag_stand, 1, 3000.0, 3000.0, 0.0});
    EXPECT_NO_THROW(bakeMap(ok, flatSlabImages()));
}

TEST(MapCompileCircleBounds, OrientationMovesTheCentreLikeAnObjectiveAndKeepsTheRadius) {
    for (bool flip : {false, true}) {
        for (int turns = 0; turns < 4; ++turns) {
            GameMap map = minimalMapWithLayer();
            map.play_bounds = circleBounds(1000.0, -2500.0, 1200.0);
            map.objectives.push_back(
                MapObjective{ObjectiveKind::k_flag_stand, 1, 1000.0, -2500.0, 0.0});
            GameMap const r = transformMapOrientation(std::move(map), flip, turns);
            ASSERT_TRUE(r.play_bounds.has_value());
            ASSERT_EQ(r.objectives.size(), 1u);
            EXPECT_EQ(r.play_bounds->shape, PlayBoundsShape::k_circle);
            EXPECT_DOUBLE_EQ(r.play_bounds->center_x_mm, r.objectives[0].x_mm) << flip << turns;
            EXPECT_DOUBLE_EQ(r.play_bounds->center_y_mm, r.objectives[0].y_mm) << flip << turns;
            EXPECT_DOUBLE_EQ(r.play_bounds->radius_mm, 1200.0);
        }
    }
}

StructurePrimitive makeFrustum(double cx, double cy, double cz, double bottom, double top,
                               double half_h) {
    StructurePrimitive s;
    s.kind = StructureKind::k_frustum;
    s.center_x_mm = cx;
    s.center_y_mm = cy;
    s.center_z_mm = cz;
    s.radius_mm = bottom;
    s.top_radius_mm = top;
    s.half_z_mm = half_h;
    return s;
}

StructurePrimitive makeSphere(double cx, double cy, double cz, double r) {
    StructurePrimitive s;
    s.kind = StructureKind::k_sphere;
    s.center_x_mm = cx;
    s.center_y_mm = cy;
    s.center_z_mm = cz;
    s.radius_mm = r;
    return s;
}

TEST(MapCompileRevolution, ParsesFrustumAndSphereKeys) {
    ManifestSpec const spec = parseManifest(manifestWith(R"json("structures": [
        { "kind": "frustum", "center_mm": [100, 200, 300], "bottom_radius_mm": 6000,
          "top_radius_mm": 5000, "half_height_mm": 4000 },
        { "kind": "sphere", "center_mm": [-100, -200, 700], "radius_mm": 3000 } ])json"));
    ASSERT_EQ(spec.structures.size(), 2u);
    StructurePrimitive const& f = spec.structures[0];
    EXPECT_EQ(f.kind, StructureKind::k_frustum);
    EXPECT_DOUBLE_EQ(f.center_x_mm, 100.0);
    EXPECT_DOUBLE_EQ(f.center_z_mm, 300.0);
    EXPECT_DOUBLE_EQ(f.radius_mm, 6000.0);
    EXPECT_DOUBLE_EQ(f.top_radius_mm, 5000.0);
    EXPECT_DOUBLE_EQ(f.half_z_mm, 4000.0);
    StructurePrimitive const& sp = spec.structures[1];
    EXPECT_EQ(sp.kind, StructureKind::k_sphere);
    EXPECT_DOUBLE_EQ(sp.center_y_mm, -200.0);
    EXPECT_DOUBLE_EQ(sp.radius_mm, 3000.0);
}

TEST(MapCompileRevolution, RejectsEachInvalidOrMissingKeyWithItsMessage) {
    auto frustum = [](std::string const& keys) {
        return manifestWith(
            R"json("structures": [ { "kind": "frustum", "center_mm": [0, 0, 0], )json" + keys +
            " } ]");
    };
    expectParseError(frustum(R"("bottom_radius_mm": 0, "top_radius_mm": 1, "half_height_mm": 1)"),
                     "structure.bottom_radius_mm must be > 0");
    expectParseError(frustum(R"("bottom_radius_mm": 1, "top_radius_mm": -1, "half_height_mm": 1)"),
                     "structure.top_radius_mm must be >= 0");
    expectParseError(frustum(R"("bottom_radius_mm": 1, "top_radius_mm": 0, "half_height_mm": 0)"),
                     "structure.half_height_mm must be > 0");
    expectParseError(frustum(R"("bottom_radius_mm": 1, "half_height_mm": 1)"),
                     R"(structure: missing required field "top_radius_mm")");
    expectParseError(
        manifestWith(
            R"json("structures": [ { "kind": "sphere", "center_mm": [0, 0, 0], "radius_mm": 0 } ])json"),
        "structure.radius_mm must be > 0");
    expectParseError(
        manifestWith(R"json("structures": [ { "kind": "sphere", "center_mm": [0, 0, 0] } ])json"),
        R"(structure: missing required field "radius_mm")");
    expectParseError(
        manifestWith(R"json("structures": [ { "kind": "torus", "center_mm": [0, 0, 0] } ])json"),
        R"(structure.kind: unknown value "torus" (expected box|wedge|arc|frustum|sphere|bend|capsule))");
}

TEST(MapCompileRevolution, RejectsANonNumberRadiusWithExpectedANumber) {
    auto frustum = [](std::string const& keys) {
        return manifestWith(
            R"json("structures": [ { "kind": "frustum", "center_mm": [0, 0, 0], )json" + keys +
            " } ]");
    };
    expectParseError(
        frustum(R"("bottom_radius_mm": "big", "top_radius_mm": 1, "half_height_mm": 1)"),
        "structure.bottom_radius_mm: expected a number");
    expectParseError(frustum(R"("bottom_radius_mm": 1, "top_radius_mm": [1], "half_height_mm": 1)"),
                     "structure.top_radius_mm: expected a number");
    expectParseError(
        manifestWith(
            R"json("structures": [ { "kind": "sphere", "center_mm": [0, 0, 0], "radius_mm": true } ])json"),
        "structure.radius_mm: expected a number");
    expectParseError(
        manifestWith(
            R"json("play_bounds": { "shape": "circle", "center_mm": [0, 0], "radius_mm": "5000" })json"),
        "manifest.play_bounds.radius_mm: expected a number");
}

TEST(MapCompileRevolution, SerializeRoundTripsAllFrustumCasesAndASphere) {
    ManifestSpec spec = specWithLayers(4000.0, {{0.0, 1.0}});
    addStructure(&spec, makeFrustum(100.0, 200.0, 300.0, 6000.0, 5000.0, 4000.0), {});
    addStructure(&spec, makeFrustum(-100.0, 0.0, 300.0, 2000.0, 2000.0, 1000.0), {});
    addStructure(&spec, makeFrustum(0.0, -300.0, 900.0, 2500.0, 0.0, 1500.0), {});
    addStructure(&spec, makeSphere(700.0, 800.0, 900.0, 3000.0), {});
    ManifestSpec const p = parseManifest(serializeManifest(spec));
    ASSERT_EQ(p.structures.size(), spec.structures.size());
    for (std::size_t i = 0; i < spec.structures.size(); ++i) {
        StructurePrimitive const& a = spec.structures[i];
        StructurePrimitive const& b = p.structures[i];
        EXPECT_EQ(a.kind, b.kind) << i;
        EXPECT_DOUBLE_EQ(a.center_x_mm, b.center_x_mm) << i;
        EXPECT_DOUBLE_EQ(a.center_y_mm, b.center_y_mm) << i;
        EXPECT_DOUBLE_EQ(a.center_z_mm, b.center_z_mm) << i;
        EXPECT_DOUBLE_EQ(a.radius_mm, b.radius_mm) << i;
        EXPECT_DOUBLE_EQ(a.top_radius_mm, b.top_radius_mm) << i;
        EXPECT_DOUBLE_EQ(a.half_z_mm, b.half_z_mm) << i;
    }
}

TEST(MapCompileRevolution, MirrorDuplicatesAFrustumAtTheReflectedCentre) {
    ManifestSpec spec = specWithLayers(1000.0, {{0.0, 1.0}});
    spec.mirror = MirrorMode::k_e;
    addStructure(&spec, makeBox(2000.0, 500.0, 3000.0, 0.0), {});
    addStructure(&spec, makeFrustum(2000.0, 500.0, 3000.0, 800.0, 400.0, 600.0), {});
    GameMap const map = bakeMap(spec, {makeImage(2, 2, {10, 10, 10, 10})});
    ASSERT_EQ(map.structures.size(), 4u);
    // Each authored structure and its reflection; the box's copy is the reference reflection.
    StructurePrimitive const* box_copy = nullptr;
    std::vector<StructurePrimitive const*> frustums;
    for (StructurePrimitive const& s : map.structures) {
        if (s.kind == StructureKind::k_frustum) frustums.push_back(&s);
        if (s.kind == StructureKind::k_box && s.center_x_mm != 2000.0) box_copy = &s;
    }
    ASSERT_NE(box_copy, nullptr);
    ASSERT_EQ(frustums.size(), 2u);
    StructurePrimitive const* copy = frustums[0]->center_x_mm == 2000.0 ? frustums[1] : frustums[0];
    EXPECT_DOUBLE_EQ(copy->center_x_mm, box_copy->center_x_mm);
    EXPECT_DOUBLE_EQ(copy->center_y_mm, box_copy->center_y_mm);
    EXPECT_DOUBLE_EQ(copy->center_z_mm, 3000.0);
    EXPECT_DOUBLE_EQ(copy->radius_mm, 800.0);
    EXPECT_DOUBLE_EQ(copy->top_radius_mm, 400.0);
    EXPECT_DOUBLE_EQ(copy->half_z_mm, 600.0);
}

// --- tapered box: top_inset_mm / top_scale -----------------------------------

std::string boxWith(std::string const& keys, char const* kind = "box") {
    return manifestWith(std::string(R"json("structures": [ { "kind": ")json") + kind +
                        R"json(", "center_mm": [0, 0, 0], "half_mm": [2000, 1000, 500])json" +
                        keys + " } ]");
}

TEST(MapCompileTaperedBox, TopInsetMapsToTheFourFieldsInOrder) {
    ManifestSpec const spec = parseManifest(boxWith(R"(, "top_inset_mm": [100, 200, -300, 400])"));
    ASSERT_EQ(spec.structures.size(), 1u);
    StructurePrimitive const& b = spec.structures[0];
    EXPECT_DOUBLE_EQ(b.top_inset_neg_x_mm, 100.0);
    EXPECT_DOUBLE_EQ(b.top_inset_pos_x_mm, 200.0);
    EXPECT_DOUBLE_EQ(b.top_inset_neg_y_mm, -300.0);
    EXPECT_DOUBLE_EQ(b.top_inset_pos_y_mm, 400.0);
}

TEST(MapCompileTaperedBox, TopScaleSetsEachAxisInsetsFromItsHalfExtent) {
    for (double s : {0.9, 1.2}) {
        ManifestSpec const spec = parseManifest(boxWith(", \"top_scale\": " + std::to_string(s)));
        ASSERT_EQ(spec.structures.size(), 1u);
        StructurePrimitive const& b = spec.structures[0];
        EXPECT_NEAR(b.top_inset_neg_x_mm, (1.0 - s) * b.half_x_mm, 1e-9) << s;
        EXPECT_NEAR(b.top_inset_pos_x_mm, (1.0 - s) * b.half_x_mm, 1e-9) << s;
        EXPECT_NEAR(b.top_inset_neg_y_mm, (1.0 - s) * b.half_y_mm, 1e-9) << s;
        EXPECT_NEAR(b.top_inset_pos_y_mm, (1.0 - s) * b.half_y_mm, 1e-9) << s;
    }
}

TEST(MapCompileTaperedBox, PlainBoxHasZeroInsets) {
    ManifestSpec const spec = parseManifest(boxWith(""));
    ASSERT_EQ(spec.structures.size(), 1u);
    EXPECT_FALSE(boxIsTapered(spec.structures[0]));
}

TEST(MapCompileTaperedBox, RejectsEachInvalidKeyWithItsMessage) {
    expectParseError(boxWith(R"(, "top_inset_mm": [1, 2, 3])"),
                     "structure.top_inset_mm must be an array of 4 numbers");
    expectParseError(boxWith(R"(, "top_inset_mm": 5)"),
                     "structure.top_inset_mm must be an array of 4 numbers");
    expectParseError(boxWith(R"(, "top_scale": 0)"), "structure.top_scale must be > 0");
    expectParseError(boxWith(R"(, "top_scale": -1)"), "structure.top_scale must be > 0");
    expectParseError(boxWith(R"(, "top_inset_mm": [0, 0, 0, 0], "top_scale": 0.9)"),
                     "structure.top_inset_mm and structure.top_scale are exclusive");
    expectParseError(boxWith(R"(, "top_scale": 0.9)", "wedge"),
                     "structure.top_inset_mm and structure.top_scale apply only to a box");
    expectParseError(boxWith(R"(, "top_inset_mm": [1, 0, 0, 0])", "wedge"),
                     "structure.top_inset_mm and structure.top_scale apply only to a box");
    expectParseError(boxWith(R"(, "top_inset_mm": [2500, 1500, 0, 0])"),
                     "structure top face has no area");
    expectParseError(boxWith(R"(, "top_inset_mm": [0, 0, 1000, 1000])"),
                     "structure top face has no area");
}

TEST(MapCompileTaperedBox, ExportRoundTripsTheInsets) {
    ManifestSpec spec = parseManifest(boxWith(R"(, "top_inset_mm": [100, 200, -300, 400])"));
    std::string const json = serializeManifest(spec);
    EXPECT_NE(json.find("top_inset_mm"), std::string::npos);
    EXPECT_EQ(json.find("top_scale"), std::string::npos);
    ManifestSpec const p = parseManifest(json);
    ASSERT_EQ(p.structures.size(), 1u);
    StructurePrimitive const& a = spec.structures[0];
    StructurePrimitive const& b = p.structures[0];
    EXPECT_DOUBLE_EQ(b.top_inset_neg_x_mm, a.top_inset_neg_x_mm);
    EXPECT_DOUBLE_EQ(b.top_inset_pos_x_mm, a.top_inset_pos_x_mm);
    EXPECT_DOUBLE_EQ(b.top_inset_neg_y_mm, a.top_inset_neg_y_mm);
    EXPECT_DOUBLE_EQ(b.top_inset_pos_y_mm, a.top_inset_pos_y_mm);
    EXPECT_DOUBLE_EQ(b.half_x_mm, a.half_x_mm);
}

TEST(MapCompileTaperedBox, RejectsANonPositiveHalfWithItsOwnMessage) {
    for (char const* half : {"[0, 1000, 500]", "[2000, -1, 500]", "[2000, 1000, 0]"}) {
        expectParseError(manifestWith(std::string(R"json("structures": [ { "kind": "box",
            "center_mm": [0, 0, 0], "half_mm": )json") +
                                      half + " } ]"),
                         "structure.half_mm must be > 0 on a box");
    }
}

StructurePrimitive asymmetricTaperedBox(double cx, double cy, double cz) {
    StructurePrimitive s = makeBox(cx, cy, cz, 0.3);
    s.top_inset_neg_x_mm = 300.0;
    s.top_inset_pos_x_mm = -150.0;
    s.top_inset_neg_y_mm = 50.0;
    s.top_inset_pos_y_mm = 450.0;
    return s;
}

// Whether `copy` contains every sampled point around `original` exactly where `original`
// contains it after the point is mirrored by (sx, sy).
bool mirrorsContainment(StructurePrimitive const& original, StructurePrimitive const& copy,
                        double sx, double sy) {
    int solid = 0;
    for (double x = -1300.0; x <= 1300.0; x += 97.3) {
        for (double y = -1300.0; y <= 1300.0; y += 101.9) {
            for (double z = -1100.0; z <= 1100.0; z += 113.1) {
                Vec3<double> const p{original.center_x_mm + x, original.center_y_mm + y,
                                     original.center_z_mm + z};
                bool const in = structureContainsPoint(original, p);
                solid += in ? 1 : 0;
                if (structureContainsPoint(copy, {sx * p.x, sy * p.y, p.z}) != in) return false;
            }
        }
    }
    return solid > 0;
}

TEST(MapCompileTaperedBox, BakeMirrorKeepsAnAsymmetricTaperedBoxsContainment) {
    ManifestSpec spec = specWithLayers(1000.0, {{0.0, 1.0}});
    spec.mirror = MirrorMode::k_ne;
    addStructure(&spec, asymmetricTaperedBox(2500.0, 1800.0, 3000.0), {});
    GameMap const map = bakeMap(spec, {makeImage(2, 2, {10, 10, 10, 10})});
    ASSERT_EQ(map.structures.size(), 4u);
    StructurePrimitive const& original = map.structures[0];
    for (auto [sx, sy] : {std::pair{-1.0, 1.0}, std::pair{1.0, -1.0}, std::pair{-1.0, -1.0}}) {
        bool found = false;
        for (StructurePrimitive const& copy : map.structures) {
            found = found || mirrorsContainment(original, copy, sx, sy);
        }
        EXPECT_TRUE(found) << "no copy mirrors the original by (" << sx << ", " << sy << ")";
    }
}

TEST(MapCompileTaperedBox, FlipXKeepsAnAsymmetricTaperedBoxsContainment) {
    GameMap map = threeByTwoMap();
    map.structures.push_back(asymmetricTaperedBox(500.0, -300.0, 100.0));
    StructurePrimitive const original = map.structures[0];
    GameMap const result = transformMapOrientation(std::move(map), true, 0);
    ASSERT_EQ(result.structures.size(), 1u);
    EXPECT_TRUE(mirrorsContainment(original, result.structures[0], -1.0, 1.0));
}

TEST(MapCompileTaperedBox, ExportOfAPlainBoxOmitsTopInset) {
    ManifestSpec const spec = parseManifest(boxWith(""));
    EXPECT_EQ(serializeManifest(spec).find("top_inset_mm"), std::string::npos);
}

// --- sloped arcs, bowl ends and bends ----------------------------------------------------------

std::string pipeManifest(std::string const& structures, char const* mirror = "none") {
    return manifestWith(std::string(R"json("mirror": ")json") + mirror +
                        R"json(", "structures": [ )json" + structures + " ]");
}

constexpr char const* k_half_pipe_keys =
    R"json("kind": "arc", "center_mm": [1000, 2000, 6000], "radius_mm": 6000, "sweep_deg": 180,
       "sweep_start_deg": -90, "length_mm": 20000, "yaw_deg": 20)json";

// The half-pipe object with `extra` keys (each with a leading comma) added.
std::string halfPipeObject(std::string const& extra) {
    return std::string("{ ") + k_half_pipe_keys + extra + " }";
}
std::string halfPipeWith(std::string const& extra) { return pipeManifest(halfPipeObject(extra)); }

// The same half-pipe placed elsewhere.
constexpr char const* k_far_half_pipe_keys =
    R"json("kind": "arc", "center_mm": [9000, -30000, 6000], "radius_mm": 6000, "sweep_deg": 180,
       "sweep_start_deg": -90, "length_mm": 20000, "yaw_deg": 20)json";

constexpr char const* k_bend_keys =
    R"json("kind": "bend", "center_mm": [-3000, 500, 6000], "radius_mm": 6000, "sweep_deg": 180,
       "sweep_start_deg": -90, "bend_radius_mm": 20000, "bend_deg": 90, "yaw_deg": 30)json";

std::string bendWith(std::string const& keys) { return pipeManifest("{ " + keys + " }"); }

// Whether `copy` contains every sampled point within a pipe's reach of `original` exactly where
// `original` contains it after the point is mirrored by (sx, sy).
bool pipeMirrorsContainment(StructurePrimitive const& original, StructurePrimitive const& copy,
                            double sx, double sy) {
    double const reach = original.bend_radius_mm + original.length_mm / 2.0 + 8000.0;
    int solid = 0;
    for (double x = -reach; x <= reach; x += 397.3) {
        for (double y = -reach; y <= reach; y += 401.9) {
            for (double z = -7000.0; z <= 7000.0; z += 173.1) {
                Vec3<double> const p{original.center_x_mm + x, original.center_y_mm + y,
                                     original.center_z_mm + z};
                bool const in = structureContainsPoint(original, p);
                solid += in ? 1 : 0;
                if (structureContainsPoint(copy, {sx * p.x, sy * p.y, p.z}) != in) return false;
            }
        }
    }
    return solid > 0;
}

TEST(MapCompilePipe, ParsesSlopeAndBowlEnds) {
    ManifestSpec const sloped = parseManifest(halfPipeWith(R"(, "slope": 0.25)"));
    ASSERT_EQ(sloped.structures.size(), 1u);
    EXPECT_DOUBLE_EQ(sloped.structures[0].slope, 0.25);
    EXPECT_FALSE(sloped.placements[0].bowl_start || sloped.placements[0].bowl_end);
    EXPECT_DOUBLE_EQ(parseManifest(halfPipeWith("")).structures[0].slope, 0.0);

    struct Case {
        char const* value;
        bool start;
        bool end;
    };
    for (Case const c : {Case{"none", false, false}, Case{"start", true, false},
                         Case{"end", false, true}, Case{"both", true, true}}) {
        ManifestSpec const spec =
            parseManifest(halfPipeWith(std::string(R"(, "bowl_ends": ")") + c.value + "\""));
        EXPECT_EQ(spec.placements[0].bowl_start, c.start) << c.value;
        EXPECT_EQ(spec.placements[0].bowl_end, c.end) << c.value;
    }
}

TEST(MapCompilePipe, RejectsBadSlopeAndBowlEnds) {
    expectParseError(
        halfPipeWith(R"(, "bowl_ends": "middle")"),
        R"(structure.bowl_ends: unknown value "middle" (expected none|start|end|both))");
    expectParseError(halfPipeWith(R"(, "bowl_ends": "end", "slope": 0.1)"),
                     "structure.bowl_ends needs a level pipe");
    expectParseError(pipeManifest(R"json({ "kind": "arc", "center_mm": [0, 0, 0], "radius_mm": 6000,
            "sweep_deg": 180, "length_mm": 1000, "bowl_ends": "both" })json"),
                     "structure.bowl_ends needs a sweep centred below the axis");
    expectParseError(pipeManifest(R"json({ "kind": "arc", "center_mm": [0, 0, 0], "radius_mm": 6000,
            "sweep_deg": 270, "sweep_start_deg": -135, "length_mm": 1000, "bowl_ends": "both" })json"),
                     "structure.bowl_ends needs a sweep of at most 180 degrees");
    // Checked in order: a sloped, off-centre pipe reports the slope first.
    expectParseError(pipeManifest(R"json({ "kind": "arc", "center_mm": [0, 0, 0], "radius_mm": 6000,
            "sweep_deg": 270, "length_mm": 1000, "slope": 0.1, "bowl_ends": "both" })json"),
                     "structure.bowl_ends needs a level pipe");
    std::string const box =
        R"json({ "kind": "box", "center_mm": [0, 0, 0], "half_mm": [1000, 1000, 1000])json";
    expectParseError(pipeManifest(box + R"(, "slope": 0.1 })"),
                     "structure.slope: only an arc can slope");
    expectParseError(pipeManifest(box + R"(, "bowl_ends": "both" })"),
                     "structure.bowl_ends: only an arc has bowl ends");
}

TEST(MapCompilePipe, ParsesABendWithItsDefaults) {
    ManifestSpec const spec = parseManifest(bendWith(k_bend_keys));
    ASSERT_EQ(spec.structures.size(), 1u);
    StructurePrimitive const& b = spec.structures[0];
    EXPECT_EQ(b.kind, StructureKind::k_bend);
    EXPECT_DOUBLE_EQ(b.center_x_mm, -3000.0);
    EXPECT_DOUBLE_EQ(b.radius_mm, 6000.0);
    EXPECT_NEAR(b.sweep_rad, k_pi, 1e-12);
    EXPECT_NEAR(b.sweep_start_rad, -k_pi / 2.0, 1e-12);
    EXPECT_DOUBLE_EQ(b.bend_radius_mm, 20000.0);
    EXPECT_NEAR(b.bend_rad, k_pi / 2.0, 1e-12);
    EXPECT_NEAR(b.yaw_rad, 30.0 * k_pi / 180.0, 1e-12);
    EXPECT_TRUE(b.arc_concave);
    EXPECT_DOUBLE_EQ(b.thickness_mm, 300.0);
    EXPECT_EQ(b.arc_edge, ArcEdge::k_straight);

    ManifestSpec const plain = parseManifest(bendWith(
        R"json("kind": "bend", "center_mm": [0, 0, 0], "radius_mm": 6000, "sweep_deg": 90,
            "bend_radius_mm": 0, "bend_deg": 180)json"));
    EXPECT_DOUBLE_EQ(plain.structures[0].sweep_start_rad, 0.0);
    EXPECT_DOUBLE_EQ(plain.structures[0].bend_radius_mm, 0.0);
}

TEST(MapCompilePipe, RejectsABadBendInTheDocumentedOrder) {
    auto bend = [](std::string const& keys) {
        return bendWith(R"json("kind": "bend", "center_mm": [0, 0, 0], )json" + keys);
    };
    expectParseError(bend(R"("radius_mm": 0, "thickness_mm": -1, "sweep_deg": 90,
                             "bend_radius_mm": 20000, "bend_deg": 90)"),
                     "structure.radius_mm must be > 0");
    expectParseError(bend(R"("radius_mm": 6000, "thickness_mm": -1, "sweep_deg": 0,
                             "bend_radius_mm": 20000, "bend_deg": 90)"),
                     "structure.thickness_mm must be >= 0 on a bend");
    expectParseError(bend(R"("radius_mm": 6000, "sweep_deg": 0, "bend_radius_mm": 20000,
                             "bend_deg": 0)"),
                     "structure.sweep_deg must be > 0 on a bend");
    expectParseError(bend(R"("radius_mm": 6000, "sweep_deg": 90, "bend_radius_mm": -1,
                             "bend_deg": 0)"),
                     "structure.bend_deg must be in (0, 360]");
    expectParseError(bend(R"("radius_mm": 6000, "sweep_deg": 90, "bend_radius_mm": 20000,
                             "bend_deg": 361)"),
                     "structure.bend_deg must be in (0, 360]");
    expectParseError(bend(R"("radius_mm": 6000, "sweep_deg": 90, "bend_radius_mm": -1,
                             "bend_deg": 90)"),
                     "structure.bend_radius_mm must be >= 0");
    expectParseError(bend(R"("radius_mm": 6000, "sweep_deg": 90, "bend_radius_mm": 6100,
                             "bend_deg": 90)"),
                     "structure.bend_radius_mm must be >= radius_mm (+ thickness_mm when concave): "
                     "the tube may not cross its own axis");
    // A convex corner needs only radius_mm.
    EXPECT_NO_THROW(parseManifest(bend(R"("radius_mm": 6000, "sweep_deg": 90, "concave": false,
                                          "bend_radius_mm": 6100, "bend_deg": 90)")));
    expectParseError(bend(R"("radius_mm": 6000, "sweep_deg": 90, "sweep_start_deg": -45,
                             "bend_radius_mm": 0, "bend_deg": 180)"),
                     "structure: a bowl (bend_radius_mm 0) needs its cross-section on one side of "
                     "its axis");
    EXPECT_NO_THROW(parseManifest(bend(R"("radius_mm": 6000, "sweep_deg": 90,
                                          "sweep_start_deg": -90, "bend_radius_mm": 0,
                                          "bend_deg": 180)")));
    expectParseError(bend(R"("sweep_deg": 90, "bend_radius_mm": 0)"),
                     R"(structure: missing required field)");
}

TEST(MapCompilePipe, SerializeRoundTripsSlopeBowlEndsAndBends) {
    ManifestSpec const spec = parseManifest(pipeManifest(
        halfPipeObject(R"(, "slope": -0.2)") + ", " + halfPipeObject(R"(, "bowl_ends": "start")") +
        ", { " + k_bend_keys + R"(, "edge": "rounded", "thickness_mm": 450 })"));
    ManifestSpec const back = parseManifest(serializeManifest(spec));
    ASSERT_EQ(back.structures.size(), 3u);
    EXPECT_DOUBLE_EQ(back.structures[0].slope, -0.2);
    EXPECT_TRUE(back.placements[1].bowl_start);
    EXPECT_FALSE(back.placements[1].bowl_end);
    EXPECT_DOUBLE_EQ(back.structures[1].slope, 0.0);
    StructurePrimitive const& a = spec.structures[2];
    StructurePrimitive const& b = back.structures[2];
    EXPECT_EQ(b.kind, StructureKind::k_bend);
    EXPECT_DOUBLE_EQ(b.center_x_mm, a.center_x_mm);
    EXPECT_DOUBLE_EQ(b.radius_mm, a.radius_mm);
    EXPECT_DOUBLE_EQ(b.thickness_mm, 450.0);
    EXPECT_EQ(b.arc_edge, ArcEdge::k_rounded);
    EXPECT_NEAR(b.sweep_rad, a.sweep_rad, 1e-9);
    EXPECT_NEAR(b.sweep_start_rad, a.sweep_start_rad, 1e-9);
    EXPECT_DOUBLE_EQ(b.bend_radius_mm, a.bend_radius_mm);
    EXPECT_NEAR(b.bend_rad, a.bend_rad, 1e-9);
    EXPECT_NEAR(b.yaw_rad, a.yaw_rad, 1e-9);
}

TEST(MapCompilePipe, BakeAddsJoinedBowlsAfterTheirArc) {
    GameMap const map = bakeMap(parseManifest(halfPipeWith(R"(, "bowl_ends": "both")")),
                                {makeImage(2, 2, {10, 10, 10, 10})});
    ASSERT_EQ(map.structures.size(), 3u);
    EXPECT_EQ(map.structures[0].kind, StructureKind::k_arc);
    StructurePrimitive unjoined = map.structures[0];
    unjoined.start_joined = false;
    unjoined.end_joined = false;
    std::vector<StructurePrimitive> const want = bowlEndsFor(unjoined, true, true);
    ASSERT_EQ(want.size(), 2u);
    for (std::size_t i = 0; i < 2; ++i) {
        StructurePrimitive const& b = map.structures[i + 1];
        EXPECT_EQ(b.kind, StructureKind::k_bend) << i;
        EXPECT_NEAR(b.center_x_mm, want[i].center_x_mm, 1e-6) << i;
        EXPECT_NEAR(b.center_y_mm, want[i].center_y_mm, 1e-6) << i;
        EXPECT_NEAR(b.sweep_start_rad, want[i].sweep_start_rad, 1e-12) << i;
        EXPECT_TRUE(b.start_joined && b.end_joined) << i;
    }
    EXPECT_TRUE(map.structures[0].start_joined && map.structures[0].end_joined);
}

TEST(MapCompilePipe, MirroredSlopedArcsBendsAndBowlsKeepContainmentAndJoins) {
    GameMap const map =
        bakeMap(parseManifest(pipeManifest(halfPipeObject(R"(, "slope": 0.3)") + ", { " +
                                               k_bend_keys + " }, { " + k_far_half_pipe_keys +
                                               R"(, "bowl_ends": "both" })",
                                           "e")),
                {makeImage(2, 2, {10, 10, 10, 10})});
    // Each authored structure (each bowl included) is followed by its mirror copy.
    ASSERT_EQ(map.structures.size(), 10u);
    for (std::size_t i = 0; i < map.structures.size(); i += 2) {
        StructurePrimitive const& s = map.structures[i];
        StructurePrimitive const& m = map.structures[i + 1];
        EXPECT_EQ(m.kind, s.kind) << i;
        EXPECT_TRUE(pipeMirrorsContainment(s, m, -1.0, 1.0)) << i;
    }
    for (std::size_t i = 4; i < 10; ++i) {
        EXPECT_TRUE(map.structures[i].start_joined && map.structures[i].end_joined) << i;
    }
}

TEST(MapCompilePipe, ExportWritesBowlsAsBendsAndKeepsTheSlope) {
    GameMap const map =
        bakeMap(parseManifest(pipeManifest(halfPipeObject(R"(, "slope": 0.3)") + ", { " +
                                           k_far_half_pipe_keys + R"(, "bowl_ends": "end" })")),
                {makeImage(2, 2, {10, 10, 10, 10})});
    ASSERT_EQ(map.structures.size(), 3u);
    std::string const dir = tempDir() + "/exp_pipes";
    exportMap(map, dir, "p");
    std::ifstream in(dir + "/p.json");
    std::stringstream text;
    text << in.rdbuf();
    EXPECT_EQ(text.str().find("bowl_ends"), std::string::npos);
    ManifestSpec const back = parseManifest(text.str());
    ASSERT_EQ(back.structures.size(), 3u);
    EXPECT_DOUBLE_EQ(back.structures[0].slope, 0.3);
    EXPECT_EQ(back.structures[1].kind, StructureKind::k_arc);
    EXPECT_FALSE(back.placements[1].bowl_start || back.placements[1].bowl_end);
    EXPECT_EQ(back.structures[2].kind, StructureKind::k_bend);
    EXPECT_NEAR(back.structures[2].center_y_mm, map.structures[2].center_y_mm, 1e-3);
    EXPECT_NEAR(back.structures[2].sweep_start_rad, map.structures[2].sweep_start_rad, 1e-9);
}

// --- region style ------------------------------------------------------------

std::string regionStyleManifest(std::string const& colour_keys) {
    return R"json({ "cell_size_mm": 1000, "mirror": "e",
      "layers": [ { "heightmap": "l.png", "z_zero_mm": 0, "z_step_mm": 1 },
                  { "heightmap": "l.png", "z_zero_mm": 0, "z_step_mm": 1 } ],
      "regions": [ { "shape": "circle", "sign": "void", "extent": "layer_gap", "base_layer": 0,
                     "center_mm": [0, 0], "radius_mm": 1000)json" +
           colour_keys + " } ] }";
}

TEST(MapCompileRegionStyle, NoColourKeyLeavesRegionUnstyled) {
    ManifestSpec const spec = parseManifest(regionStyleManifest(""));
    ASSERT_EQ(spec.regions.size(), 1u);
    EXPECT_FALSE(spec.regions[0].style.has_value());
}

TEST(MapCompileRegionStyle, AllThreeKeysParseIntoStyle) {
    ManifestSpec const spec = parseManifest(regionStyleManifest(
        R"(, "fill_color": [0.25, 0.5, 0.75, 1], "grid_color": [0.5, 0.5, 0.5, 0.5],)"
        R"( "outline_color": [1, 0, 0, 1])"));
    ASSERT_EQ(spec.regions.size(), 1u);
    ASSERT_TRUE(spec.regions[0].style.has_value());
    StructureStyle const& s = *spec.regions[0].style;
    EXPECT_EQ(s.fill_color, (LayerRgba{0.25f, 0.5f, 0.75f, 1.0f}));
    EXPECT_EQ(s.grid_color, (LayerRgba{0.5f, 0.5f, 0.5f, 0.5f}));
    EXPECT_EQ(s.outline_color, (LayerRgba{1.0f, 0.0f, 0.0f, 1.0f}));
}

TEST(MapCompileRegionStyle, AnySingleKeyStylesRegionAndOthersTakeDefaults) {
    for (char const* key : {"fill_color", "grid_color", "outline_color"}) {
        ManifestSpec const spec = parseManifest(
            regionStyleManifest(std::string(", \"") + key + "\": [0.25, 0.5, 0.75, 1]"));
        ASSERT_EQ(spec.regions.size(), 1u) << key;
        ASSERT_TRUE(spec.regions[0].style.has_value()) << key;
        StructureStyle const& s = *spec.regions[0].style;
        LayerRgba const set{0.25f, 0.5f, 0.75f, 1.0f};
        StructureStyle const defaults;
        EXPECT_EQ(s.fill_color, std::string(key) == "fill_color" ? set : defaults.fill_color)
            << key;
        EXPECT_EQ(s.grid_color, std::string(key) == "grid_color" ? set : defaults.grid_color)
            << key;
        EXPECT_EQ(s.outline_color,
                  std::string(key) == "outline_color" ? set : defaults.outline_color)
            << key;
    }
}

TEST(MapCompileRegionStyle, RejectsMalformedColourNamingTheKey) {
    for (char const* bad :
         {R"(, "grid_color": [0.1, 0.2, 0.3])", R"(, "grid_color": [0.1, "x", 0.3, 0.4])",
          R"(, "grid_color": [0.1, 0.2, 0.3, 1.5])"}) {
        try {
            (void)parseManifest(regionStyleManifest(bad));
            ADD_FAILURE() << "expected a rejection for " << bad;
        } catch (std::runtime_error const& e) {
            EXPECT_NE(std::string(e.what()).find("region.grid_color"), std::string::npos)
                << e.what();
        }
    }
}

TEST(MapCompileRegionStyle, MirrorCopiesCarryTheStyle) {
    ManifestSpec spec = flatSlabSpec();
    spec.mirror = MirrorMode::k_e;
    Region styled = makeCircleRegion(2000.0, 500.0, 800.0);
    StructureStyle style;
    style.fill_color = LayerRgba{0.25f, 0.5f, 0.75f, 1.0f};
    style.outline_color = LayerRgba{1.0f, 0.0f, 0.0f, 1.0f};
    styled.style = style;
    addRegion(&spec, styled);
    addRegion(&spec, makeCircleRegion(2000.0, -1000.0, 600.0));
    GameMap const map = bakeMap(spec, flatSlabImages());

    std::size_t styled_count = 0;
    std::size_t plain_count = 0;
    for (Region const& r : map.regions) {
        if (r.style.has_value()) {
            ++styled_count;
            EXPECT_EQ(*r.style, style);
        } else {
            ++plain_count;
        }
    }
    EXPECT_EQ(styled_count, 2u);
    EXPECT_EQ(plain_count, 2u);
}

TEST(MapCompileRegionStyle, SerializeRoundTripsStyledUnstyledAndAllDefault) {
    ManifestSpec spec = flatSlabSpec();
    Region custom = makeCircleRegion(-2000.0, 0.0, 800.0);
    StructureStyle style;
    style.grid_color = LayerRgba{0.25f, 0.5f, 0.75f, 1.0f};
    custom.style = style;
    addRegion(&spec, custom);
    addRegion(&spec, makeCircleRegion(0.0, 0.0, 800.0));
    Region all_default = makeCircleRegion(2000.0, 0.0, 800.0);
    all_default.style = StructureStyle{};
    addRegion(&spec, all_default);

    ManifestSpec const p = parseManifest(serializeManifest(spec));
    ASSERT_EQ(p.regions.size(), 3u);
    ASSERT_TRUE(p.regions[0].style.has_value());
    EXPECT_EQ(*p.regions[0].style, style);
    EXPECT_FALSE(p.regions[1].style.has_value());
    ASSERT_TRUE(p.regions[2].style.has_value());
    EXPECT_EQ(*p.regions[2].style, StructureStyle{});
}

TEST(MapCompileRegionStyle, UnstyledRegionSerializesNoColourKey) {
    ManifestSpec spec = flatSlabSpec();
    addRegion(&spec, makeCircleRegion(0.0, 0.0, 800.0));
    std::string const json = serializeManifest(spec);
    for (char const* key : {"\"fill_color\"", "\"grid_color\"", "\"outline_color\""}) {
        EXPECT_EQ(json.find(key), std::string::npos) << key;
    }
}

TEST(MapCompileRegionStyle, ExportMapRoundTripsRegionStyle) {
    ManifestSpec spec = flatSlabSpec();
    Region styled = makeCircleRegion(-2000.0, 0.0, 800.0);
    StructureStyle style;
    style.fill_color = LayerRgba{0.25f, 0.5f, 0.75f, 1.0f};
    style.outline_color = LayerRgba{1.0f, 0.0f, 0.0f, 1.0f};
    styled.style = style;
    addRegion(&spec, styled);
    addRegion(&spec, makeCircleRegion(2000.0, 0.0, 800.0));
    Region all_default = makeCircleRegion(0.0, 3000.0, 800.0);
    all_default.style = StructureStyle{};
    addRegion(&spec, all_default);
    GameMap const src = bakeMap(spec, flatSlabImages());

    std::string const dir = tempDir() + "/exp_region_style";
    exportMap(src, dir, "rs");
    GameMap const re = compileMap(dir + "/rs.json");

    ASSERT_EQ(re.regions.size(), src.regions.size());
    for (std::size_t i = 0; i < src.regions.size(); ++i) {
        ASSERT_EQ(re.regions[i].style.has_value(), src.regions[i].style.has_value()) << i;
        if (src.regions[i].style.has_value()) {
            EXPECT_EQ(*re.regions[i].style, *src.regions[i].style) << i;
        }
    }
}

// --- signs -------------------------------------------------------------------

constexpr char const* k_sign_manifest_head = R"json(
    { "cell_size_mm": 4000,
      "layers": [ { "heightmap": "l.png", "z_zero_mm": 0, "z_step_mm": 1 } ],
      "signs": [ )json";

std::string signManifest(std::string const& entries) {
    return std::string(k_sign_manifest_head) + entries + " ] }";
}

std::string weaponToken(weapon::WeaponType w) { return std::string(weapon::name(w)); }
std::string suitToken(suit::SuitType s) { return std::string(suit::name(s)); }

// Expects `fn` to throw a std::runtime_error whose message contains `expected`.
template <typename Fn>
void expectThrowContaining(Fn&& fn, std::string const& expected) {
    try {
        fn();
        ADD_FAILURE() << "no throw; expected \"" << expected << "\"";
    } catch (std::runtime_error const& e) {
        EXPECT_NE(std::string(e.what()).find(expected), std::string::npos) << e.what();
    }
}

void expectParseFails(std::string const& entries, std::string const& reason) {
    expectThrowContaining([&] { (void)parseManifest(signManifest(entries)); },
                          "manifest.signs[0]: " + reason);
}

MapSign textSignAt(double x_mm, double y_mm, std::optional<double> yaw_rad = std::nullopt) {
    MapSign s;
    s.content = SignContent{.source = SignSource::k_text, .text = "HI"};
    s.x_mm = x_mm;
    s.y_mm = y_mm;
    s.z_mm = 3000.0;
    s.height_mm = 1000.0;
    s.yaw_rad = yaw_rad;
    return s;
}

// A 5x5 flat 4 m-cell map (16 m square) holding `signs`.
GameMap bakeWithSigns(std::vector<MapSign> signs, MirrorMode mirror = MirrorMode::k_none) {
    ManifestSpec spec = specWithLayers(4000.0, {{0.0, 1.0}});
    spec.mirror = mirror;
    spec.signs = std::move(signs);
    return bakeMap(spec, {makeImage(5, 5, std::vector<std::uint16_t>(25, 0))});
}

void expectBakeFails(MapSign const& sign, std::string const& reason) {
    expectThrowContaining([&] { (void)bakeWithSigns({sign}); }, "manifest.signs[0]: " + reason);
}

TEST(MapCompileSigns, ParsesTextWeaponAndSuitSigns) {
    std::string const entries =
        R"({ "text": "HELLO\nWORLD", "position_mm": [1, 2, 3], "height_mm": 500 },)"
        R"({ "weapon": ")" +
        weaponToken(weapon::WeaponType::k_pistol) +
        R"(", "show": "stats", "position_mm": [4, 5, 6], "height_mm": 700, "yaw_deg": 90,)"
        R"( "color": [0.5, 0.25, 1, 0.75], "max_distance_mm": 30000 },)"
        R"({ "weapon": ")" +
        weaponToken(weapon::WeaponType::k_pistol) +
        R"(", "show": "name", "position_mm": [0, 0, 0], "height_mm": 1 },)"
        R"({ "suit": ")" +
        suitToken(suit::SuitType::k_heavy) +
        R"(", "show": "name", "position_mm": [0, 0, 0], "height_mm": 1 },)"
        R"({ "suit": ")" +
        suitToken(suit::SuitType::k_medium) +
        R"(", "show": "stats", "position_mm": [0, 0, 0], "height_mm": 1 })";
    ManifestSpec const spec = parseManifest(signManifest(entries));
    ASSERT_EQ(spec.signs.size(), 5u);

    MapSign const& text = spec.signs[0];
    EXPECT_EQ(text.content.source, SignSource::k_text);
    EXPECT_EQ(text.content.text, "HELLO\nWORLD");
    EXPECT_DOUBLE_EQ(text.x_mm, 1.0);
    EXPECT_DOUBLE_EQ(text.y_mm, 2.0);
    EXPECT_DOUBLE_EQ(text.z_mm, 3.0);
    EXPECT_DOUBLE_EQ(text.height_mm, 500.0);
    EXPECT_FALSE(text.yaw_rad.has_value());
    EXPECT_EQ(text.color, (LayerRgba{.r = 1.0F, .g = 1.0F, .b = 1.0F, .a = 1.0F}));
    EXPECT_DOUBLE_EQ(text.max_distance_mm, 0.0);

    MapSign const& stats = spec.signs[1];
    EXPECT_EQ(stats.content.source, SignSource::k_weapon_stats);
    EXPECT_EQ(stats.content.weapon, weapon::WeaponType::k_pistol);
    ASSERT_TRUE(stats.yaw_rad.has_value());
    EXPECT_NEAR(*stats.yaw_rad, k_pi / 2.0, 1e-12);
    EXPECT_EQ(stats.color, (LayerRgba{.r = 0.5F, .g = 0.25F, .b = 1.0F, .a = 0.75F}));
    EXPECT_DOUBLE_EQ(stats.max_distance_mm, 30000.0);

    EXPECT_EQ(spec.signs[2].content.source, SignSource::k_weapon_name);
    EXPECT_EQ(spec.signs[3].content.source, SignSource::k_suit_name);
    EXPECT_EQ(spec.signs[3].content.suit, suit::SuitType::k_heavy);
    EXPECT_EQ(spec.signs[4].content.source, SignSource::k_suit_stats);
    EXPECT_EQ(spec.signs[4].content.suit, suit::SuitType::k_medium);
}

TEST(MapCompileSigns, AbsentSignsLeaveNone) {
    constexpr char const* k_text = R"json(
    { "cell_size_mm": 4000,
      "layers": [ { "heightmap": "l.png", "z_zero_mm": 0, "z_step_mm": 1 } ] })json";
    EXPECT_TRUE(parseManifest(k_text).signs.empty());
}

TEST(MapCompileSigns, ParseRejectsNonArraySigns) {
    constexpr char const* k_text = R"json(
    { "cell_size_mm": 4000,
      "layers": [ { "heightmap": "l.png", "z_zero_mm": 0, "z_step_mm": 1 } ],
      "signs": { "text": "A" } })json";
    expectThrowContaining([&] { (void)parseManifest(k_text); }, "manifest.signs must be an array");
}

TEST(MapCompileSigns, ParseRejectsNoContentKey) {
    expectParseFails(R"({ "position_mm": [0, 0, 0], "height_mm": 1 })",
                     "needs exactly one of text, weapon, suit");
}

TEST(MapCompileSigns, ParseRejectsTwoContentKeys) {
    expectParseFails(R"({ "text": "A", "suit": ")" + suitToken(suit::SuitType::k_light) +
                         R"(", "show": "name", "position_mm": [0, 0, 0], "height_mm": 1 })",
                     "needs exactly one of text, weapon, suit");
}

TEST(MapCompileSigns, ParseRejectsEmptyText) {
    expectParseFails(R"({ "text": "", "position_mm": [0, 0, 0], "height_mm": 1 })",
                     "text is empty");
}

TEST(MapCompileSigns, ParseRejectsNonPrintableText) {
    expectParseFails(R"({ "text": "A\tB", "position_mm": [0, 0, 0], "height_mm": 1 })",
                     "text holds a character outside printable ASCII");
    expectParseFails(R"({ "text": "café", "position_mm": [0, 0, 0], "height_mm": 1 })",
                     "text holds a character outside printable ASCII");
}

TEST(MapCompileSigns, ParseRejectsUnknownWeapon) {
    expectParseFails(
        R"({ "weapon": "blaster9000", "show": "name", "position_mm": [0, 0, 0], "height_mm": 1 })",
        "unknown weapon \"blaster9000\"");
}

TEST(MapCompileSigns, ParseRejectsWeaponNone) {
    expectParseFails(
        R"({ "weapon": "none", "show": "name", "position_mm": [0, 0, 0], "height_mm": 1 })",
        "unknown weapon \"none\"");
}

TEST(MapCompileSigns, ParseRejectsUnknownSuit) {
    expectParseFails(
        R"({ "suit": "titan", "show": "stats", "position_mm": [0, 0, 0], "height_mm": 1 })",
        "unknown suit \"titan\"");
}

TEST(MapCompileSigns, ParseRejectsMissingOrBadShow) {
    std::string const weapon = weaponToken(weapon::WeaponType::k_pistol);
    expectParseFails(
        R"({ "weapon": ")" + weapon + R"(", "position_mm": [0, 0, 0], "height_mm": 1 })",
        "show must be name or stats");
    expectParseFails(R"({ "weapon": ")" + weapon +
                         R"(", "show": "both", "position_mm": [0, 0, 0], "height_mm": 1 })",
                     "show must be name or stats");
}

TEST(MapCompileSigns, ParseRejectsUnknownField) {
    expectParseFails(R"({ "text": "A", "position_mm": [0, 0, 0], "height_mm": 1, "glow": 1 })",
                     "unknown field \"glow\"");
}

TEST(MapCompileSigns, ParseRejectsShowOnATextSign) {
    expectParseFails(R"({ "text": "A", "show": "name", "position_mm": [0, 0, 0], "height_mm": 1 })",
                     "unknown field \"show\"");
}

TEST(MapCompileSigns, ParseRejectsMissingPositionOrHeight) {
    EXPECT_THROW((void)parseManifest(signManifest(R"({ "text": "A", "height_mm": 1 })")),
                 std::runtime_error);
    EXPECT_THROW((void)parseManifest(signManifest(R"({ "text": "A", "position_mm": [0, 0, 0] })")),
                 std::runtime_error);
}

TEST(MapCompileSigns, ParseFailureNamesTheEntryIndex) {
    expectThrowContaining(
        [] {
            (void)parseManifest(
                signManifest(R"({ "text": "A", "position_mm": [0, 0, 0], "height_mm": 1 },)"
                             R"({ "text": "", "position_mm": [0, 0, 0], "height_mm": 1 })"));
        },
        "manifest.signs[1]: text is empty");
}

TEST(MapCompileSigns, BakeKeepsValidSignsInOrder) {
    MapSign text = textSignAt(1000.0, -2000.0);
    MapSign weapon_sign = textSignAt(0.0, 0.0, 0.5);
    weapon_sign.content = SignContent{.source = SignSource::k_weapon_name,
                                      .weapon = weapon::WeaponType::k_shuriken_launcher_s};
    MapSign suit_sign = textSignAt(-3000.0, 4000.0);
    suit_sign.content =
        SignContent{.source = SignSource::k_suit_stats, .suit = suit::SuitType::k_light};
    std::vector<MapSign> const signs = {text, weapon_sign, suit_sign};
    EXPECT_EQ(bakeWithSigns(signs).signs, signs);
}

TEST(MapCompileSigns, BakeNeverMirrorExpandsSigns) {
    std::vector<MapSign> const signs = {textSignAt(1000.0, 0.0)};
    EXPECT_EQ(bakeWithSigns(signs, MirrorMode::k_e).signs.size(), 1u);
}

TEST(MapCompileSigns, BakeRejectsEmptyText) {
    MapSign s = textSignAt(0.0, 0.0);
    s.content.text.clear();
    expectBakeFails(s, "text is empty");
}

TEST(MapCompileSigns, BakeRejectsNonPrintableText) {
    MapSign s = textSignAt(0.0, 0.0);
    s.content.text = "A\x01";
    expectBakeFails(s, "text holds a character outside printable ASCII");
}

TEST(MapCompileSigns, BakeAcceptsNewlineInText) {
    MapSign s = textSignAt(0.0, 0.0);
    s.content.text = "A\nB";
    EXPECT_EQ(bakeWithSigns({s}).signs.size(), 1u);
}

TEST(MapCompileSigns, BakeRejectsWeaponNone) {
    MapSign s = textSignAt(0.0, 0.0);
    s.content =
        SignContent{.source = SignSource::k_weapon_stats, .weapon = weapon::WeaponType::k_none};
    expectBakeFails(s, "unknown weapon");
}

TEST(MapCompileSigns, BakeRejectsWeaponOutOfRange) {
    MapSign s = textSignAt(0.0, 0.0);
    s.content = SignContent{.source = SignSource::k_weapon_name,
                            .weapon = static_cast<weapon::WeaponType>(250)};
    expectBakeFails(s, "unknown weapon");
}

TEST(MapCompileSigns, BakeRejectsSuitOutOfRange) {
    MapSign s = textSignAt(0.0, 0.0);
    s.content = SignContent{.source = SignSource::k_suit_name, .suit = suit::SuitType::k_count};
    expectBakeFails(s, "unknown suit");
}

TEST(MapCompileSigns, BakeRejectsNonPositiveHeight) {
    MapSign s = textSignAt(0.0, 0.0);
    s.height_mm = 0.0;
    expectBakeFails(s, "height_mm must be > 0");
    s.height_mm = -1.0;
    expectBakeFails(s, "height_mm must be > 0");
}

TEST(MapCompileSigns, BakeRejectsNegativeMaxDistance) {
    MapSign s = textSignAt(0.0, 0.0);
    s.max_distance_mm = -1.0;
    expectBakeFails(s, "max_distance_mm must be >= 0");
}

TEST(MapCompileSigns, BakeRejectsPositionOutsideTheMap) {
    expectBakeFails(textSignAt(20000.0, 0.0), "position outside the map");
    expectBakeFails(textSignAt(0.0, -20000.0), "position outside the map");
}

TEST(MapCompileSigns, BakeIgnoresTheUnreadContentFields) {
    // A suit sign with empty text and weapon k_none bakes: text and weapon are unread for it.
    MapSign s = textSignAt(0.0, 0.0);
    s.content = SignContent{.source = SignSource::k_suit_name,
                            .text = "",
                            .weapon = weapon::WeaponType::k_none,
                            .suit = suit::SuitType::k_medium};
    EXPECT_EQ(bakeWithSigns({s}).signs.size(), 1u);
}

// A sign transforms like an objective: x, y by the point rule, z untouched.
TEST(MapCompileSigns, OrientationMovesSignsLikeObjectives) {
    for (bool const flip : {false, true}) {
        for (int turns = 0; turns < 4; ++turns) {
            GameMap map = minimalMapWithLayer();
            map.objectives.push_back(
                MapObjective{ObjectiveKind::k_flag_stand, 1, 1500.0, -2500.0, 700.0});
            map.signs.push_back(textSignAt(1500.0, -2500.0));
            map.signs.back().z_mm = 700.0;
            GameMap const r = transformMapOrientation(std::move(map), flip, turns);
            ASSERT_EQ(r.signs.size(), 1u);
            EXPECT_DOUBLE_EQ(r.signs[0].x_mm, r.objectives[0].x_mm) << flip << " " << turns;
            EXPECT_DOUBLE_EQ(r.signs[0].y_mm, r.objectives[0].y_mm) << flip << " " << turns;
            EXPECT_DOUBLE_EQ(r.signs[0].z_mm, 700.0);
            EXPECT_FALSE(r.signs[0].yaw_rad.has_value());
        }
    }
}

double wrappedAngle(double a) { return std::remainder(a, 2.0 * k_pi); }

TEST(MapCompileSigns, OrientationTurnsAndFlipsTheYaw) {
    double const yaw = 0.3;
    for (bool const flip : {false, true}) {
        for (int turns = 0; turns < 4; ++turns) {
            GameMap map = minimalMapWithLayer();
            map.signs.push_back(textSignAt(0.0, 0.0, yaw));
            GameMap const r = transformMapOrientation(std::move(map), flip, turns);
            ASSERT_TRUE(r.signs.at(0).yaw_rad.has_value());
            double const expected = wrappedAngle((flip ? k_pi - yaw : yaw) + turns * (k_pi / 2.0));
            EXPECT_NEAR(wrappedAngle(*r.signs[0].yaw_rad - expected), 0.0, 1e-12)
                << flip << " " << turns;
            EXPECT_GE(*r.signs[0].yaw_rad, -k_pi);
            EXPECT_LE(*r.signs[0].yaw_rad, k_pi);
        }
    }
}

TEST(MapCompileSigns, BakeAppliesOrientationToSigns) {
    ManifestSpec spec = specWithLayers(4000.0, {{0.0, 1.0}});
    spec.rotate_quarter_turns = 1;
    spec.objectives.push_back(MapObjective{ObjectiveKind::k_flag_stand, 1, 1000.0, 2000.0, 0.0});
    spec.objective_placements.push_back(ObjectivePlacement{});
    spec.signs.push_back(textSignAt(1000.0, 2000.0, 0.0));
    GameMap const map = bakeMap(spec, {makeImage(5, 5, std::vector<std::uint16_t>(25, 0))});
    ASSERT_EQ(map.signs.size(), 1u);
    ASSERT_EQ(map.objectives.size(), 1u);
    EXPECT_NEAR(map.signs[0].x_mm, map.objectives[0].x_mm, 1e-6);
    EXPECT_NEAR(map.signs[0].y_mm, map.objectives[0].y_mm, 1e-6);
    ASSERT_TRUE(map.signs[0].yaw_rad.has_value());
    EXPECT_NEAR(*map.signs[0].yaw_rad, k_pi / 2.0, 1e-12);
}

TEST(MapCompileSigns, ExportRebakesToTheSameSigns) {
    MapSign text = textSignAt(1000.0, -2000.0);
    text.content.text = "LINE ONE\nLINE 2";
    text.color = LayerRgba{.r = 0.2F, .g = 0.4F, .b = 0.6F, .a = 0.8F};
    text.max_distance_mm = 25000.0;
    MapSign weapon_sign = textSignAt(0.0, 3000.0, 1.0);
    weapon_sign.content =
        SignContent{.source = SignSource::k_weapon_stats, .weapon = weapon::WeaponType::k_pistol};
    MapSign weapon_name = textSignAt(500.0, 500.0, -2.0);
    weapon_name.content =
        SignContent{.source = SignSource::k_weapon_name, .weapon = weapon::WeaponType::k_mortar};
    MapSign suit_name = textSignAt(-4000.0, 0.0);
    suit_name.content =
        SignContent{.source = SignSource::k_suit_name, .suit = suit::SuitType::k_heavy};
    MapSign suit_stats = textSignAt(-1000.0, -1000.0);
    suit_stats.content =
        SignContent{.source = SignSource::k_suit_stats, .suit = suit::SuitType::k_medium};
    GameMap const src = bakeWithSigns({text, weapon_sign, weapon_name, suit_name, suit_stats});

    std::string const dir = tempDir() + "/exp_signs";
    exportMap(src, dir, "sg");
    GameMap const re = compileMap(dir + "/sg.json");

    ASSERT_EQ(re.signs.size(), src.signs.size());
    for (std::size_t i = 0; i < src.signs.size(); ++i) {
        MapSign a = src.signs[i];
        MapSign b = re.signs[i];
        ASSERT_EQ(a.yaw_rad.has_value(), b.yaw_rad.has_value()) << i;
        if (a.yaw_rad.has_value()) {
            EXPECT_NEAR(*a.yaw_rad, *b.yaw_rad, 1e-9) << i;
            a.yaw_rad.reset();
            b.yaw_rad.reset();
        }
        EXPECT_EQ(a, b) << i;
    }
}

// --- sign prefix ---------------------------------------------------------------

std::string namedWithPrefix(std::string const& content, std::string const& show,
                            std::string const& prefix_json) {
    return "{ " + content + R"(, "show": ")" + show + R"(", "prefix": )" + prefix_json +
           R"(, "position_mm": [0, 0, 0], "height_mm": 1 })";
}

std::string pistolKey() {
    return R"("weapon": ")" + weaponToken(weapon::WeaponType::k_pistol) + "\"";
}

TEST(MapCompileSigns, AWeaponNameSignPrefixParsesIntoText) {
    ManifestSpec const spec =
        parseManifest(signManifest(namedWithPrefix(pistolKey(), "name", R"("UTILITY ARM:")")));
    ASSERT_EQ(spec.signs.size(), 1u);
    EXPECT_EQ(spec.signs[0].content.source, SignSource::k_weapon_name);
    EXPECT_EQ(spec.signs[0].content.weapon, weapon::WeaponType::k_pistol);
    EXPECT_EQ(spec.signs[0].content.text, "UTILITY ARM:");
}

TEST(MapCompileSigns, ASuitNameSignPrefixParsesIntoText) {
    std::string const suit = R"("suit": ")" + suitToken(suit::SuitType::k_medium) + "\"";
    ManifestSpec const spec =
        parseManifest(signManifest(namedWithPrefix(suit, "name", R"("ARMOUR")")));
    ASSERT_EQ(spec.signs.size(), 1u);
    EXPECT_EQ(spec.signs[0].content.source, SignSource::k_suit_name);
    EXPECT_EQ(spec.signs[0].content.text, "ARMOUR");
}

TEST(MapCompileSigns, ParseRejectsAPrefixOnAStatsSign) {
    expectParseFails(namedWithPrefix(pistolKey(), "stats", R"("X")"), "prefix needs show name");
}

TEST(MapCompileSigns, ParseRejectsAPrefixOnATextSign) {
    expectParseFails(R"({ "text": "A", "prefix": "X", "position_mm": [0, 0, 0], "height_mm": 1 })",
                     "unknown field \"prefix\"");
}

TEST(MapCompileSigns, ParseRejectsAnEmptyPrefix) {
    expectParseFails(namedWithPrefix(pistolKey(), "name", R"("")"), "prefix is empty");
}

TEST(MapCompileSigns, ParseRejectsAPrefixWithANewlineOrANonAsciiByte) {
    expectParseFails(namedWithPrefix(pistolKey(), "name", R"("A\nB")"),
                     "prefix holds a character outside printable ASCII");
    expectParseFails(namedWithPrefix(pistolKey(), "name", R"("café")"),
                     "prefix holds a character outside printable ASCII");
    expectParseFails(namedWithPrefix(pistolKey(), "name", R"("A\u007fB")"),
                     "prefix holds a character outside printable ASCII");
}

TEST(MapCompileSigns, APrefixOfTheWrapWidthParsesAndOneMoreIsRejected) {
    std::string const fits(k_sign_wrap_columns, 'A');
    ManifestSpec const spec =
        parseManifest(signManifest(namedWithPrefix(pistolKey(), "name", "\"" + fits + "\"")));
    ASSERT_EQ(spec.signs.size(), 1u);
    EXPECT_EQ(spec.signs[0].content.text, fits);
    expectParseFails(
        namedWithPrefix(pistolKey(), "name", "\"" + fits + "A\""),
        "prefix is longer than " + std::to_string(k_sign_wrap_columns) + " characters");
}

MapSign weaponNameSign(std::string prefix) {
    MapSign s = textSignAt(0.0, 0.0);
    s.content = SignContent{.source = SignSource::k_weapon_name,
                            .text = std::move(prefix),
                            .weapon = weapon::WeaponType::k_pistol};
    return s;
}

TEST(MapCompileSigns, BakeKeepsAValidNameSignPrefix) {
    std::vector<MapSign> const signs = {weaponNameSign("UTILITY ARM:")};
    EXPECT_EQ(bakeWithSigns(signs).signs, signs);
}

TEST(MapCompileSigns, BakeRejectsANameSignPrefixBreakingThePrefixRules) {
    expectBakeFails(weaponNameSign("A\nB"), "prefix holds a character outside printable ASCII");
    expectBakeFails(weaponNameSign("A\x01"), "prefix holds a character outside printable ASCII");
    expectBakeFails(weaponNameSign(std::string(k_sign_wrap_columns + 1, 'A')),
                    "prefix is longer than");
}

TEST(MapCompileSigns, BakeRejectsAStatsSignCarryingText) {
    MapSign s = weaponNameSign("X");
    s.content.source = SignSource::k_weapon_stats;
    expectBakeFails(s, "stats sign carries text");
    s.content = SignContent{
        .source = SignSource::k_suit_stats, .text = "X", .suit = suit::SuitType::k_light};
    expectBakeFails(s, "stats sign carries text");
}

std::string readFile(std::string const& path) {
    std::ifstream in(path);
    std::stringstream ss;
    ss << in.rdbuf();
    return ss.str();
}

TEST(MapCompileSigns, ExportWritesAPrefixOnlyForAPrefixedNameSignAndRebakesIt) {
    MapSign plain = weaponNameSign("");
    MapSign arm = weaponNameSign("UTILITY ARM:");
    arm.x_mm = 2000.0;
    MapSign suit_name = textSignAt(-2000.0, 0.0);
    suit_name.content = SignContent{
        .source = SignSource::k_suit_name, .text = "ARMOUR", .suit = suit::SuitType::k_heavy};
    GameMap const src = bakeWithSigns({plain, arm, suit_name});

    std::string const dir = tempDir() + "/exp_sign_prefix";
    exportMap(src, dir, "sp");
    std::string const json = readFile(dir + "/sp.json");
    std::size_t count = 0;
    for (std::size_t at = json.find("\"prefix\""); at != std::string::npos;
         at = json.find("\"prefix\"", at + 1)) {
        ++count;
    }
    EXPECT_EQ(count, 2u) << json;

    GameMap const re = compileMap(dir + "/sp.json");
    EXPECT_EQ(re.signs, src.signs);
}

TEST(MapCompileSigns, SerializeWritesNoPrefixForAnUnprefixedSign) {
    ManifestSpec spec = parseManifest(
        signManifest(R"({ "weapon": ")" + weaponToken(weapon::WeaponType::k_pistol) +
                     R"(", "show": "name", "position_mm": [0, 0, 0], "height_mm": 1 })"));
    std::string const json = serializeManifest(spec);
    EXPECT_EQ(json.find("\"prefix\""), std::string::npos) << json;
    spec.signs[0].content.text = "UTILITY ARM:";
    ManifestSpec const back = parseManifest(serializeManifest(spec));
    ASSERT_EQ(back.signs.size(), 1u);
    EXPECT_EQ(back.signs[0].content, spec.signs[0].content);
}

// Every flip and quarter turn keeps each layer's pair_bounded on the same layer index.
TEST(MapCompileOrientation, EveryFlipAndQuarterTurnKeepsEachLayersPairBounded) {
    GameMap map = threeByTwoMap();
    MapLayer const base = map.layers[0];
    map.layers.clear();
    std::vector<bool> const flags = {false, true, false, true, true};
    for (bool const flag : flags) {
        MapLayer layer = base;
        layer.pair_bounded = flag;
        map.layers.push_back(layer);
    }
    buildRegionIndex(&map);
    for (bool const flip : {false, true}) {
        for (int turns = 0; turns < 4; ++turns) {
            GameMap const result = transformMapOrientation(map, flip, turns);
            ASSERT_EQ(result.layers.size(), flags.size());
            for (std::size_t i = 0; i < flags.size(); ++i) {
                EXPECT_EQ(result.layers[i].pair_bounded, flags[i])
                    << "flip " << flip << " turns " << turns << " layer " << i;
            }
        }
    }
}

// The documented grid rule applied by hand: a flip (new[iy][ix] = old[iy][w-1-ix], nx -> -nx),
// then each turn (new[iy'][ix'] = old[h-1-ix'][iy'] on a w x h layer, (nx, ny) -> (-ny, nx)).
MapLayer orientedByTheIndexRule(MapLayer layer, bool flip, int turns) {
    auto at = [](MapLayer const& l, std::uint32_t ix, std::uint32_t iy) {
        return static_cast<std::size_t>(iy) * l.grid_width + ix;
    };
    if (flip) {
        MapLayer out = layer;
        for (std::uint32_t iy = 0; iy < layer.grid_height; ++iy) {
            for (std::uint32_t ix = 0; ix < layer.grid_width; ++ix) {
                std::size_t const to = at(out, ix, iy);
                std::size_t const from = at(layer, layer.grid_width - 1 - ix, iy);
                out.heights_m[to] = layer.heights_m[from];
                out.normals_xyz_m[to * 3 + 0] = -layer.normals_xyz_m[from * 3 + 0];
                out.normals_xyz_m[to * 3 + 1] = layer.normals_xyz_m[from * 3 + 1];
                out.normals_xyz_m[to * 3 + 2] = layer.normals_xyz_m[from * 3 + 2];
            }
        }
        layer = out;
    }
    for (int t = 0; t < turns; ++t) {
        MapLayer out = layer;
        out.grid_width = layer.grid_height;
        out.grid_height = layer.grid_width;
        for (std::uint32_t iy = 0; iy < out.grid_height; ++iy) {
            for (std::uint32_t ix = 0; ix < out.grid_width; ++ix) {
                std::size_t const to = at(out, ix, iy);
                std::size_t const from = at(layer, iy, layer.grid_height - 1 - ix);
                out.heights_m[to] = layer.heights_m[from];
                out.normals_xyz_m[to * 3 + 0] = -layer.normals_xyz_m[from * 3 + 1];
                out.normals_xyz_m[to * 3 + 1] = layer.normals_xyz_m[from * 3 + 0];
                out.normals_xyz_m[to * 3 + 2] = layer.normals_xyz_m[from * 3 + 2];
            }
        }
        layer = out;
    }
    return layer;
}

// A three-layer map whose layers 1 and 2 are a bounded pair: under the flip and each quarter turn
// every layer's grid, heights and normals follow the index rule and pair_bounded stays put.
TEST(MapCompileOrientation, ThreeLayersWithABoundedPairFollowTheIndexRuleUnderEveryOrientation) {
    GameMap map = threeByTwoMap();
    MapLayer const base = map.layers[0];
    map.layers.clear();
    for (std::size_t l = 0; l < 3; ++l) {
        MapLayer layer = base;
        for (std::size_t i = 0; i < layer.heights_m.size(); ++i) {
            layer.heights_m[i] += 100.0f * static_cast<float>(l);
            layer.normals_xyz_m[i * 3 + 1] = 0.1f * static_cast<float>(l + i);  // off both axes
        }
        layer.pair_bounded = (l == 1);
        map.layers.push_back(layer);
    }
    buildRegionIndex(&map);
    for (bool const flip : {false, true}) {
        for (int turns = 0; turns < 4; ++turns) {
            SCOPED_TRACE(::testing::Message() << "flip " << flip << " turns " << turns);
            GameMap const result = transformMapOrientation(map, flip, turns);
            ASSERT_EQ(result.layers.size(), 3u);
            for (std::size_t l = 0; l < 3; ++l) {
                MapLayer const want = orientedByTheIndexRule(map.layers[l], flip, turns);
                MapLayer const& got = result.layers[l];
                EXPECT_EQ(got.grid_width, want.grid_width) << "layer " << l;
                EXPECT_EQ(got.grid_height, want.grid_height) << "layer " << l;
                ASSERT_EQ(got.heights_m.size(), want.heights_m.size());
                for (std::size_t i = 0; i < want.heights_m.size(); ++i) {
                    EXPECT_FLOAT_EQ(got.heights_m[i], want.heights_m[i]) << l << "/" << i;
                }
                ASSERT_EQ(got.normals_xyz_m.size(), want.normals_xyz_m.size());
                for (std::size_t i = 0; i < want.normals_xyz_m.size(); ++i) {
                    EXPECT_NEAR(got.normals_xyz_m[i], want.normals_xyz_m[i], 1e-6f)
                        << l << "/" << i;
                }
                EXPECT_EQ(got.pair_bounded, l == 1) << "layer " << l;
            }
        }
    }
}

// --- no kind mask in authoring -----------------------------------------------

// A manifest with `kind_mask: <value>` on layer `layer_with_mask` of two layers (-1: neither).
std::string twoLayerManifest(int layer_with_mask, std::string const& value) {
    std::string layers[2];
    for (int i = 0; i < 2; ++i) {
        layers[i] = "{ \"heightmap\": \"l" + std::to_string(i) +
                    ".png\", \"z_zero_mm\": 0, \"z_step_mm\": 1" +
                    (i == layer_with_mask ? ", \"kind_mask\": " + value : std::string()) + " }";
    }
    return "{ \"name\": \"km\", \"cell_size_mm\": 4000, \"layers\": [ " + layers[0] + ", " +
           layers[1] + " ] }";
}

void expectKindMaskRejected(int layer, std::string const& value) {
    try {
        (void)parseManifest(twoLayerManifest(layer, value));
        ADD_FAILURE() << "kind_mask " << value << " on layer " << layer << " parsed";
    } catch (std::runtime_error const& e) {
        EXPECT_NE(std::string(e.what()).find("layer.kind_mask: not supported"), std::string::npos)
            << e.what();
    }
}

TEST(MapCompileNoKindMask, ParseRejectsAKindMaskStringOnLayerZeroAndALaterLayer) {
    for (int layer : {0, 1}) expectKindMaskRejected(layer, "\"mask.png\"");
}

TEST(MapCompileNoKindMask, ParseRejectsAnEmptyKindMaskString) {
    for (int layer : {0, 1}) expectKindMaskRejected(layer, "\"\"");
}

TEST(MapCompileNoKindMask, ParseRejectsANonStringKindMask) {
    for (int layer : {0, 1}) {
        for (char const* value : {"7", "null", "false", "{}", "[]"}) {
            expectKindMaskRejected(layer, value);
        }
    }
}

TEST(MapCompileNoKindMask, ALayerWithoutKindMaskParses) {
    ManifestSpec const spec = parseManifest(twoLayerManifest(-1, ""));
    EXPECT_EQ(spec.layers.size(), 2u);
}

TEST(MapCompileNoKindMask, SerializeNeverWritesKindMask) {
    ManifestSpec one = specWithLayers(4000.0, {{0.0, 1.0}});
    ManifestSpec three = specWithLayers(4000.0, {{0.0, 1.0}, {500.0, 1.0}, {600.0, 1.0}});
    three.layers[1].bounded = true;
    three.mirror = MirrorMode::k_e;
    for (ManifestSpec const* spec : {&one, &three}) {
        std::string const json = serializeManifest(*spec);
        EXPECT_EQ(json.find("kind_mask"), std::string::npos) << json;
        EXPECT_NO_THROW((void)parseManifest(json));
    }
}

void expectEveryLayerFinite(GameMap const& map, std::size_t layer_count) {
    ASSERT_EQ(map.layers.size(), layer_count);
    for (std::size_t l = 0; l < map.layers.size(); ++l) {
        MapLayer const& layer = map.layers[l];
        ASSERT_EQ(layer.heights_m.size(),
                  static_cast<std::size_t>(layer.grid_width) * layer.grid_height);
        for (std::size_t i = 0; i < layer.heights_m.size(); ++i) {
            EXPECT_TRUE(std::isfinite(layer.heights_m[i])) << "layer " << l << " sample " << i;
        }
    }
}

TEST(MapCompileNoKindMask, BakedLayersHaveNoKindsAndFiniteHeights) {
    for (MirrorMode mirror : {MirrorMode::k_none, MirrorMode::k_e}) {
        ManifestSpec one = specWithLayers(4000.0, {{0.0, 1.0}});
        one.mirror = mirror;
        expectEveryLayerFinite(bakeMap(one, {makeImage(3, 3, {0, 10, 20, 30, 40, 50, 60, 70, 80})}),
                               1);

        ManifestSpec three = specWithLayers(4000.0, {{0.0, 1.0}, {0.0, 1.0}, {0.0, 1.0}});
        three.mirror = mirror;
        expectEveryLayerFinite(
            bakeMap(three, {makeImage(3, 3, std::vector<std::uint16_t>(9, 0)),
                            makeImage(3, 3, std::vector<std::uint16_t>(9, 500)),
                            makeImage(3, 3, std::vector<std::uint16_t>(9, 600))}),
            3);
    }
}

TEST(MapCompileQuantize, ALayerWithoutSamplesIsZeroOriginUnitStepAndEmpty) {
    QuantizedLayer const q = quantizeLayer(MapLayer{});
    EXPECT_EQ(q.z_zero_mm, 0.0);
    EXPECT_EQ(q.z_step_mm, 1.0);
    EXPECT_TRUE(q.image.samples.empty());
}

TEST(MapCompileNoKindMask, ExportOfThreeLayersWritesManifestAndThreeHeightmapsOnly) {
    std::uint32_t const w = 4, h = 3;
    std::vector<std::uint16_t> floor(w * h), ceiling(w * h), top(w * h);
    for (std::size_t i = 0; i < floor.size(); ++i) {
        floor[i] = static_cast<std::uint16_t>(100 + 37 * i);
        ceiling[i] = static_cast<std::uint16_t>(900 + 13 * i);
        top[i] = static_cast<std::uint16_t>(1500 + 7 * i);
    }
    ManifestSpec const spec =
        specWithLayers(4000.0, {{-1000.0, 3.0}, {-1000.0, 3.0}, {-1000.0, 3.0}});
    GameMap const src =
        bakeMap(spec, {makeImage(w, h, floor), makeImage(w, h, ceiling), makeImage(w, h, top)});

    std::string const dir = tempDir() + "/exp_three_layers";
    std::filesystem::remove_all(dir);
    exportMap(src, dir, "t");

    std::vector<std::string> names;
    for (auto const& entry : std::filesystem::directory_iterator(dir)) {
        names.push_back(entry.path().filename().string());
    }
    std::sort(names.begin(), names.end());
    EXPECT_EQ(names,
              (std::vector<std::string>{"t.json", "t_layer0.png", "t_layer1.png", "t_layer2.png"}));

    GameMap const re = compileMap(dir + "/t.json");
    ASSERT_EQ(re.layers.size(), 3u);
    for (std::size_t l = 0; l < 3; ++l) {
        double const step_mm = quantizeLayer(src.layers[l]).z_step_mm;
        ASSERT_EQ(re.layers[l].heights_m.size(), src.layers[l].heights_m.size());
        for (std::size_t i = 0; i < src.layers[l].heights_m.size(); ++i) {
            double const delta_mm = std::abs(static_cast<double>(re.layers[l].heights_m[i]) -
                                             static_cast<double>(src.layers[l].heights_m[i])) *
                                    1000.0;
            EXPECT_LE(delta_mm, step_mm + 1e-3) << "layer " << l << " sample " << i;
        }
    }
}

// Smoke: the shipped testbed and tutorial sources, compiled by map_compile (compileMap) at build
// time and loaded as the game loads them: every cell is a surface (an empty `kinds` and one
// all k_surface mean the same, MapLayer::kinds) and every height is finite.
TEST(MapCompileSmoke, ShippedSourcesCompileToAllSurfaceLayersWithFiniteHeights) {
    for (char const* path : {"maps/ubdev_testbed.ubdmap", "maps/ubd_tutorial.ubdmap"}) {
        GameMap const map = loadMap(path);
        SCOPED_TRACE(path);
        ASSERT_FALSE(map.layers.empty());
        for (std::size_t l = 0; l < map.layers.size(); ++l) {
            MapLayer const& layer = map.layers[l];
            EXPECT_TRUE(std::all_of(layer.heights_m.begin(), layer.heights_m.end(),
                                    [](float z) { return std::isfinite(z); }))
                << "layer " << l;
        }
    }
}

// --- layer height fade: fade_color + fade_heights_mm --------------------------

std::string fadeLayerManifest(std::string const& extra_keys) {
    return R"json({ "cell_size_mm": 1000,
      "layers": [ { "heightmap": "l.png", "z_zero_mm": 0, "z_step_mm": 1)json" +
           extra_keys + " } ] }";
}

void expectManifestError(std::string const& text, std::string const& message) {
    try {
        parseManifest(text);
        ADD_FAILURE() << "expected a rejection with '" << message << "' for " << text;
    } catch (std::runtime_error const& e) {
        EXPECT_NE(std::string(e.what()).find(message), std::string::npos) << e.what();
    }
}

constexpr char const* k_fade_range_error =
    "layer.fade_heights_mm: expected [start, full] with start < full";

TEST(MapCompileFade, BothKeysAbsentKeepTheDefaultFade) {
    ManifestSpec const spec = parseManifest(fadeLayerManifest(""));
    ASSERT_EQ(spec.layers.size(), 1u);
    LayerStyle const defaults{};
    EXPECT_EQ(spec.layers[0].style.fade_color, defaults.fade_color);
    EXPECT_FLOAT_EQ(spec.layers[0].style.fade_start_mm, defaults.fade_start_mm);
    EXPECT_FLOAT_EQ(spec.layers[0].style.fade_full_mm, defaults.fade_full_mm);
}

TEST(MapCompileFade, DefaultFadeAlphaIsZero) { EXPECT_EQ(LayerStyle{}.fade_color.a, 0.0f); }

TEST(MapCompileFade, BothKeysPresentStoreColourAndRangeAsGiven) {
    ManifestSpec const spec = parseManifest(fadeLayerManifest(
        R"(, "fade_color": [0.1, 0.2, 0.3, 0.4], "fade_heights_mm": [-2500, 12000])"));
    ASSERT_EQ(spec.layers.size(), 1u);
    LayerStyle const& s = spec.layers[0].style;
    EXPECT_EQ(s.fade_color, (LayerRgba{0.1f, 0.2f, 0.3f, 0.4f}));
    EXPECT_FLOAT_EQ(s.fade_start_mm, -2500.0f);
    EXPECT_FLOAT_EQ(s.fade_full_mm, 12000.0f);
}

TEST(MapCompileFade, FadeColorAloneFails) {
    expectManifestError(fadeLayerManifest(R"(, "fade_color": [0.1, 0.2, 0.3, 0.4])"),
                        "layer.fade_color: requires fade_heights_mm");
}

TEST(MapCompileFade, FadeHeightsAloneFails) {
    expectManifestError(fadeLayerManifest(R"(, "fade_heights_mm": [0, 1000])"),
                        "layer.fade_heights_mm: requires fade_color");
}

TEST(MapCompileFade, StartEqualToOrAboveFullFails) {
    for (char const* heights : {"[1000, 1000]", "[2000, 1000]"}) {
        expectManifestError(fadeLayerManifest(std::string(R"(, "fade_color": [1, 1, 1, 0.5], )") +
                                              R"("fade_heights_mm": )" + heights),
                            k_fade_range_error);
    }
}

TEST(MapCompileFade, HeightsOfWrongLengthOrNonNumberFail) {
    for (char const* heights : {"[]", "[1000]", "[0, 1000, 2000]", R"([0, "x"])", "[null, 1000]"}) {
        expectManifestError(fadeLayerManifest(std::string(R"(, "fade_color": [1, 1, 1, 0.5], )") +
                                              R"("fade_heights_mm": )" + heights),
                            k_fade_range_error);
    }
}

TEST(MapCompileFade, HeightsThatNarrowToTheSameFloatFail) {
    expectManifestError(fadeLayerManifest(R"(, "fade_color": [1, 1, 1, 0.5], )"
                                          R"("fade_heights_mm": [100000.001, 100000.002])"),
                        k_fade_range_error);
}

TEST(MapCompileFade, HeightsAboveTheFloatRangeFail) {
    for (char const* heights : {"[0, 1e39]", "[-1e39, 0]"}) {
        expectManifestError(fadeLayerManifest(std::string(R"(, "fade_color": [1, 1, 1, 0.5], )") +
                                              R"("fade_heights_mm": )" + heights),
                            k_fade_range_error);
    }
}

TEST(MapCompileFade, FadeColorComponentJustOutsideTheUnitRangeFails) {
    for (char const* color : {"[1.0001, 0.5, 0.5, 0.5]", "[0.5, 0.5, 0.5, -0.0001]"}) {
        expectManifestError(fadeLayerManifest(std::string(R"(, "fade_heights_mm": [0, 1000], )") +
                                              R"("fade_color": )" + color),
                            "layer.fade_color: expected [r, g, b, a] in [0, 1]");
    }
}

TEST(MapCompileFade, FadeColorAtTheUnitRangeEndsIsAccepted) {
    ManifestSpec const spec = parseManifest(
        fadeLayerManifest(R"(, "fade_color": [0, 1, 0, 1], "fade_heights_mm": [0, 1])"));
    ASSERT_EQ(spec.layers.size(), 1u);
    EXPECT_EQ(spec.layers[0].style.fade_color, (LayerRgba{0.0f, 1.0f, 0.0f, 1.0f}));
}

TEST(MapCompileFade, BakeSaveLoadKeepsTheWholeStyle) {
    ManifestSpec const spec = parseManifest(fadeLayerManifest(
        R"(, "fill_color": [0.2, 0.3, 0.4, 0.5], "fade_color": [0.6, 0.7, 0.8, 0.9],)"
        R"( "fade_heights_mm": [500, 40000])"));
    GameMap const baked = bakeMap(spec, {makeImage(2, 2, {0, 10, 20, 30})});
    ASSERT_EQ(baked.layers.size(), 1u);
    EXPECT_EQ(baked.layers[0].style, spec.layers[0].style);
    std::string const path = tempDir() + "/fade_round_trip.ubdmap";
    saveMap(baked, path);
    GameMap const loaded = loadMap(path);
    ASSERT_EQ(loaded.layers.size(), 1u);
    EXPECT_EQ(loaded.layers[0].style, spec.layers[0].style);
}

TEST(MapCompileFade, ExportWritesBothKeysForAFadeAndParsesBack) {
    ManifestSpec spec = specWithLayers(4000.0, {{0.0, 1.0}});
    spec.layers[0].style.fade_color = LayerRgba{0.25f, 0.5f, 0.75f, 0.6f};
    spec.layers[0].style.fade_start_mm = 1000.0f;
    spec.layers[0].style.fade_full_mm = 9000.0f;
    std::string const json = serializeManifest(spec);
    EXPECT_NE(json.find("\"fade_color\""), std::string::npos) << json;
    EXPECT_NE(json.find("\"fade_heights_mm\""), std::string::npos) << json;
    ManifestSpec const p = parseManifest(json);
    ASSERT_EQ(p.layers.size(), 1u);
    EXPECT_EQ(p.layers[0].style, spec.layers[0].style);
}

TEST(MapCompileFade, ExportOfADefaultStyleWritesNeitherKey) {
    ManifestSpec const spec = specWithLayers(4000.0, {{0.0, 1.0}});
    std::string const json = serializeManifest(spec);
    EXPECT_EQ(json.find("fade_color"), std::string::npos) << json;
    EXPECT_EQ(json.find("fade_heights_mm"), std::string::npos) << json;
}

// End to end through the path map_compile uses: parse, bake, save, load.
TEST(MapCompileSmoke, LayerZeroFadeSurvivesParseBakeSaveLoad) {
    std::string const text = R"json({ "cell_size_mm": 4000,
      "layers": [ { "heightmap": "a.png", "z_zero_mm": 0, "z_step_mm": 1,
                    "fade_color": [0.9, 0.95, 1.0, 0.7], "fade_heights_mm": [0, 20000] } ] })json";
    ManifestSpec const spec = parseManifest(text);
    GameMap const baked = bakeMap(spec, {makeImage(2, 2, {0, 0, 0, 0})});
    std::string const path = tempDir() + "/fade_smoke.ubdmap";
    saveMap(baked, path);
    GameMap const loaded = loadMap(path);
    ASSERT_EQ(loaded.layers.size(), 1u);
    LayerStyle const& s = loaded.layers[0].style;
    EXPECT_EQ(s.fade_color, (LayerRgba{0.9f, 0.95f, 1.0f, 0.7f}));
    EXPECT_FLOAT_EQ(s.fade_start_mm, 0.0f);
    EXPECT_FLOAT_EQ(s.fade_full_mm, 20000.0f);
}

}  // namespace
}  // namespace unbound
