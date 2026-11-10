#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "src/unbound/world/map_sign.hpp"
#include "src/unbound/world/play_bounds.hpp"
#include "src/unbound/world/region.hpp"
#include "src/unbound/world/spawn_zone.hpp"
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

/// \brief A cell's role within its layer.
/// \detail The heightfield stores one horizontal surface per cell; the one
/// thing it cannot express is a NO-SURFACE hole (a gap in a slab). Vertical
/// faces are never cell kinds -- every vertical face in the game is a
/// region's boundary (world/region.hpp), extruded by the renderer from the
/// same analytic curve the sim queries. Layer 0 is always k_surface.
enum class CellKind : std::uint8_t {
    k_surface = 0,  ///< Ordinary horizontal surface at height_m (normal points up).
    k_hole = 1,     ///< NO-SURFACE gap; height_m is NaN.
};

/// \brief One heightmap layer: a regular grid of baked height + normal
/// samples covering the map's full horizontal extent, row-major (y outer, x
/// inner).
/// \detail A single heightmap can't represent multiple floors/overhangs (only
/// one height per (x, y)), so a map is a *list* of layers instead.
struct MapLayer {
    std::uint32_t grid_width = 0;
    std::uint32_t grid_height = 0;
    std::vector<float> heights_m;      // grid_width * grid_height
    std::vector<float> normals_xyz_m;  // 3 floats per cell, same ordering
    std::vector<CellKind> kinds;       // one per cell; empty == all k_surface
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

/// \brief A sun in a map's sky: where it stands and how large it is, in the baked map's frame.
/// \detail `azimuth_rad` is counter-clockwise from +x seen from +z, `elevation_rad` up from the
///   horizon, `diameter_rad` the disc's apparent diameter. Plain data: `saveMap` and `loadMap`
///   keep the three values exactly.
struct SkySun {
    double azimuth_rad = 0.0;
    double elevation_rad = 0.0;
    double diameter_rad = 0.0;
};

/// \brief A map's sky: an optional baked cubemap and what the 3D view draws over it.
/// \detail Six square RGBA8 faces in SDL_GPU layer order +X,-X,+Y,-Y,+Z,-Z, z-up world (+Z face is
///   the zenith). `face_size == 0` means the map has no skybox and `rgba` is empty. `stars` says
///   whether the 3D view draws its fixed star field over this sky; it is true for a default
///   `Skybox` and independent of `face_size`. `saveMap` and `loadMap` keep all three: a loaded
///   map's `skybox.stars` equals the saved map's, with and without faces.
struct Skybox {
    std::uint32_t face_size = 0;
    std::vector<std::uint8_t> rgba;
    bool stars = true;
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
    // unless skybox.stars is false.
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

    // Text signs the 3D view draws, in manifest order; render-only, never in the sim.
    std::vector<MapSign> signs;

    // Per-cell region index (a bake product, not hand-populated): the ascending
    // ids of regions overlapping grid cell c's square live at
    // region_index_ids[region_index_offsets[c] .. region_index_offsets[c+1]).
    // Grid geometry matches every layer's grid -- layers share one
    // width/height/cell size by construction, so layer 0's grid stands for all
    // of them. Empty (offsets size 0) until buildRegionIndex populates it.
    std::vector<std::uint32_t> region_index_offsets;
    std::vector<std::uint32_t> region_index_ids;
};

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

/// \brief Loads a .fpsmap file written by saveMap().
/// \throws std::runtime_error on any read/format error.
/// \todo ISSUE 26-09-06-00 Stale .fpsmap files fail with bad_alloc / read error
GameMap loadMap(std::string const& path);

/// \brief Writes a GameMap to disk in the .fpsmap binary format.
/// \detail Used by map generation tools, not by the running game. Every StructurePrimitive field,
///   including the render-only grid_offset_x/y/z_mm, start_joined and end_joined, and the pipe
///   fields slope, bend_radius_mm and bend_rad, round-trips through saveMap/loadMap; so does every
///   MapSign field (signs follow the objectives in the file), `yaw_rad` absent or present.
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

/// \brief The surface a spawn at world (x, y) should stand on: the climbed ground or a higher
///   structure top.
/// \detail The ground candidate starts at layer-0 terrain (sampleGround). When that height is
///   buried -- it lies inside a solid interval of solidIntervals(map, x, y) at least 1 mm below
///   that interval's top (lower bound absent or at most the height) -- it climbs to the top of
///   that one contiguous solid run; an interval with no top (rock to +infinity) leaves it where it
///   is. Where layer 0 is open (the usual case, and every cave column: the cave floor is the top of
///   the lowest run, with the cavern above it) the ground candidate is layer-0 terrain unchanged,
///   so a spawn under a ceiling stays under it and never lands on the slab above. Where layer 0
///   lies inside a solid region (a solid fill between floor and ceiling under a mountain) it
///   becomes the top of that run, e.g. the upper terrain over the fill. The other candidates are
///   the top of every structure covering (x, y). When (x, y) lies inside a spawn zone that carries
///   a `z_span` (the first such zone in map order, pointInOrOnPlanShape, boundary included for
///   every shape), the result is the highest candidate whose height lies within that span
///   (inclusive); if no candidate does, or no such zone covers (x, y), the highest candidate
///   overall. Box/wedge tops are exact. A tapered box (any top inset non-zero) contributes, at its
///   yaw-local (x, y), the highest local height z in
///   [-half_z, half_z] at which (x, y) lies inside `boxSectionAt(box, z)`: the top z inside the
///   top rectangle (and, under an overhanging side with a negative inset, wherever the point is
///   under the top face), the height where the point meets a sloped side between the top
///   rectangle and the footprint for a positive inset, nothing where no height holds the point; an
///   arc uses its outer shell as a full ring (sweep ignored -- a spawn over a missing top quarter
///   starts at ring height and drops in), a sloped one that ring lifted by slope * local y. A bend
///   likewise uses its outer shell as a full ring around its centreline: where the plan-view
///   point lies within r_out = radius_mm + (arc_concave ? thickness_mm : 0) of the centreline
///   (for a bowl, within r_out of the axis) at a revolution angle in [0, bend_rad], it contributes
///   center_z + sqrt(r_out^2 - e^2), e the in-plane distance from the centreline; nothing
///   elsewhere. Spawn-time only, never the hot path. A frustum (yaw
///   ignored) contributes its top height at (x, y), with rho the horizontal distance from its axis:
///   the flat top (center_z + half_z) when rho <= top_radius_mm; the conical side's height
///   `center_z - half_z + (radius_mm - rho) / (radius_mm - top_radius_mm) * 2 half_z` when
///   top_radius_mm < rho <= radius_mm (only possible when the bottom is the wider end); nothing
///   beyond. A sphere contributes `center_z + sqrt(R^2 - rho^2)` for rho <= R, nothing beyond.
/// \pre Every tapered box in `map.structures` (boxIsTapered) has `half_z_mm > 0` (boxSectionAt
/// divides by it; the bake
///   guarantees it through boxShapeValid). A plain box has no such requirement.
/// \todo ISSUE 26-07-31-03 Fix spawnSurfaceHeight for upper ledges and partial arcs
MilliMeterF64 spawnSurfaceHeight(GameMap const& map, MilliMeterF64 x_mm, MilliMeterF64 y_mm);

/// \brief How far below the top of a solid run a height must lie to count as buried in it, in
///   millimetres: `spawnSurfaceHeight`'s climb rule, and the tolerance within which a spawn
///   surface counts as layer 0's own.
inline constexpr double k_buried_tolerance_mm = 1.0;

}  // namespace unbound
