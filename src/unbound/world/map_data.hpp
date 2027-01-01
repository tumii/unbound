/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "src/unbound/world/map_callout.hpp"
#include "src/unbound/world/map_feature.hpp"
#include "src/unbound/world/map_flag_modes.hpp"
#include "src/unbound/world/map_sign.hpp"
#include "src/unbound/world/play_bounds.hpp"
#include "src/unbound/world/region.hpp"
#include "src/unbound/world/spawn_zone.hpp"
#include "src/unbound/world/structure_grid.hpp"
#include "src/unbound/world/terrain_paint.hpp"
#include "unbound/common/units.hpp"
#include "unbound/structure/layer_style.hpp"
#include "unbound/structure/structure_primitive.hpp"

namespace unbound {

/// \brief Ground height + the unit vector perpendicular to the ground at a
/// sample point.
/// \detail Baked into the map file ahead of time so actors (ego, vehicles,
/// bouncing objects) never need to search for or compute their nearest
/// surface at runtime. Height is typed (the physics interface); the normal
/// stays a plain unit vector.
struct GroundSample {
    MilliMeterF64 height_mm = 0.0 * mm;
    double normal_x = 0.0;
    double normal_y = 0.0;
    double normal_z = 1.0;
};

/// \brief One heightmap layer: a regular grid of baked height + normal
/// samples covering the map's full horizontal extent, row-major (y outer, x
/// inner).
/// \detail A single heightmap can't represent multiple floors/overhangs (only
/// one height per (x, y)), so a map is a *list* of layers instead. Every sample is a surface, and
/// every height is finite: loadMap rejects a file holding a non-finite one, and the column queries
/// (world/volume_sample.hpp), clearanceAlong, pinchDepth and quantizeLayer take finite heights as a
/// precondition. Where a slab ends is said by `pair_bounded` and by regions, never per sample;
/// every vertical face is a region's boundary (world/region.hpp).
struct MapLayer {
    std::uint32_t grid_width = 0;
    std::uint32_t grid_height = 0;
    std::vector<float> heights_m;      // grid_width * grid_height
    std::vector<float> normals_xyz_m;  // 3 floats per cell, same ordering
    LayerStyle style;  // per-layer draw style; defaults = the unstyled look (layer_style.hpp)

    /// \brief On a ceiling layer (odd index i) that has a layer i + 1 above it: the slab between
    ///   the two exists only inside the footprints of this pair's footprint regions.
    /// \detail The pair's footprint regions are the regions with sign k_solid, extent k_layer_gap
    ///   and base_layer == i; a column is inside when it lies in the plan shape of at least one of
    ///   them (pointInPlanShape's rule per shape). Outside, neither layer bounds anything, whatever
    ///   its samples hold; a bounded pair without a footprint region exists nowhere. Outside the
    ///   map's extent the layer heights and the candidate footprints are those of the nearest
    ///   border column, and the point itself is tested against their shapes, so the pair is
    ///   present there where the point lies in a footprint indexed at that border column. The
    ///   border is a vertical face: the footprint region's boundary, from layer i's height to layer
    ///   i + 1's at each boundary point. Heights are interpolated per grid cell, so the two layers'
    ///   samples must be authored on every cell a footprint touches. Ignored on layer 0, on even
    ///   layers and on a ceiling layer without a layer above. Saved in the map file.
    bool pair_bounded = false;
};

/// \brief The colour of a sun whose manifest gives none (r, g, b in 0..1).
inline constexpr std::array<float, 3> k_default_sun_color = {1.0f, 0.96f, 0.84f};

/// \brief The light source in a map's sky: where it stands, how large its disc is, its colour and
///   how much light it gives, in the baked map's frame.
/// \detail `azimuth_rad` is counter-clockwise from +x seen from +z, `elevation_rad` up from the
///   horizon, `diameter_rad` the disc's apparent diameter (0: no disc is drawn; the light is
///   unchanged). `color` (r, g, b in 0..1) is the disc's colour and the key light's tint.
///   `intensity` is the key light's level and `ambient` the ambient light's level, both >= 0,
///   where 1 is the level of a map without a sun. Plain data: `saveMap` and `loadMap` keep every
///   field exactly.
struct SkySun {
    double azimuth_rad = 0.0;
    double elevation_rad = 0.0;
    double diameter_rad = 0.0;
    std::array<float, 3> color = k_default_sun_color;
    float intensity = 1.0f;
    float ambient = 1.0f;
};

/// \brief A map's sky: an optional baked cubemap and what the 3D view draws over it.
/// \detail Six square RGBA8 faces in SDL_GPU layer order +X,-X,+Y,-Y,+Z,-Z, z-up world (+Z face is
///   the zenith). `face_size == 0` means the map has no skybox and `rgba` is empty. `stars` is
///   the level of the star field the 3D view draws over this sky, in [0, 1]: 0 draws none, 1 the
///   full field. It is 1 for a default `Skybox` and independent of `face_size`. `saveMap` and
///   `loadMap` keep it exactly, with and without faces.
struct Skybox {
    std::uint32_t face_size = 0;
    std::vector<std::uint8_t> rgba;
    float stars = 1.0f;
    /// The map's sun, if it has one. Independent of `stars`; `saveMap` and `loadMap` keep its
    /// presence and its values, with and without faces.
    std::optional<SkySun> sun;
};

/// \brief An entire map: physical extent + one or more height layers + the
/// structure primitives (verticals/overhangs the single-valued heightfield
/// cannot hold).
/// \todo ISSUE 26-07-20-01 Structure primitives: 3-axis orientation and prefabs
struct GameMap {
    double width_m = 0.0;
    double depth_m = 0.0;
    double cell_size_m = 0.0;
    std::vector<MapLayer> layers;
    std::vector<StructurePrimitive> structures;
    Skybox skybox;

    // Render-only: when set, the 3D sky is this one colour (no stars, no skybox). Not part of the
    // map file format: loadMap leaves it empty, so every loaded map draws its skybox, and its stars
    // unless skybox.stars is 0.
    std::optional<LayerRgba> sky_color;

    // Absent = the whole extent (see effectivePlayBounds); bounds_style is read by render only.
    std::optional<PlayBoundsMm> play_bounds;
    BoundsStyle bounds_style;

    // The map's default style for structures without their own colour keys;
    // read by render (as the value bakeMap resolved into every
    // StructurePrimitive::style) and by exportMap only.
    StructureStyle structure_style;

    std::vector<Region> regions;
    std::vector<RegionPoint> region_points;  // shared vertex pool for polygon footprints

    // Map-side mode data: where each team may spawn (empty = no opinion, the
    // player's picked point stands), the named capturable areas a mode can hand between teams
    // (empty = none authored), and where a mode's objectives stand.
    std::vector<SpawnZone> spawn_zones;
    std::vector<MapZone> zones;
    std::vector<MapObjective> objectives;
    // The flag layouts this map offers to modes (world/map_flag_modes.hpp); default none.
    MapFlagModes flag_modes;
    /// \brief The ground layer spawns start from (spawnSurfaceHeight).
    /// \detail Absent: layer 0. bakeMap always sets it (the manifest's "spawn_layer", else
    ///   upmostGroundLayer). When set it is even and below layers.size(); loadMap rejects a file
    ///   that breaks this. Round-trips through saveMap/loadMap, absent included.
    std::optional<std::uint32_t> spawn_layer;
    /// \brief The ground layer the height-shade overview reads (overviewSurfaceHeight).
    /// \detail Absent: defaultOverviewLayer falls back to spawn_layer, else 0. bakeMap always sets
    ///   it (the manifest's "overview_layer", else the spawn layer folded up past closed ground
    ///   layers). Same validity and round-trip as spawn_layer.
    std::optional<std::uint32_t> overview_layer;

    // Text signs the 3D view draws, in manifest order; render-only, never in the sim.
    std::vector<MapSign> signs;

    // Terrain paints the 3D terrain pass draws, in manifest order; render-only, never in the sim.
    std::vector<TerrainPaint> terrain_paints;

    // Named callout areas in manifest order (world/map_callout.hpp); empty = the nine default
    // compass cells (world/callout_area.hpp). Never read by the sim or render.
    std::vector<MapCallout> callouts;

    // Unstructured terrain pieces in bake order (world/map_feature.hpp), each a run of
    // `structures`; the structures inside the runs, and only those, have surface k_unstructured
    // (mapFeaturesError). Empty when the map has none.
    std::vector<MapFeature> features;

    // Per-cell region index (a bake product, not hand-populated): the ascending
    // ids of regions overlapping grid cell c's square live at
    // region_index_ids[region_index_offsets[c] .. region_index_offsets[c+1]).
    // Grid geometry matches every layer's grid -- layers share one
    // width/height/cell size by construction, so layer 0's grid stands for all
    // of them. Empty (offsets size 0) until buildRegionIndex populates it.
    std::vector<std::uint32_t> region_index_offsets;
    std::vector<std::uint32_t> region_index_ids;

    // Structure broad phase (world/structure_grid.hpp): built by loadMap from `structures`, not
    // part of the .map.ubd file. Code that changes `structures` afterwards rebuilds it
    // (buildStructureGrid) or leaves it not covering, and every consumer then visits every
    // structure. Empty in a default or hand-built map.
    StructureGrid structure_grid;
};

/// \brief The highest even layer index below map.layers.size(): the upmost ground layer.
/// \detail 1 layer gives 0, 2 layers (a floor and a lone ceiling) give 0, 3 give 2, 5 give 4.
///   Pure.
/// \pre map.layers is non-empty (undefined otherwise).
[[nodiscard]] std::uint32_t upmostGroundLayer(GameMap const& map);

/// \brief The area suits are confined to: `map.play_bounds` when set (rectangle or circle), else
///   the map's own extent as a rectangle `[-width_m*500, +width_m*500] x [-depth_m*500,
///   +depth_m*500]` (mm).
/// \detail Pure. A map with width_m == depth_m == 0 (a bare default GameMap) yields the
///   degenerate {0, 0, 0, 0}; callers that step such a map already clamp every body to the origin.
[[nodiscard]] PlayBoundsMm effectivePlayBounds(GameMap const& map);

/// \brief Axis-aligned bounding box (world millimetres) of a region's
/// plan-view shape.
/// \detail Exact for k_circle/k_wall/k_polygon (their true footprint
/// extent), not a further approximation -- the conservative step is using
/// this box in place of the exact shape when testing cell overlap
/// (buildRegionIndex).
struct RegionAabbMm {
    double min_x_mm = 0.0;
    double max_x_mm = 0.0;
    double min_y_mm = 0.0;
    double max_y_mm = 0.0;
};

/// \brief Axis-aligned bounding box of a bare footprint shape.
[[nodiscard]] RegionAabbMm planShapeAabbMm(PlanShape const& shape,
                                           std::vector<RegionPoint> const& points);

/// \brief Axis-aligned bounding box of `region`'s footprint.
[[nodiscard]] RegionAabbMm regionAabbMm(Region const& region,
                                        std::vector<RegionPoint> const& points);

/// \brief A footprint's representative interior point: a circle's center, a
/// wall segment's midpoint, a polygon's vertex average.
/// \detail Inside the footprint for every shape a bake accepts (map_compile
/// validates that it is, so a spawn resolved to an anchor really lands in
/// its zone).
[[nodiscard]] RegionPoint planShapeAnchorMm(PlanShape const& shape,
                                            std::vector<RegionPoint> const& points);

/// \brief Rebuilds `map->region_index_offsets`/`region_index_ids` from
/// `map->regions` (and `region_points`) against layer 0's grid.
/// \detail Lattice vertex (ix, iy) stands for its square: centre (ix * cell_mm - width_m * 500,
/// iy * cell_mm - depth_m * 500), half side cell_mm / 2. A region is listed at a vertex when its
/// regionAabbMm overlaps that square and, for an interior vertex (0 < ix < grid_width - 1 and
/// 0 < iy < grid_height - 1), its plan shape reaches the square grown by 1 mm on every side
/// (circle: centre within radius of it; wall: segment within half width of it; polygon: a vertex
/// inside it, a corner of it inside or on the polygon, or an edge crossing one of its edges).
/// Border vertices list every region whose AABB overlaps their square. Superset of the exact
/// overlap: every region whose shape meets a vertex's square is listed there. Ids ascending
/// per vertex. A map without layers gets a single 0 offset.
/// \pre Call after mutating regions/region_points; `map` is non-null.
/// map_compile and testing/map_fixtures.hpp both do.
void buildRegionIndex(GameMap* map);

/// \brief The .map.ubd layout version saveMap writes right after the 8-byte magic and loadMap
///   requires. Bumped by hand with every change to the file layout, by adding 0x10000.
/// \detail The low 16 bits stay 0x4D56, so the word's first byte (read little-endian) is 0x56 and
///   its second 0x4D. A file without the version word had its flag-modes byte (0 to 3) and a
///   spawn-layer presence byte (0 or 1) there, so no such file matches any version.
inline constexpr std::uint32_t k_map_format_version = 0x0003'4D56;

/// \brief How to rebuild the baked maps after a format change; ends every format-version
///   mismatch message and the map-load failure hints.
inline constexpr char k_map_rebake_hint[] =
    "Rebake the maps: `bazel build //...` (the maps are baked into the binary's runfiles)";

/// \brief Loads a .map.ubd file written by saveMap().
/// \detail A layer round-trips as its grid size, heights, normals, style and `pair_bounded`, each
///   bit for bit. A file whose layout changed without a k_map_format_version bump fails to load or
///   yields a wrong map. `structure_grid` is `buildStructureGrid(structures)`, so it covers the
///   loaded structures. `flag_modes` round-trips with saveMap; its byte follows the 8-byte magic
///   and the uint32 format version. `spawn_layer` and `overview_layer` round-trip with saveMap,
///   absent included. `region_index_offsets` and `region_index_ids` come back exactly as saveMap
///   wrote them; loadMap never rebuilds them. A baked map (bakeMap runs buildRegionIndex) therefore
///   loads with its index built; a map saved with an empty or stale index loads with that index,
///   and a caller must run buildRegionIndex before topSurfaceHeight or any other index reader.
/// \throws std::runtime_error on any read/format error. Throws when a layer height is not finite
///   (NaN, +infinity or -infinity); that message contains "non-finite height", the layer index and
///   the sample index. Throws when a callout's name count exceeds k_max_callout_name_bytes or its
///   vertex count exceeds k_max_callout_vertices. Throws on:
///   - a structure kind byte that is no StructureKind: message contains "unknown structure kind";
///   - a zone kind byte that is no MapZoneKind (>= k_map_zone_kind_count): "unknown zone kind";
///   - a structure surface byte that is no StructureSurface: "unknown structure surface";
///   - a feature count greater than the structure count (checked before reading the features):
///     "bad feature";
///   - a feature look byte that is no FeatureLook: "unknown feature look";
///   - mapFeaturesError(map) set once the features are read: "bad feature", followed by that
///     message.
///   Throws when the uint32 after the magic is not k_map_format_version (a stale or foreign file,
///   checked before anything else is read): the message contains "map format version", both
///   versions and k_map_rebake_hint.
///   Throws when the flag-modes byte has a bit above bit 1 set: message contains "unknown flag
///   modes".
///   Throws when a layer-key presence byte is neither 0 nor 1: message contains "bad layer key".
///   Throws when a present spawn_layer is odd or >= the layer count: "bad spawn layer"; the same
///   for overview_layer: "bad overview layer" (checked once the layers are read).
///   Throws when a structure's `style.outline_spawn_zone` is below k_no_outline_spawn_zone or not
///   below the spawn zone count: "bad outline spawn zone" (checked once the spawn zones are read).
GameMap loadMap(std::string const& path);

/// \brief Drops the skybox's cube-face pixels from `map`, for a copy nothing renders.
/// \detail Sets `skybox.face_size` to 0 and releases `skybox.rgba`, so the map reads as one with
///   no baked cubemap; `skybox.stars`, `skybox.sun` and every other field are kept. Only the 3D
///   sky reads the pixels, so a server's or a predicting client's copy can drop them.
void dropSkyboxPixels(GameMap& map);

/// \brief The flag modes of the map file at `path`, read from the file's head alone: what
///   loadMap(path).flag_modes would be, without reading the rest.
/// \detail Throws std::runtime_error as loadMap does for a file it cannot open, a bad magic, a
///   format-version mismatch or an unknown flag-modes byte; a file whose later content is broken
///   is not noticed.
[[nodiscard]] MapFlagModes loadMapFlagModes(std::string const& path);

/// \brief Why `map.features` and the structures' surfaces disagree; std::nullopt when they agree.
/// \detail With n = map.structures.size(), they agree when all four rules hold:
///   1. every feature has structure_count >= 1 and first_structure + structure_count <= n (the sum
///      taken in 64 bits, so first_structure = UINT32_MAX with structure_count 2 breaks it);
///   2. every feature after the first has first_structure >= the previous feature's
///      first_structure + structure_count: runs ascend and do not overlap (touching runs agree);
///   3. every structure inside a run has surface k_unstructured;
///   4. every structure with surface k_unstructured lies inside a run.
///   Rules 1 and 2 are checked feature by feature in index order, then rules 3 and 4 structure by
///   structure in index order. The first break gives a non-empty message naming the feature or
///   structure index. A map with no features and no unstructured structure agrees. Pure.
[[nodiscard]] std::optional<std::string> mapFeaturesError(GameMap const& map);

/// \brief Writes a GameMap to disk in the .map.ubd binary format.
/// \detail Used by map generation tools, not by the running game. Every StructurePrimitive field,
///   including the render-only grid_offset_x/y/z_mm, start_joined and end_joined, and the pipe
///   fields slope, bend_radius_mm and bend_rad, round-trips through saveMap/loadMap, its style's
///   `outline_spawn_zone` included (written as an int32 directly after the structure's outline
///   colour; `structure_style` and the regions' styles are written without theirs, so they load
///   with k_no_outline_spawn_zone); so does every MapObjective field, `zone_index` included
///   (written directly after `team_id`); so does every MapSign field (signs follow the objectives
///   in the file), `yaw_rad` absent or present; so does every TerrainPaint field (paints follow
///   the signs); so does every MapCallout field (callouts follow the terrain paints). Every
///   StructurePrimitive field round-trips, `surface` included, and every MapFeature field (the
///   features follow the callouts). Enum fields (kind, surface, look) are written as their byte
///   values and features as they are, so a map with an out-of-range enum value or with features
///   that break mapFeaturesError is written unchecked; loadMap rejects such a file. A layer
///   round-trips as its grid size, heights, normals, style and `pair_bounded`, each bit for bit.
///   Heights are written as they are, a non-finite one included; loadMap rejects such a file.
///   `structure_grid` is not written: the bytes are those of the same map with a default grid.
///   `flag_modes` is written as flagModesByte directly after the 8-byte magic and
///   k_map_format_version. `spawn_layer` and `overview_layer` are written directly after the
///   flag-modes byte, each as a uint8 presence flag and, when present, a uint32. Both round-trip,
///   absent included. A value that loadMap would reject is written unchecked.
void saveMap(GameMap const& map, std::string const& path);

/// \brief Samples layer 0's height and normal at world (x, y), given in
/// millimeters.
/// \detail World (0, 0) is the map's horizontal center; out-of-range
/// coordinates clamp to the map edge. Within a cell, height and normal are
/// linearly interpolated on Torque's two-triangle-per-square rule (world/
/// terrain_square.hpp `terrainSquareSplit45`/`terrainSquareWeights`): the cell's least-deviation
/// diagonal picks which of its two triangles (x, y) falls in, and the
/// result is the linear blend of that triangle's three corners -- never a
/// smooth bilinear blend of all four, and never a single flat cell height.
GroundSample sampleGround(GameMap const& map, MilliMeterF64 x_mm, MilliMeterF64 y_mm);

}  // namespace unbound
