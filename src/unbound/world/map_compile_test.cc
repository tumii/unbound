#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/world/game_mode.hpp"
#include "src/unbound/world/map_compile_lib.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/structure_primitive.hpp"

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

// --- bake: multi-layer hole masks --------------------------------------------

TEST(MapCompileBake, RejectsHoleMaskMismatch) {
    ManifestSpec const spec = specWithLayers(4000.0, {{0.0, 1.0}, {1000.0, 1.0}, {2000.0, 1.0}});
    std::vector<LayerImage> images = {
        makeImage(2, 2, {10, 10, 10, 10}),  // layer 0: fully defined
        makeImage(2, 2, {40, 50, 50, 50}),  // ceiling
        makeImage(2, 2, {40, 50, 50, 50}),  // ground
    };
    std::vector<std::vector<std::uint8_t>> const masks = {
        {},
        {1, 0, 0, 0},  // ceiling: hole at pixel 0
        {0, 0, 0, 0},  // ground: no hole at pixel 0 -> mismatch
    };
    EXPECT_THROW(bakeMap(spec, images, masks), std::runtime_error);
}

TEST(MapCompileBake, AcceptsMatchingHoleMasksAndHolesDecodeToNaN) {
    ManifestSpec const spec = specWithLayers(4000.0, {{0.0, 1.0}, {1000.0, 1.0}, {2000.0, 1.0}});
    std::vector<LayerImage> images = {
        makeImage(2, 2, {10, 10, 10, 10}),
        makeImage(2, 2, {40, 50, 50, 50}),
        makeImage(2, 2, {40, 60, 60, 60}),
    };
    std::vector<std::vector<std::uint8_t>> const masks = {
        {},
        {1, 0, 0, 0},  // hole at pixel 0
        {1, 0, 0, 0},  // identical hole at pixel 0
    };
    GameMap const map = bakeMap(spec, images, masks);
    ASSERT_EQ(map.layers.size(), 3u);
    EXPECT_TRUE(std::isnan(map.layers[1].heights_m[0]));
    EXPECT_TRUE(std::isnan(map.layers[2].heights_m[0]));
    EXPECT_TRUE(std::isfinite(map.layers[1].heights_m[1]));
    EXPECT_TRUE(std::isfinite(map.layers[0].heights_m[0]));  // layer 0 never a hole
}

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

// A hole has no face, so it cannot cross anything: a layer punched through where
// the one below rises past it still bakes.
TEST(MapCompileLayers, AHoleIsNeverACrossing) {
    ManifestSpec const spec = specWithLayers(4000.0, {{0.0, 1.0}, {0.0, 1.0}, {2000.0, 1.0}});
    std::vector<LayerImage> const images = {
        makeImage(2, 2, {900, 100, 100, 100}),
        makeImage(2, 2, {50, 200, 200, 200}),  // pixel 0 is a masked hole below
        makeImage(2, 2, {50, 500, 500, 500}),
    };
    std::vector<std::vector<std::uint8_t>> const masks = {{}, {1, 0, 0, 0}, {1, 0, 0, 0}};
    EXPECT_NO_THROW(bakeMap(spec, images, masks));
}

TEST(MapCompileBake, MultiExitCavePreservesAllHoles) {
    // A 3-layer cave with two separate exit shafts: identical hole masks in
    // the slab's ceiling/ground pair, with layer 0 (the floor) fully defined.
    std::uint32_t const w = 5;
    std::uint32_t const h = 5;
    std::vector<std::uint16_t> const floor(25, 100);
    std::vector<std::uint16_t> const ceiling(25, 500);
    std::vector<std::uint16_t> const top(25, 600);
    std::vector<std::uint8_t> mask(25, 0);
    for (std::size_t exit : {std::size_t{6}, std::size_t{18}}) mask[exit] = 1;

    ManifestSpec const spec = specWithLayers(4000.0, {{0.0, 1.0}, {0.0, 1.0}, {0.0, 1.0}});
    std::vector<std::vector<std::uint8_t>> const masks = {{}, mask, mask};
    GameMap const map = bakeMap(
        spec, {makeImage(w, h, floor), makeImage(w, h, ceiling), makeImage(w, h, top)}, masks);

    ASSERT_EQ(map.layers.size(), 3u);
    for (std::size_t i = 0; i < 25; ++i) {
        bool const is_exit = (i == 6 || i == 18);
        EXPECT_TRUE(std::isfinite(map.layers[0].heights_m[i]));  // floor never a hole
        EXPECT_EQ(std::isnan(map.layers[1].heights_m[i]), is_exit);
        EXPECT_EQ(std::isnan(map.layers[2].heights_m[i]), is_exit);
    }
}

// --- converging faces: closing a cavern with terrain ------------------------

// A cavern ceiling curving DOWN to meet the floor rather than ending at a
// vertical wall (a region's job now, see world/region.hpp -- the compiler has
// nothing to say about the vertical face itself). Nothing in the format
// relates layer 1 to layer 0, so the slab's own pairing rules are untouched:
// the holes still match and the touching column is an ordinary surface on
// every layer.
TEST(MapCompileConverging, CeilingDescendingOntoTheFloorStillSatisfiesEveryPairing) {
    std::vector<std::uint16_t> floor(25, 100);
    std::vector<std::uint16_t> top(25, 600);
    // Ceiling ramps 500 -> 100 across the columns, meeting the floor at the last.
    std::vector<std::uint16_t> ceiling(25, 0);
    std::uint16_t const ramp[5] = {500, 400, 300, 200, 100};
    for (std::size_t i = 0; i < 25; ++i) ceiling[i] = ramp[i % 5];
    ceiling[12] = 300;  // a real height under the mask, not a sentinel
    top[12] = 300;
    std::vector<std::uint8_t> mask(25, 0);
    mask[12] = 1;  // the shaft still punched through the slab

    ManifestSpec const spec = specWithLayers(4000.0, {{0.0, 1.0}, {0.0, 1.0}, {0.0, 1.0}});
    std::vector<std::vector<std::uint8_t>> const masks = {{}, mask, mask};
    GameMap const map = bakeMap(
        spec, {makeImage(5, 5, floor), makeImage(5, 5, ceiling), makeImage(5, 5, top)}, masks);

    ASSERT_EQ(map.layers.size(), 3u);
    for (std::size_t i = 0; i < 25; ++i) {
        bool const is_shaft = i == 12;
        EXPECT_EQ(map.layers[1].kinds[i] == CellKind::k_hole, is_shaft) << i;
        EXPECT_EQ(map.layers[2].kinds[i] == CellKind::k_hole, is_shaft) << i;
    }
    // The columns where the ceiling has landed on the floor: same height, both
    // ordinary up-facing surfaces, and the compiler has nothing to say about it.
    for (std::size_t i = 4; i < 25; i += 5) {
        EXPECT_FLOAT_EQ(map.layers[1].heights_m[i], map.layers[0].heights_m[i]) << i;
        EXPECT_GT(map.layers[1].normals_xyz_m[i * 3 + 2], 0.0f) << i;
    }
}

// Heights are total now: a ceiling authored all the way down to pixel 0 (and
// so to a decoded height of 0) is a plain surface, never a hole -- there is no
// sentinel left to trip.
TEST(MapCompileConverging, CeilingAtPixelZeroIsASurfaceNotAHole) {
    std::vector<std::uint16_t> const floor(25, 0);
    std::vector<std::uint16_t> ceiling(25, 500);
    std::vector<std::uint16_t> const top(25, 600);
    ceiling[7] = 0;  // "descend to meet the floor at z = 0"

    ManifestSpec const spec = specWithLayers(4000.0, {{0.0, 1.0}, {0.0, 1.0}, {0.0, 1.0}});
    GameMap const map =
        bakeMap(spec, {makeImage(5, 5, floor), makeImage(5, 5, ceiling), makeImage(5, 5, top)});
    EXPECT_EQ(map.layers[1].kinds[7], CellKind::k_surface);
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

// PLAN-classic-maps: T2 heights decode at z_step_mm 31.25 (U16/32 m), a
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

    testing::internal::CaptureStderr();
    bakeMap(spec, flatSlabImages());
    std::string const err = testing::internal::GetCapturedStderr();
    EXPECT_NE(err.find("redundant"), std::string::npos);
}

TEST(MapCompileRegionBake, NoWarningForVoidsInDifferentIntervals) {
    ManifestSpec spec = flatSlabSpec();
    addRegion(&spec,
              makeCircleRegion(0.0, 0.0, 3000.0, RegionSign::k_void, RegionExtent::k_layer_gap, 1));
    addRegion(&spec,
              makeCircleRegion(0.0, 0.0, 1000.0, RegionSign::k_void, RegionExtent::k_layer_gap, 0));

    testing::internal::CaptureStderr();
    bakeMap(spec, flatSlabImages());
    std::string const err = testing::internal::GetCapturedStderr();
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

    GameMap const map = bakeMap(spec, {makeImage(2, 2, {0, 0, 0, 0})}, {}, sky_img);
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
    EXPECT_THROW(bakeMap(spec, {makeImage(2, 2, {0, 0, 0, 0})}, {}, sky_img), std::runtime_error);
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

TEST(MapCompileExport, ExportCompileRoundTripsHoles) {
    std::vector<std::uint16_t> const floor(25, 100);
    std::vector<std::uint16_t> const ceiling(25, 500);
    std::vector<std::uint16_t> const top(25, 600);
    std::vector<std::uint8_t> mask(25, 0);
    for (std::size_t exit : {std::size_t{6}, std::size_t{18}}) mask[exit] = 1;

    ManifestSpec const spec = specWithLayers(4000.0, {{0.0, 1.0}, {0.0, 1.0}, {0.0, 1.0}});
    std::vector<std::vector<std::uint8_t>> const masks = {{}, mask, mask};
    GameMap const src = bakeMap(
        spec, {makeImage(5, 5, floor), makeImage(5, 5, ceiling), makeImage(5, 5, top)}, masks);

    std::string const dir = tempDir() + "/exp_holes";
    exportMap(src, dir, "w");
    GameMap const re = compileMap(dir + "/w.json");

    ASSERT_EQ(re.layers.size(), 3u);
    for (std::size_t li = 0; li < 3; ++li) {
        EXPECT_EQ(re.layers[li].kinds, src.layers[li].kinds) << "layer " << li;
    }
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

TEST(MapCompileZones, ManifestZonesAndObjectivesReachTheBakedMap) {
    ManifestSpec spec = flatSlabSpec();
    addZone(&spec, makeCircleZone(-5000.0, 0.0, 1500.0, 1));
    addZone(&spec, makeCircleZone(5000.0, 0.0, 1500.0, 2));
    spec.objectives.push_back(MapObjective{ObjectiveKind::k_flag_stand, 1, -5000.0, 0.0, 900.0});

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

// The full authoring loop: manifest -> bake -> .fpsmap -> load -> export ->
// recompile, with both new lists intact at every hop.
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
    spec.objectives.push_back(MapObjective{ObjectiveKind::k_flag_stand, 1, -5000.0, 0.0, 100.0});
    GameMap const src = bakeMap(spec, flatSlabImages());

    std::string const dir = tempDir() + "/exp_zones";
    std::string const binary = dir + "/z.fpsmap";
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

// maps/tools/ter_to_source.py's own build_manifest, run against a small
// synthetic Tribes 2 mission and checked into world/testdata/ -- PLAN-
// classic-maps.md's Test contract ("build_manifest ... JSON round-trips
// through parseManifest"). This is the one place the converter's manifest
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

}  // namespace
}  // namespace unbound
