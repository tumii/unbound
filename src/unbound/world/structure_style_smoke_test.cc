/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// End-to-end smoke: the same chain the shipped tools and the running game
// walk -- author a manifest with the six colour keys, bake it (map_compile), round-trip it through
// the on-disk .map.ubd format (loadMap, what the game itself calls), build the render mesh
// (buildStructureMesh) and collapse its batches into draw runs (mergeStructureBatches) -- and check
// the two structures land in two runs carrying their own distinct, correctly-resolved styles.
//
// Lives here (rather than under render/) so it can depend on :map_compile_lib without touching its
// visibility: map_compile_lib's stb_image/json deps are deliberately kept out of the game/server
// graph (see the cc_library's own comment below), and its default (package-private) visibility
// already covers same-package test targets. render:structure_mesh/:structure_renderer are public,
// so reaching them from here needs no BUILD change at all.

#include <cstdint>
#include <cstdlib>
#include <string>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/render/structure_mesh.hpp"
#include "src/unbound/render/structure_renderer.hpp"
#include "src/unbound/world/map_compile_lib.hpp"
#include "src/unbound/world/map_data.hpp"

namespace unbound {
namespace {

std::string tempPath(char const* name) {
    char const* dir = std::getenv("TEST_TMPDIR");
    return std::string(dir != nullptr ? dir : ".") + "/" + name;
}

// A manifest naming all three map-default colour keys plus, on its second structure, all three
// per-structure override keys (six in all) so the two structures end up with two
// entirely distinct effective styles (the first inherits the map default in full, the second
// overrides every component).
constexpr char const* k_manifest = R"json(
{ "cell_size_mm": 1000,
  "layers": [ { "heightmap": "l.png", "z_zero_mm": 0, "z_step_mm": 1 } ],
  "structure_fill_color": [0.2, 0.2, 0.2, 1.0],
  "structure_grid_color": [0.1, 0.1, 0.1, 1.0],
  "structure_outline_color": [0.0, 0.0, 0.0, 0.0],
  "structures": [
    { "kind": "box", "center_mm": [0, 0, 0], "half_mm": [1000, 1000, 1000] },
    { "kind": "box", "center_mm": [5000, 0, 0], "half_mm": [1000, 1000, 1000],
      "fill_color": [1.0, 0.0, 0.0, 1.0], "grid_color": [0.9, 0.9, 0.9, 1.0],
      "outline_color": [0.75, 0.0, 1.0, 1.0] } ] })json";

TEST(StructureStyleSmokeTest, ManifestThroughLoadMapMeshAndMergeYieldsTwoDistinctStyleRuns) {
    ManifestSpec const spec = parseManifest(k_manifest);

    LayerImage image;
    image.width = 2;
    image.height = 2;
    image.samples = {0, 0, 0, 0};
    GameMap const baked = bakeMap(spec, {image});

    // Round-trip through the on-disk format, like the running game (loadMap), not the in-memory
    // bake result directly.
    std::string const path = tempPath("structure_style_smoke.map.ubd");
    saveMap(baked, path);
    GameMap const loaded = loadMap(path);
    ASSERT_EQ(loaded.structures.size(), 2u);

    render3d::StructureMesh const mesh = render3d::buildStructureMesh(loaded);
    ASSERT_EQ(mesh.batches.size(), 2u);
    std::vector<render3d::StructureBatch> const runs =
        render3d::mergeStructureBatches(mesh.batches);
    ASSERT_EQ(runs.size(), 2u);
    EXPECT_FALSE(runs[0].style == runs[1].style);

    LayerRgba const expected_default_fill{0.2f, 0.2f, 0.2f, 1.0f};
    LayerRgba const expected_override_fill{1.0f, 0.0f, 0.0f, 1.0f};
    LayerRgba const expected_override_outline{0.75f, 0.0f, 1.0f, 1.0f};
    EXPECT_EQ(runs[0].style.fill_color, expected_default_fill);
    EXPECT_EQ(runs[1].style.fill_color, expected_override_fill);
    EXPECT_EQ(runs[1].style.outline_color, expected_override_outline);

    std::uint32_t const total_index_count = runs[0].index_count + runs[1].index_count;
    EXPECT_EQ(total_index_count, mesh.indices.size());
}

}  // namespace
}  // namespace unbound
