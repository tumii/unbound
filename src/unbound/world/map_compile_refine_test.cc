/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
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

#include "src/unbound/world/map_compile_lib.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/region.hpp"
#include "src/unbound/world/terrain_refine.hpp"
#include "src/unbound/world/top_surface.hpp"
#include "src/unbound/world/volume_sample.hpp"
#include "unbound/common/units.hpp"
#include "unbound/structure/structure_primitive.hpp"

// The manifest key refine: parseManifest / serializeManifest, bakeMap on the refined grid
// (geometry, normals, mirror, placement against the refined surface, errors, several layers kept
// in contact and order) and exportMap.
namespace unbound {
namespace {

// --- fixtures ----------------------------------------------------------------

std::string manifestWith(std::string const& refine_json) {
    return R"({"cell_size_mm": 4000, "layers": [{"heightmap": "l.png", "z_zero_mm": 0,
               "z_step_mm": 1}])" +
           (refine_json.empty() ? std::string() : ", \"refine\": " + refine_json) + "}";
}

std::string errorOf(std::string const& text) {
    try {
        (void)parseManifest(text);
    } catch (std::runtime_error const& e) {
        return e.what();
    }
    return "";
}

ManifestSpec specWithLayers(std::size_t count, double cell_mm, int refine) {
    ManifestSpec spec;
    spec.cell_size_mm = cell_mm;
    spec.refine = refine;
    for (std::size_t i = 0; i < count; ++i) {
        LayerSource src;
        src.heightmap_path = "layer.png";
        src.z_zero_mm = 0.0;
        src.z_step_mm = 1.0;
        spec.layers.push_back(src);
    }
    spec.spawn_layer = 0;
    spec.overview_layer = static_cast<std::uint32_t>(count - 1);
    return spec;
}

// A bumpy 7 x 6 grid with a cliff, in mm (z_step 1).
LayerImage bumpyImage() {
    LayerImage image;
    image.width = 7;
    image.height = 6;
    for (std::uint32_t y = 0; y < image.height; ++y) {
        for (std::uint32_t x = 0; x < image.width; ++x) {
            auto const base = static_cast<std::uint16_t>(1000 + 400 * ((x * 7 + y * 3) % 5));
            image.samples.push_back(x >= 5 ? static_cast<std::uint16_t>(base + 20000) : base);
        }
    }
    return image;
}

LayerImage flatImage(std::uint32_t w, std::uint32_t h, std::uint16_t v) {
    LayerImage image;
    image.width = w;
    image.height = h;
    image.samples.assign(static_cast<std::size_t>(w) * h, v);
    return image;
}

GameMap bakeQuiet(ManifestSpec const& spec, std::vector<LayerImage> const& images) {
    std::ostringstream warnings;
    return bakeMap(spec, images, std::nullopt, warnings);
}

std::string bakeError(ManifestSpec const& spec, std::vector<LayerImage> const& images) {
    try {
        (void)bakeQuiet(spec, images);
    } catch (std::runtime_error const& e) {
        return e.what();
    }
    return "";
}

std::vector<double> metres(LayerImage const& image) {
    std::vector<double> out;
    for (std::uint16_t s : image.samples) out.push_back(s / 1000.0);
    return out;
}

// The authored heights in millimetres (z_zero 0, z_step 1), the units bakeMap refines in.
std::vector<double> millimetres(LayerImage const& image) {
    std::vector<double> out;
    for (std::uint16_t s : image.samples) out.push_back(static_cast<double>(s));
    return out;
}

double surfaceMm(GameMap const& map, double x_mm, double y_mm) {
    return topSurfaceHeight(map, x_mm * mm, y_mm * mm).numerical_value_in(mm);
}

std::string tempDir() {
    char const* d = std::getenv("TEST_TMPDIR");
    return std::string(d != nullptr ? d : ".");
}

// --- parseManifest / serializeManifest ---------------------------------------

TEST(MapCompileRefineParse, AbsentRefineIsOne) {
    EXPECT_EQ(parseManifest(manifestWith("")).refine, 1);
}

TEST(MapCompileRefineParse, ValidValuesSurviveSerializeAndParse) {
    for (int n : {1, 4, 16}) {
        ManifestSpec const spec = parseManifest(manifestWith(std::to_string(n)));
        EXPECT_EQ(spec.refine, n);
        EXPECT_EQ(parseManifest(serializeManifest(spec)).refine, n);
    }
}

TEST(MapCompileRefineParse, OutOfRangeOrNonIntegerIsRejected) {
    for (char const* bad : {"0", "17", "-1", "2.5", "\"4\"", "true"}) {
        EXPECT_NE(errorOf(manifestWith(bad)).find("manifest.refine must be an integer in [1, 16]"),
                  std::string::npos)
            << bad << ": " << errorOf(manifestWith(bad));
    }
}

TEST(MapCompileRefineParse, SerializeOmitsTheKeyAtOne) {
    ManifestSpec const spec = parseManifest(manifestWith("1"));
    EXPECT_EQ(serializeManifest(spec).find("\"refine\""), std::string::npos);
    ManifestSpec const four = parseManifest(manifestWith("4"));
    EXPECT_NE(serializeManifest(four).find("\"refine\""), std::string::npos);
}

// --- bakeMap -----------------------------------------------------------------

TEST(MapCompileRefineBake, RefineOneEqualsABakeWithoutTheKey) {
    ManifestSpec plain = specWithLayers(1, 4000.0, 1);
    ManifestSpec explicit_one = plain;
    explicit_one.refine = 1;
    GameMap const a = bakeQuiet(plain, {bumpyImage()});
    GameMap const b = bakeQuiet(parseManifest(manifestWith("1")), {bumpyImage()});
    GameMap const c = bakeQuiet(explicit_one, {bumpyImage()});
    for (GameMap const* m : {&b, &c}) {
        EXPECT_EQ(m->cell_size_m, a.cell_size_m);
        EXPECT_EQ(m->width_m, a.width_m);
        EXPECT_EQ(m->depth_m, a.depth_m);
        ASSERT_EQ(m->layers.size(), 1u);
        EXPECT_EQ(m->layers[0].grid_width, a.layers[0].grid_width);
        EXPECT_EQ(m->layers[0].grid_height, a.layers[0].grid_height);
        EXPECT_EQ(m->layers[0].heights_m, a.layers[0].heights_m);
        EXPECT_EQ(m->layers[0].normals_xyz_m, a.layers[0].normals_xyz_m);
    }
}

TEST(MapCompileRefineBake, GridCellAndExtentAsDocumented) {
    LayerImage const image = bumpyImage();
    GameMap const coarse = bakeQuiet(specWithLayers(1, 4000.0, 1), {image});
    for (int n : {2, 4}) {
        GameMap const map = bakeQuiet(specWithLayers(1, 4000.0, n), {image});
        EXPECT_DOUBLE_EQ(map.cell_size_m, 4000.0 / n / 1000.0);
        EXPECT_EQ(map.layers[0].grid_width, refinedGridSize(image.width, n));
        EXPECT_EQ(map.layers[0].grid_height, refinedGridSize(image.height, n));
        EXPECT_DOUBLE_EQ(map.width_m, coarse.width_m);
        EXPECT_DOUBLE_EQ(map.depth_m, coarse.depth_m);
    }
}

TEST(MapCompileRefineBake, HeightsAreRefineHeightsOfTheAuthoredGrid) {
    LayerImage const image = bumpyImage();
    for (int n : {2, 3, 4}) {
        GameMap const map = bakeQuiet(specWithLayers(1, 6000.0, n), {image});
        // Refined on millimetre doubles, then cast to float metres; the header leaves the exact
        // cast open, so the comparison allows float rounding.
        std::vector<double> const expected =
            refineHeights(millimetres(image), image.width, image.height, n);
        ASSERT_EQ(map.layers[0].heights_m.size(), expected.size());
        for (std::size_t i = 0; i < expected.size(); ++i) {
            EXPECT_FLOAT_EQ(map.layers[0].heights_m[i], static_cast<float>(expected[i] / 1000.0))
                << "n=" << n << " i=" << i;
        }
    }
}

TEST(MapCompileRefineBake, AuthoredSamplesKeepTheirHeightAtTheirPlace) {
    LayerImage const image = bumpyImage();
    GameMap const coarse = bakeQuiet(specWithLayers(1, 4000.0, 1), {image});
    GameMap const map = bakeQuiet(specWithLayers(1, 4000.0, 4), {image});
    std::uint32_t const rw = map.layers[0].grid_width;
    for (std::uint32_t y = 0; y < image.height; ++y) {
        for (std::uint32_t x = 0; x < image.width; ++x) {
            EXPECT_EQ(map.layers[0].heights_m[(y * 4) * rw + x * 4],
                      coarse.layers[0].heights_m[y * image.width + x])
                << x << "," << y;
        }
    }
}

// The bakeMap Normals rule over the refined heights and the refined cell.
TEST(MapCompileRefineBake, NormalsAreCentralDifferencesOfTheRefinedGrid) {
    GameMap const map = bakeQuiet(specWithLayers(1, 4000.0, 4), {bumpyImage()});
    MapLayer const& l = map.layers[0];
    double const cell = map.cell_size_m;
    std::uint32_t const w = l.grid_width, h = l.grid_height;
    auto at = [&](std::uint32_t x, std::uint32_t y) {
        return static_cast<double>(l.heights_m[y * w + x]);
    };
    for (std::uint32_t y = 0; y < h; ++y) {
        for (std::uint32_t x = 0; x < w; ++x) {
            double sx = 0.0, sy = 0.0;
            if (x > 0 && x + 1 < w) {
                sx = (at(x + 1, y) - at(x - 1, y)) / (2 * cell);
            } else if (x + 1 < w) {
                sx = (at(x + 1, y) - at(x, y)) / cell;
            } else {
                sx = (at(x, y) - at(x - 1, y)) / cell;
            }
            if (y > 0 && y + 1 < h) {
                sy = (at(x, y + 1) - at(x, y - 1)) / (2 * cell);
            } else if (y + 1 < h) {
                sy = (at(x, y + 1) - at(x, y)) / cell;
            } else {
                sy = (at(x, y) - at(x, y - 1)) / cell;
            }
            double const len = std::sqrt(sx * sx + sy * sy + 1.0);
            std::size_t const i = 3 * (static_cast<std::size_t>(y) * w + x);
            ASSERT_NEAR(l.normals_xyz_m[i + 0], -sx / len, 1e-5) << x << "," << y;
            ASSERT_NEAR(l.normals_xyz_m[i + 1], -sy / len, 1e-5) << x << "," << y;
            ASSERT_NEAR(l.normals_xyz_m[i + 2], 1.0 / len, 1e-5) << x << "," << y;
        }
    }
}

TEST(MapCompileRefineBake, NoHeightLeavesItsAuthoredCellsCornerRange) {
    LayerImage const image = bumpyImage();
    int const n = 5;
    GameMap const map = bakeQuiet(specWithLayers(1, 5000.0, n), {image});
    std::vector<double> const m = metres(image);
    std::uint32_t const rw = map.layers[0].grid_width;
    for (std::uint32_t iy = 0; iy < map.layers[0].grid_height; ++iy) {
        for (std::uint32_t ix = 0; ix < rw; ++ix) {
            std::uint32_t const cx = std::min<std::uint32_t>(ix / n, image.width - 2);
            std::uint32_t const cy = std::min<std::uint32_t>(iy / n, image.height - 2);
            double const a = m[cy * image.width + cx], b = m[cy * image.width + cx + 1],
                         c = m[(cy + 1) * image.width + cx], d = m[(cy + 1) * image.width + cx + 1];
            auto const lo = static_cast<float>(std::min({a, b, c, d}));
            auto const hi = static_cast<float>(std::max({a, b, c, d}));
            float const v = map.layers[0].heights_m[iy * rw + ix];
            ASSERT_GE(v, lo) << ix << "," << iy;
            ASSERT_LE(v, hi) << ix << "," << iy;
        }
    }
}

TEST(MapCompileRefineBake, MirroredRefinedGridIsSymmetricAndKeepsTheSeam) {
    LayerImage const image = bumpyImage();
    int const n = 3;
    ManifestSpec spec = specWithLayers(1, 3000.0, n);
    spec.mirror = MirrorMode::k_e;
    GameMap const map = bakeQuiet(spec, {image});
    ManifestSpec coarse_spec = spec;
    coarse_spec.refine = 1;
    GameMap const coarse = bakeQuiet(coarse_spec, {image});
    MapLayer const& l = map.layers[0];
    std::uint32_t const w = l.grid_width;
    EXPECT_EQ(w, refinedGridSize(coarse.layers[0].grid_width, n));
    for (std::uint32_t y = 0; y < l.grid_height; ++y) {
        for (std::uint32_t x = 0; x < w; ++x) {
            // Symmetric up to float rounding; the header does not promise bit-exact mirroring.
            ASSERT_NEAR(l.heights_m[y * w + x], l.heights_m[y * w + (w - 1 - x)], 1e-5)
                << x << "," << y;
        }
    }
    // The seam column, at the authored samples, keeps the authored heights exactly ("every
    // authored sample keeps its height at its place").
    std::uint32_t const seam = (w - 1) / 2;
    std::uint32_t const cw = coarse.layers[0].grid_width;
    for (std::uint32_t y = 0; y < image.height; ++y) {
        EXPECT_EQ(l.heights_m[(y * n) * w + seam],
                  coarse.layers[0].heights_m[y * cw + (cw - 1) / 2])
            << y;
    }
}

StructurePrimitive box(double cx, double cy, double cz) {
    StructurePrimitive s;
    s.kind = StructureKind::k_box;
    s.center_x_mm = cx;
    s.center_y_mm = cy;
    s.center_z_mm = cz;
    s.half_x_mm = 1500.0;
    s.half_y_mm = 1000.0;
    s.half_z_mm = 500.0;
    return s;
}

// Off-grid plan points: between authored samples, where refined and coarse surfaces differ.
constexpr double k_px = 1300.0, k_py = -2700.0;

TEST(MapCompileRefineBake, GroundRelativeStructureAndObjectiveStandOnTheRefinedSurface) {
    ManifestSpec spec = specWithLayers(1, 4000.0, 4);
    Region far;
    far.shape = RegionShape::k_circle;
    far.sign = RegionSign::k_void;
    far.extent = RegionExtent::k_z_span;
    far.center_x_mm = -9000.0;
    far.center_y_mm = 7000.0;
    far.radius_mm = 1500.0;
    far.z_min_mm = -100000.0;
    far.z_max_mm = 100000.0;
    spec.regions.push_back(far);
    spec.region_placements.push_back({});
    StructurePlacement p;
    p.ground_relative = true;
    spec.structures.push_back(box(k_px, k_py, 500.0));
    spec.placements.push_back(p);
    MapObjective o;
    o.x_mm = -k_px;
    o.y_mm = 3100.0;
    o.z_mm = 250.0;
    spec.objectives.push_back(o);
    spec.objective_placements.push_back(ObjectivePlacement{.ground_relative = true});
    GameMap const map = bakeQuiet(spec, {bumpyImage()});
    ASSERT_EQ(map.structures.size(), 1u);
    ASSERT_EQ(map.objectives.size(), 1u);
    EXPECT_NEAR(map.structures[0].center_z_mm, 500.0 + surfaceMm(map, k_px, k_py), 0.01);
    EXPECT_NEAR(map.objectives[0].z_mm, 250.0 + surfaceMm(map, -k_px, 3100.0), 0.01);
}

TEST(MapCompileRefineBake, CarvingStructureStandsOnTheUncutRefinedSurface) {
    ManifestSpec spec = specWithLayers(1, 4000.0, 4);
    StructurePlacement p;
    p.ground_relative = true;
    p.carve_terrain = true;
    spec.structures.push_back(box(k_px, k_py, 200.0));
    spec.placements.push_back(p);
    ManifestSpec uncut = spec;
    uncut.placements[0].carve_terrain = false;
    GameMap const carved = bakeQuiet(spec, {bumpyImage()});
    GameMap const plain = bakeQuiet(uncut, {bumpyImage()});
    ASSERT_EQ(carved.regions.size(), 1u);
    EXPECT_NEAR(carved.structures[0].center_z_mm, 200.0 + surfaceMm(plain, k_px, k_py), 0.01);
    EXPECT_NEAR(carved.structures[0].center_z_mm, plain.structures[0].center_z_mm, 1e-9);
}

TEST(MapCompileRefineBake, CellMustBeAMultipleOfRefine) {
    ManifestSpec const spec = specWithLayers(1, 1000.0, 3);
    EXPECT_NE(bakeError(spec, {flatImage(5, 5, 0)})
                  .find("bake: cell_size_mm must be a multiple of refine"),
              std::string::npos)
        << bakeError(spec, {flatImage(5, 5, 0)});
}

// --- bakeMap: several layers -------------------------------------------------

// Half a float ulp of `v` (metres): the most the bake's cast to float moves a height.
double halfUlpM(float v) {
    return 0.5 *
           (std::nextafter(std::abs(v), std::numeric_limits<float>::infinity()) - std::abs(v));
}

// The layer-0 promise: inside the authored cell's exact corner range, up to the cast.
void expectBakedLayerZeroInRange(MapLayer const& layer, std::vector<double> const& authored_mm,
                                 std::uint32_t w, std::uint32_t h, int n) {
    auto const un = static_cast<std::uint32_t>(n);
    std::uint32_t const rw = layer.grid_width;
    for (std::uint32_t iy = 0; iy < layer.grid_height; ++iy) {
        for (std::uint32_t ix = 0; ix < rw; ++ix) {
            std::uint32_t const cx = std::min(ix / un, w - 2), cy = std::min(iy / un, h - 2);
            double const a = authored_mm[cy * w + cx], b = authored_mm[cy * w + cx + 1],
                         c = authored_mm[(cy + 1) * w + cx], d = authored_mm[(cy + 1) * w + cx + 1];
            float const v = layer.heights_m[static_cast<std::size_t>(iy) * rw + ix];
            ASSERT_GE(v, std::min({a, b, c, d}) / 1000.0 - halfUlpM(v)) << ix << "," << iy;
            ASSERT_LE(v, std::max({a, b, c, d}) / 1000.0 + halfUlpM(v)) << ix << "," << iy;
        }
    }
}

// Three ordered 9 x 9 layers (mm): a bumpy floor with a cliff; a ceiling on the floor over the
// west third and 3 m and more above it elsewhere; a top on the ceiling over the north third and
// 2 m above it elsewhere. Each pair touches over whole authored cells and is apart over others.
std::vector<LayerImage> threeOrderedLayers() {
    std::uint32_t const n = 9;
    std::vector<LayerImage> out(3, flatImage(n, n, 0));
    for (std::uint32_t y = 0; y < n; ++y) {
        for (std::uint32_t x = 0; x < n; ++x) {
            std::size_t const i = y * n + x;
            auto const floor = static_cast<std::uint16_t>(1000 + 300 * ((x * 5 + y * 3) % 7) +
                                                          (x >= 6 ? 15000 : 0));
            auto const ceiling =
                static_cast<std::uint16_t>(x < 3 ? floor : floor + 3000 + 700 * ((x + 2 * y) % 4));
            auto const top = static_cast<std::uint16_t>(y >= 6 ? ceiling : ceiling + 2000);
            out[0].samples[i] = floor;
            out[1].samples[i] = ceiling;
            out[2].samples[i] = top;
        }
    }
    return out;
}

// The bakeMap Refine promises for one pair of baked neighbouring layers over authored grids
// `lower_mm` and `upper_mm` (ordered at every authored sample): never crossing beyond the contact
// tolerance, equal over every authored cell whose corners all touch, and every upper value inside
// its authored cell's corner range grown by the tolerance.
void expectBakedPairOrdered(MapLayer const& lower, MapLayer const& upper,
                            std::vector<double> const& lower_mm,
                            std::vector<double> const& upper_mm, std::uint32_t w, std::uint32_t h,
                            int n) {
    auto const un = static_cast<std::uint32_t>(n);
    double const e_m = k_layer_contact_mm / 1000.0;
    std::uint32_t const rw = upper.grid_width;
    ASSERT_EQ(rw, refinedGridSize(w, n));
    ASSERT_EQ(upper.grid_height, refinedGridSize(h, n));
    for (std::uint32_t iy = 0; iy < upper.grid_height; ++iy) {
        for (std::uint32_t ix = 0; ix < rw; ++ix) {
            std::size_t const i = static_cast<std::size_t>(iy) * rw + ix;
            std::uint32_t const cx = std::min(ix / un, w - 2), cy = std::min(iy / un, h - 2);
            std::size_t const c[4] = {cy * w + cx, cy * w + cx + 1, (cy + 1) * w + cx,
                                      (cy + 1) * w + cx + 1};
            bool all_touch = true;
            double lo = upper_mm[c[0]], hi = upper_mm[c[0]];
            for (std::size_t k : c) {
                all_touch = all_touch && std::abs(upper_mm[k] - lower_mm[k]) <= k_layer_contact_mm;
                lo = std::min(lo, upper_mm[k]);
                hi = std::max(hi, upper_mm[k]);
            }
            float const uf = upper.heights_m[i], lf = lower.heights_m[i];
            double const u = uf, l = lf, cast_m = halfUlpM(uf) + halfUlpM(lf);
            ASSERT_GE(u, l - e_m - cast_m) << "crossed at " << ix << "," << iy;
            if (all_touch) ASSERT_EQ(uf, lf) << ix << "," << iy;
            ASSERT_GE(u, lo / 1000.0 - e_m - halfUlpM(uf)) << ix << "," << iy;
            ASSERT_LE(u, hi / 1000.0 + e_m + halfUlpM(uf)) << ix << "," << iy;
        }
    }
}

TEST(MapCompileRefineBake, ThreeLayersBakeAtRefineTwoAndFour) {
    std::vector<LayerImage> const images = threeOrderedLayers();
    for (int n : {2, 4}) {
        GameMap const map = bakeQuiet(specWithLayers(3, 4000.0, n), images);
        EXPECT_DOUBLE_EQ(map.cell_size_m, 4000.0 / n / 1000.0);
        ASSERT_EQ(map.layers.size(), 3u);
        for (MapLayer const& l : map.layers) {
            EXPECT_EQ(l.grid_width, refinedGridSize(9, n));
            EXPECT_EQ(l.grid_height, refinedGridSize(9, n));
        }
    }
}

TEST(MapCompileRefineBake, ThreeBakedLayersStayOrderedAndTouchingCellsCoincide) {
    std::vector<LayerImage> const images = threeOrderedLayers();
    for (int n : {2, 4}) {
        SCOPED_TRACE(::testing::Message() << "refine " << n);
        GameMap const map = bakeQuiet(specWithLayers(3, 4000.0, n), images);
        ASSERT_EQ(map.layers.size(), 3u);
        expectBakedLayerZeroInRange(map.layers[0], millimetres(images[0]), 9, 9, n);
        expectBakedPairOrdered(map.layers[0], map.layers[1], millimetres(images[0]),
                               millimetres(images[1]), 9, 9, n);
        expectBakedPairOrdered(map.layers[1], map.layers[2], millimetres(images[1]),
                               millimetres(images[2]), 9, 9, n);
        if (HasFatalFailure()) return;
    }
}

TEST(MapCompileRefineBake, ThreeLayersKeepTheirAuthoredSamples) {
    std::vector<LayerImage> const images = threeOrderedLayers();
    GameMap const coarse = bakeQuiet(specWithLayers(3, 4000.0, 1), images);
    GameMap const map = bakeQuiet(specWithLayers(3, 4000.0, 4), images);
    for (std::size_t li = 0; li < 3; ++li) {
        std::uint32_t const rw = map.layers[li].grid_width;
        for (std::uint32_t y = 0; y < 9; ++y) {
            for (std::uint32_t x = 0; x < 9; ++x) {
                EXPECT_EQ(map.layers[li].heights_m[(y * 4) * rw + x * 4],
                          coarse.layers[li].heights_m[y * 9 + x])
                    << li << ": " << x << "," << y;
            }
        }
    }
}

// The bakeMap Normals rule (no bounded pair, no void region) over each layer's corrected heights.
TEST(MapCompileRefineBake, ThreeLayersNormalsAreThoseOfTheCorrectedHeights) {
    std::vector<LayerImage> const images = threeOrderedLayers();
    GameMap const map = bakeQuiet(specWithLayers(3, 4000.0, 4), images);
    // The fixture must need a correction: some upper-layer height differs from its plain
    // refinement by more than the cast could explain.
    std::size_t corrected = 0;
    for (std::size_t li = 1; li < 3; ++li) {
        std::vector<double> const plain = refineHeights(millimetres(images[li]), 9, 9, 4);
        for (std::size_t i = 0; i < plain.size(); ++i) {
            float const v = map.layers[li].heights_m[i];
            if (std::abs(v - plain[i] / 1000.0) > 2.0 * halfUlpM(v) + 1e-9) ++corrected;
        }
    }
    ASSERT_GT(corrected, 0u) << "no layer needed restoreLayerOrder; the normals check is vacuous";
    double const cell = map.cell_size_m;
    for (std::size_t li = 0; li < map.layers.size(); ++li) {
        MapLayer const& l = map.layers[li];
        std::uint32_t const w = l.grid_width, h = l.grid_height;
        auto at = [&](std::uint32_t x, std::uint32_t y) {
            return static_cast<double>(l.heights_m[y * w + x]);
        };
        for (std::uint32_t y = 0; y < h; ++y) {
            for (std::uint32_t x = 0; x < w; ++x) {
                std::uint32_t const x0 = x > 0 ? x - 1 : x, x1 = x + 1 < w ? x + 1 : x;
                std::uint32_t const y0 = y > 0 ? y - 1 : y, y1 = y + 1 < h ? y + 1 : y;
                double const sx = (at(x1, y) - at(x0, y)) / ((x1 - x0) * cell);
                double const sy = (at(x, y1) - at(x, y0)) / ((y1 - y0) * cell);
                double const len = std::sqrt(sx * sx + sy * sy + 1.0);
                std::size_t const i = 3 * (static_cast<std::size_t>(y) * w + x);
                ASSERT_NEAR(l.normals_xyz_m[i + 0], -sx / len, 1e-5) << li << ": " << x << "," << y;
                ASSERT_NEAR(l.normals_xyz_m[i + 1], -sy / len, 1e-5) << li << ": " << x << "," << y;
                ASSERT_NEAR(l.normals_xyz_m[i + 2], 1.0 / len, 1e-5) << li << ": " << x << "," << y;
            }
        }
    }
}

// A floor, and a bounded pair (layers 1 and 2): a 2 m slab over the centre, inside a solid
// layer_gap footprint, the two layers touching everywhere else.
constexpr double k_slab_bottom_mm = 6000.0;
constexpr double k_slab_top_mm = 8000.0;

ManifestSpec boundedSpec(int refine) {
    ManifestSpec spec = specWithLayers(3, 4000.0, refine);
    spec.layers[1].bounded = true;
    Region foot;
    foot.shape = RegionShape::k_circle;
    foot.sign = RegionSign::k_solid;
    foot.extent = RegionExtent::k_layer_gap;
    foot.base_layer = 1;
    foot.radius_mm = 6000.0;
    spec.regions.push_back(foot);
    spec.region_placements.push_back({});
    return spec;
}

std::vector<LayerImage> boundedImages() {
    std::uint32_t const n = 9;
    std::vector<LayerImage> out(3, flatImage(n, n, 0));
    for (std::uint32_t y = 0; y < n; ++y) {
        for (std::uint32_t x = 0; x < n; ++x) {
            std::size_t const i = y * n + x;
            auto const bottom =
                static_cast<std::uint16_t>(k_slab_bottom_mm + 200 * ((x * 3 + y) % 5));
            bool const centre = x >= 3 && x <= 5 && y >= 3 && y <= 5;
            out[0].samples[i] = static_cast<std::uint16_t>(500 + 100 * ((x + y) % 3));
            out[1].samples[i] = bottom;
            out[2].samples[i] =
                centre ? static_cast<std::uint16_t>(bottom + k_slab_top_mm - k_slab_bottom_mm)
                       : bottom;
        }
    }
    return out;
}

TEST(MapCompileRefineBake, BoundedPairSlabIsSolidInsideItsFootprintAndAbsentOutside) {
    GameMap const coarse = bakeQuiet(boundedSpec(1), boundedImages());
    for (int n : {2, 4}) {
        SCOPED_TRACE(::testing::Message() << "refine " << n);
        GameMap const map = bakeQuiet(boundedSpec(n), boundedImages());
        // Mid-slab at the centre: solid. The same height well outside the footprint: open air.
        double const z = (k_slab_bottom_mm + k_slab_top_mm) / 2.0 + 400.0;
        EXPECT_TRUE(pointInSolidColumn(map, 0.0 * mm, 0.0 * mm, z * mm));
        EXPECT_TRUE(pointInSolidColumn(coarse, 0.0 * mm, 0.0 * mm, z * mm));
        for (double const xy : {-13000.0, 13000.0}) {
            EXPECT_FALSE(pointInSolidColumn(map, xy * mm, xy * mm, z * mm)) << xy;
            EXPECT_FALSE(pointInSolidColumn(map, xy * mm, -xy * mm, z * mm)) << xy;
            EXPECT_EQ(pointInSolidColumn(map, xy * mm, xy * mm, z * mm),
                      pointInSolidColumn(coarse, xy * mm, xy * mm, z * mm))
                << xy;
        }
    }
}

TEST(MapCompileRefineBake, BoundedPairLayersTouchingOutsideTheFootprintStillTouch) {
    std::vector<LayerImage> const images = boundedImages();
    std::vector<double> const ceiling = millimetres(images[1]), top = millimetres(images[2]);
    for (int n : {2, 4}) {
        GameMap const map = bakeQuiet(boundedSpec(n), images);
        auto const un = static_cast<std::uint32_t>(n);
        MapLayer const& l1 = map.layers[1];
        MapLayer const& l2 = map.layers[2];
        std::uint32_t const rw = l1.grid_width;
        std::size_t touching_cells_checked = 0;
        for (std::uint32_t iy = 0; iy < l1.grid_height; ++iy) {
            for (std::uint32_t ix = 0; ix < rw; ++ix) {
                std::uint32_t const cx = std::min(ix / un, 7u), cy = std::min(iy / un, 7u);
                bool all_touch = true;
                for (std::uint32_t k = 0; k < 4; ++k) {
                    std::size_t const c = (cy + k / 2) * 9 + cx + k % 2;
                    all_touch = all_touch && ceiling[c] == top[c];
                }
                if (!all_touch) continue;
                ++touching_cells_checked;
                ASSERT_EQ(l2.heights_m[iy * rw + ix], l1.heights_m[iy * rw + ix])
                    << "refine " << n << " at " << ix << "," << iy;
            }
        }
        EXPECT_GT(touching_cells_checked, 0u);
    }
}

// --- exportMap ---------------------------------------------------------------

TEST(MapCompileRefineExport, RefinedBakeExportsItsFineGridAndBakesBack) {
    GameMap const src = bakeQuiet(specWithLayers(1, 4000.0, 4), {bumpyImage()});
    std::string const dir = tempDir() + "/refine_export";
    exportMap(src, dir, "r");
    std::ifstream in(dir + "/r.json");
    std::stringstream text;
    text << in.rdbuf();
    ManifestSpec const exported = parseManifest(text.str());
    EXPECT_EQ(exported.refine, 1);
    EXPECT_DOUBLE_EQ(exported.cell_size_mm, src.cell_size_m * 1000.0);

    GameMap const re = compileMap(dir + "/r.json");
    EXPECT_DOUBLE_EQ(re.cell_size_m, src.cell_size_m);
    EXPECT_DOUBLE_EQ(re.width_m, src.width_m);
    EXPECT_DOUBLE_EQ(re.depth_m, src.depth_m);
    ASSERT_EQ(re.layers.size(), 1u);
    EXPECT_EQ(re.layers[0].grid_width, src.layers[0].grid_width);
    EXPECT_EQ(re.layers[0].grid_height, src.layers[0].grid_height);
    // Heights within the export's own 16-bit quantization step.
    double const step_m = quantizeLayer(src.layers[0]).z_step_mm / 1000.0;
    ASSERT_EQ(re.layers[0].heights_m.size(), src.layers[0].heights_m.size());
    for (std::size_t i = 0; i < src.layers[0].heights_m.size(); ++i) {
        EXPECT_NEAR(re.layers[0].heights_m[i], src.layers[0].heights_m[i], step_m + 1e-4) << i;
    }
}

// --- compileMap refine_override ---------------------------------------------

// Writes `images` as l0.png, l1.png, ... and a manifest naming them into a fresh directory under
// the test temp dir; returns the manifest path. `refine_json` empty leaves the key out.
std::string writeManifest(std::string const& name, std::vector<LayerImage> const& images,
                          int cell_mm, std::string const& refine_json) {
    std::string const dir = tempDir() + "/" + name;
    std::filesystem::create_directories(dir);
    std::string layers;
    for (std::size_t i = 0; i < images.size(); ++i) {
        std::string const png = "l" + std::to_string(i) + ".png";
        writeHeightmapPng(dir + "/" + png, images[i]);
        if (i > 0) layers += ", ";
        layers += R"({"heightmap": ")" + png + R"(", "z_zero_mm": 0, "z_step_mm": 1})";
    }
    std::string json = "{\"cell_size_mm\": " + std::to_string(cell_mm) + ", \"layers\": [" +
                       layers + "]" +
                       (refine_json.empty() ? std::string() : ", \"refine\": " + refine_json) + "}";
    std::string const path = dir + "/" + name + ".json";
    std::ofstream(path) << json;
    return path;
}

void expectSameBake(GameMap const& a, GameMap const& b) {
    EXPECT_EQ(a.cell_size_m, b.cell_size_m);
    EXPECT_EQ(a.width_m, b.width_m);
    EXPECT_EQ(a.depth_m, b.depth_m);
    ASSERT_EQ(a.layers.size(), b.layers.size());
    for (std::size_t i = 0; i < a.layers.size(); ++i) {
        EXPECT_EQ(a.layers[i].grid_width, b.layers[i].grid_width) << i;
        EXPECT_EQ(a.layers[i].grid_height, b.layers[i].grid_height) << i;
        EXPECT_EQ(a.layers[i].heights_m, b.layers[i].heights_m) << i;
    }
}

std::string compileError(std::string const& path, std::optional<int> k) {
    try {
        (void)compileMap(path, k);
    } catch (std::runtime_error const& e) {
        return e.what();
    }
    return "";
}

TEST(MapCompileRefineOverride, UnsetOverrideIsTheManifestAlone) {
    for (std::string const refine : {"", "2"}) {
        std::string const path =
            writeManifest("unset_" + (refine.empty() ? std::string("none") : refine),
                          {bumpyImage()}, 16000, refine);
        expectSameBake(compileMap(path, std::nullopt), compileMap(path));
    }
}

TEST(MapCompileRefineOverride, OverrideRefinesTheAuthoredGrid) {
    LayerImage const image = bumpyImage();
    std::string const path = writeManifest("override_k", {image}, 16000, "");
    GameMap const authored = compileMap(path);
    for (int k : {1, 2, 16}) {
        SCOPED_TRACE(::testing::Message() << "k " << k);
        GameMap const map = compileMap(path, k);
        EXPECT_DOUBLE_EQ(map.cell_size_m, 16.0 / k);
        ASSERT_EQ(map.layers.size(), 1u);
        auto const uk = static_cast<std::uint32_t>(k);
        std::uint32_t const w = map.layers[0].grid_width;
        EXPECT_EQ(w, (image.width - 1) * uk + 1);
        EXPECT_EQ(map.layers[0].grid_height, (image.height - 1) * uk + 1);
        EXPECT_DOUBLE_EQ(map.width_m, authored.width_m);
        EXPECT_DOUBLE_EQ(map.depth_m, authored.depth_m);
        for (std::uint32_t j = 0; j < image.height; ++j) {
            for (std::uint32_t i = 0; i < image.width; ++i) {
                EXPECT_NEAR(map.layers[0].heights_m[(j * uk) * w + i * uk],
                            image.samples[j * image.width + i] / 1000.0, 1e-6)
                    << i << "," << j;
            }
        }
    }
}

TEST(MapCompileRefineOverride, OverrideOneBakesAtTheAuthoredCellOfARefiningManifest) {
    LayerImage const image = bumpyImage();
    std::string const path = writeManifest("override_one", {image}, 16000, "4");
    GameMap const map = compileMap(path, 1);
    EXPECT_DOUBLE_EQ(map.cell_size_m, 16.0);
    ASSERT_EQ(map.layers.size(), 1u);
    EXPECT_EQ(map.layers[0].grid_width, image.width);
    EXPECT_EQ(map.layers[0].grid_height, image.height);
    expectSameBake(map, compileMap(writeManifest("override_one_plain", {image}, 16000, "")));
}

TEST(MapCompileRefineOverride, OverrideEqualsTheManifestKeySetToIt) {
    std::string const plain = writeManifest("eq_plain", {bumpyImage()}, 16000, "");
    for (int k : {2, 4}) {
        std::string const keyed =
            writeManifest("eq_key" + std::to_string(k), {bumpyImage()}, 16000, std::to_string(k));
        expectSameBake(compileMap(plain, k), compileMap(keyed));
    }
}

// The header promises the override bake equals the manifest with "refine": k for any layer count
// that bakes; three ordered layers bake refined.
TEST(MapCompileRefineOverride, ThreeLayerOverrideEqualsTheManifestKeySetToIt) {
    std::string const plain = writeManifest("eq3_plain", threeOrderedLayers(), 4000, "");
    std::string const keyed = writeManifest("eq3_key", threeOrderedLayers(), 4000, "2");
    expectSameBake(compileMap(plain, 2), compileMap(keyed));
}

TEST(MapCompileRefineOverride, OverrideOutsideOneToSixteenIsRejected) {
    std::string const path = writeManifest("range", {bumpyImage()}, 16000, "");
    for (int k : {0, 17}) {
        EXPECT_NE(compileError(path, k).find("refine override must be an integer in [1, 16]"),
                  std::string::npos)
            << k << ": " << compileError(path, k);
    }
}

TEST(MapCompileRefineOverride, OverrideOnATwoLayerManifestIsRejected) {
    std::vector<LayerImage> images = threeOrderedLayers();
    images.pop_back();
    std::string const path = writeManifest("two_layers", images, 4000, "");
    EXPECT_THROW((void)compileMap(path, 2), std::runtime_error);
}

TEST(MapCompileRefineOverride, OverrideThatDoesNotDivideTheCellIsRejected) {
    std::string const path = writeManifest("indivisible", {flatImage(5, 5, 0)}, 1000, "");
    EXPECT_NE(compileError(path, 3).find("bake: cell_size_mm must be a multiple of refine"),
              std::string::npos)
        << compileError(path, 3);
}

}  // namespace
}  // namespace unbound
