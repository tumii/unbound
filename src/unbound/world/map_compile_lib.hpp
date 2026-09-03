#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/structure_primitive.hpp"

// Bakes an authored map -- a JSON manifest plus one 16-bit grayscale PNG per
// heightmap layer -- into the binary GameMap the game already loads. This is a
// build-time tool: the game and server never see the manifest or the PNGs.
//
// The pipeline is split so the numeric core is testable without image files:
//   parseManifest(json)                 -- pure, text in, spec out
//   loadHeightmapPng(path)              -- the only file/PNG I/O
//   bakeMap(spec, images)               -- pure: decode + normals + validate
//   compileMap(manifest_path)           -- the three composed with file I/O
namespace unbound {

/// \brief The mirror axis (edge) or mirror point (corner) of the authored
/// image.
/// \detail k_none is the whole authored extent; Phase 1 adds the
/// reflections.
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

/// \brief A layer's per-layer decode parameters + the file it comes from.
/// \detail The height of a pixel decodes as z_zero_mm + px * z_step_mm (an
/// exact-millimetre affine map) on every layer -- pixel value 0 carries no
/// special meaning anywhere. A layer's holes, where authored directly
/// rather than carved by a region, come from its kind_mask alone.
struct LayerSource {
    std::string heightmap_path;  // resolved relative to the manifest's directory
    std::string
        kind_mask_path;  // optional per-cell hole mask (0 surface, nonzero hole); empty = none
    double z_zero_mm = 0.0;
    double z_step_mm = 1.0;
};

/// \brief One structure record's placement flags, parallel to
/// ManifestSpec::structures.
/// \detail Applied by Phase 1 (both are inert -- and validated to their
/// defaults -- in the current phase).
struct StructurePlacement {
    bool ground_relative = false;  // center z is an offset from terrain at (x, y)
    bool mirror = true;            // false opts this structure out of mirror copying
};

/// \brief One region record's placement flags, parallel to
/// ManifestSpec::regions -- kept out of Region so the flat baked record
/// carries no manifest-authoring concern, matching StructurePlacement.
struct RegionPlacement {
    bool mirror = true;  // false opts this region out of mirror copying
};

/// \brief One spawn zone's placement flag, parallel to
/// ManifestSpec::spawn_zones.
/// \detail Mirroring is OPT-IN here (it is opt-out for
/// structures/regions): a team binding is not symmetric, so reflecting a
/// team's zone onto the other half of a mirrored map would put that team
/// on both sides. Only an unbound (team 0) zone usually wants it.
struct ZonePlacement {
    bool mirror = false;
};

/// \brief A parsed manifest: geometry and per-layer decode parameters, no
/// pixel data.
struct ManifestSpec {
    std::string name;
    double cell_size_mm = 0.0;  // integer horizontal pitch per pixel
    MirrorMode mirror = MirrorMode::k_none;
    std::vector<LayerSource> layers;
    std::vector<StructurePrimitive> structures;
    // One per structure/region, same order -- bakeMap fails loudly if either
    // is not exactly as long as its sibling vector (parseManifest and
    // exportMap both fill them in lockstep; a hand-built spec must too).
    std::vector<StructurePlacement> placements;  // one per structure, same order
    std::vector<Region> regions;
    std::vector<RegionPlacement> region_placements;  // one per region, same order
    std::vector<SpawnZone> spawn_zones;
    std::vector<ZonePlacement> zone_placements;  // one per spawn zone, same order
    std::vector<MapObjective> objectives;        // no logic reads these yet; every map's is empty
    std::vector<RegionPoint> region_points;      // shared pool, polygon footprints index into it
};

/// \brief One decoded heightmap image: raw 16-bit samples, row-major with
/// row 0 at the map's south (-y) edge and column 0 at its west (-x) edge.
struct LayerImage {
    std::uint32_t width = 0;
    std::uint32_t height = 0;
    std::vector<std::uint16_t> samples;  // width * height, row-major
};

/// \brief Parses a manifest JSON document.
/// \detail Pure -- no file I/O, no PNG loading.
/// \throws std::runtime_error with a descriptive message on any schema
/// error.
ManifestSpec parseManifest(std::string const& json_text);

/// \brief Loads a 16-bit grayscale PNG. Rejects 8-bit (or otherwise
/// non-16-bit) input.
/// \throws std::runtime_error on any read/format error.
LayerImage loadHeightmapPng(std::string const& path);

/// \brief Loads a per-cell hole mask: an 8-bit grayscale PNG, 0 surface /
/// nonzero hole, validated against the given layer dimensions.
/// \throws std::runtime_error on any read/format error.
std::vector<std::uint8_t> loadKindMaskPng(std::string const& path, std::uint32_t width,
                                          std::uint32_t height);

/// \brief Bakes a parsed manifest + its decoded layer images into a
/// GameMap: decodes heights (a kind-mask hole becomes a NaN height;
/// heights are otherwise total on every layer), bakes normals by central
/// differences, validates layer dimensions and slab hole masks, and
/// copies the flat structure list (absolute z).
/// \detail `images[i]` pairs with `spec.layers[i]`. `kind_masks[i]`
/// (optional, empty = none) marks that layer's holes -- every vertical
/// face is a region's boundary now (world/region.hpp), never baked from
/// the mask. Places spec.regions (mirrored per the active seams, like
/// structures) onto the map, validates them, and builds the region index
/// against the final (mirrored) extent. Pure -- no file I/O.
/// \throws std::runtime_error on any validation failure.
GameMap bakeMap(ManifestSpec const& spec, std::vector<LayerImage> const& images,
                std::vector<std::vector<std::uint8_t>> const& kind_masks = {});

/// \brief Full pipeline: read the manifest file, parse it, load each
/// layer's PNG (resolved relative to the manifest's directory), and bake.
/// \throws std::runtime_error on any failure.
GameMap compileMap(std::string const& manifest_path);

/// \brief A layer image plus the integer-mm affine parameters that decode
/// it.
struct QuantizedLayer {
    LayerImage image;
    double z_zero_mm = 0.0;
    double z_step_mm = 1.0;
};

/// \brief Quantize a baked layer's heights into 16-bit samples plus the
/// affine parameters that decode them, spanning the finite height range
/// (the full [0, 65535] pixel range -- no reserved sentinel value).
/// \detail A NaN (hole) height quantizes to a placeholder 0; a caller
/// needing to round-trip the hole exports the layer's kind mask alongside
/// (see exportMap). Pure.
QuantizedLayer quantizeLayer(MapLayer const& layer);

/// \brief Serialize a manifest to JSON text -- the inverse of
/// parseManifest (angles in degrees, lengths in millimetres).
/// \detail Pure.
std::string serializeManifest(ManifestSpec const& spec);

/// \brief Write a 16-bit grayscale PNG from a layer image -- the inverse
/// of loadHeightmapPng.
/// \throws std::runtime_error on write failure.
void writeHeightmapPng(std::string const& path, LayerImage const& image);

/// \brief Export a baked GameMap to authorable source: one 16-bit PNG per
/// layer plus a JSON manifest, into out_dir as "<name>.json" +
/// "<name>_layerN.png" (a layer with any hole also gets a
/// "<name>_layerN_kind.png" mask -- heights are total, so the mask is the
/// only carrier).
/// \detail The structure and region lists export 1:1 (absolute z/mm,
/// mirror none).
/// \throws std::runtime_error on failure.
void exportMap(GameMap const& map, std::string const& out_dir, std::string const& name);

}  // namespace unbound
