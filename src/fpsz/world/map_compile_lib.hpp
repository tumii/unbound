#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "src/fpsz/world/map_data.hpp"
#include "src/fpsz/world/structure_primitive.hpp"

// Bakes an authored map -- a JSON manifest plus one 16-bit grayscale PNG per
// heightmap layer -- into the binary GameMap the game already loads. This is a
// build-time tool: the game and server never see the manifest or the PNGs.
//
// The pipeline is split so the numeric core is testable without image files:
//   parseManifest(json)                 -- pure, text in, spec out
//   loadHeightmapPng(path)              -- the only file/PNG I/O
//   bakeMap(spec, images)               -- pure: decode + normals + validate
//   compileMap(manifest_path)           -- the three composed with file I/O
namespace fpsz {

// The mirror axis (edge) or mirror point (corner) of the authored image.
// k_none is the whole authored extent; Phase 1 adds the reflections.
enum class MirrorMode : std::uint8_t {
    k_none = 0,
    k_n,
    k_e,
    k_s,
    k_w,
    k_ne,
    k_nw,
    k_se,
    k_sw,
};

// A layer's per-layer decode parameters + the file it comes from. The height
// of a pixel decodes as z_zero_mm + px * z_step_mm (an exact-millimetre affine
// map). On layers past 0, pixel value 0 is the NO-SURFACE sentinel (a hole);
// layer 0 is fully defined and 0 there is simply a height.
struct LayerSource {
    std::string heightmap_path;  // resolved relative to the manifest's directory
    std::string kind_mask_path;  // optional per-cell kind mask (0..4); empty = none
    double z_zero_mm = 0.0;
    double z_step_mm = 1.0;
};

// One structure record's placement flags, parallel to ManifestSpec::structures.
// Applied by Phase 1 (both are inert -- and validated to their defaults -- in
// the current phase).
struct StructurePlacement {
    bool ground_relative = false;  // center z is an offset from terrain at (x, y)
    bool mirror = true;            // false opts this structure out of mirror copying
};

// A parsed manifest: geometry and per-layer decode parameters, no pixel data.
struct ManifestSpec {
    std::string name;
    double cell_size_mm = 0.0;  // integer horizontal pitch per pixel
    MirrorMode mirror = MirrorMode::k_none;
    std::vector<LayerSource> layers;
    std::vector<StructurePrimitive> structures;
    std::vector<StructurePlacement> placements;  // one per structure, same order
};

// One decoded heightmap image: raw 16-bit samples, row-major with row 0 at the
// map's south (-y) edge and column 0 at its west (-x) edge.
struct LayerImage {
    std::uint32_t width = 0;
    std::uint32_t height = 0;
    std::vector<std::uint16_t> samples;  // width * height, row-major
};

// Parses a manifest JSON document. Pure -- no file I/O, no PNG loading. Throws
// std::runtime_error with a descriptive message on any schema error.
ManifestSpec parseManifest(std::string const& json_text);

// Loads a 16-bit grayscale PNG. Rejects 8-bit (or otherwise non-16-bit) input.
// Throws std::runtime_error on any read/format error.
LayerImage loadHeightmapPng(std::string const& path);

// Loads a per-cell kind mask: an 8-bit grayscale PNG of values 0 (surface),
// 1 (hole), or a wall end -- 2 (rises from this layer), 3 (arrives at it) or
// 4 (both) -- validated against the given layer dimensions. Throws
// std::runtime_error on any read/format/value error.
std::vector<std::uint8_t> loadKindMaskPng(std::string const& path, std::uint32_t width,
                                          std::uint32_t height);

// Bakes a parsed manifest + its decoded layer images into a GameMap: decodes
// heights (NO-SURFACE holes become NaN heights), bakes normals by central
// differences, validates layer dimensions and slab hole masks, and copies the
// flat structure list (absolute z). `images[i]` pairs with `spec.layers[i]`.
// `kind_masks[i]` (optional, empty = none) marks that layer's holes and wall
// ends; each paired pair of ends becomes one WallCell record on the layer
// holding its lower end, facing the opening it lines. Pure -- no file I/O.
// Throws std::runtime_error on any validation failure.
GameMap bakeMap(ManifestSpec const& spec, std::vector<LayerImage> const& images,
                std::vector<std::vector<std::uint8_t>> const& kind_masks = {});

// Full pipeline: read the manifest file, parse it, load each layer's PNG
// (resolved relative to the manifest's directory), and bake. Throws
// std::runtime_error on any failure.
GameMap compileMap(std::string const& manifest_path);

// A layer image plus the integer-mm affine parameters that decode it.
struct QuantizedLayer {
    LayerImage image;
    double z_zero_mm = 0.0;
    double z_step_mm = 1.0;
};

// Quantize a baked layer's heights into 16-bit samples plus the affine
// parameters that decode them, spanning the finite height range. With
// reserve_hole_sentinel set (layers past 0), pixel 0 stays NO-SURFACE and
// finite heights map to [1, 65535]; NaN heights become 0. Pure.
QuantizedLayer quantizeLayer(MapLayer const& layer, bool reserve_hole_sentinel);

// Serialize a manifest to JSON text -- the inverse of parseManifest (angles in
// degrees, lengths in millimetres). Pure.
std::string serializeManifest(ManifestSpec const& spec);

// Write a 16-bit grayscale PNG from a layer image -- the inverse of
// loadHeightmapPng. Throws std::runtime_error on write failure.
void writeHeightmapPng(std::string const& path, LayerImage const& image);

// Export a baked GameMap to authorable source: one 16-bit PNG per layer plus a
// JSON manifest, into out_dir as "<name>.json" + "<name>_layerN.png", and an
// 8-bit "<name>_layerN_kind.png" for each layer carrying a wall end. The
// structure list exports 1:1 (absolute z, mirror none). Throws on failure.
void exportMap(GameMap const& map, std::string const& out_dir, std::string const& name);

}  // namespace fpsz
