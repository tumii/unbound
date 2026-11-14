#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <fstream>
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
#include "unbound/common/units.hpp"
#include "unbound/structure/structure_primitive.hpp"

// The manifest key refine: parseManifest / serializeManifest, bakeMap on the refined grid
// (geometry, normals, mirror, placement against the refined surface, errors) and exportMap.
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

TEST(MapCompileRefineBake, RefineNeedsASingleLayer) {
    ManifestSpec const spec = specWithLayers(3, 4000.0, 2);
    std::vector<LayerImage> const images = {flatImage(5, 5, 0), flatImage(5, 5, 3000),
                                            flatImage(5, 5, 4000)};
    EXPECT_NE(bakeError(spec, images).find("bake: refine needs a single-layer map"),
              std::string::npos)
        << bakeError(spec, images);
}

TEST(MapCompileRefineBake, CellMustBeAMultipleOfRefine) {
    ManifestSpec const spec = specWithLayers(1, 1000.0, 3);
    EXPECT_NE(bakeError(spec, {flatImage(5, 5, 0)})
                  .find("bake: cell_size_mm must be a multiple of refine"),
              std::string::npos)
        << bakeError(spec, {flatImage(5, 5, 0)});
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

}  // namespace
}  // namespace unbound
