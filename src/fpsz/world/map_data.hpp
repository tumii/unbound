#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "src/fpsz/core/units.hpp"
#include "src/fpsz/world/structure_primitive.hpp"

namespace fpsz {

// Ground height + the unit vector perpendicular to the ground at a
// sample point. Baked into the map file ahead of time so actors (ego,
// vehicles, bouncing objects) never need to search for or compute their
// nearest surface at runtime. Height is typed (the physics interface);
// the normal stays a plain unit vector.
struct GroundSample {
    MilliMeterF64 height_mm = 0.0 * mm;
    double normal_x = 0.0;
    double normal_y = 0.0;
    double normal_z = 1.0;
};

// A cell's role within its layer. The heightfield stores one horizontal surface
// per cell; the one thing it cannot express is a NO-SURFACE hole (a gap in a
// slab). Vertical faces are not cell kinds -- they are WallCell records, so a
// cell's normal always means its surface normal. Layer 0 is always k_surface.
enum class CellKind : std::uint8_t {
    k_surface = 0,  // ordinary horizontal surface at height_m (normal points up)
    k_hole = 1,     // NO-SURFACE gap; height_m is NaN
};

// One vertical face lining an opening (the skiable side of a shaft), held in a
// sparse list rather than in the cell grid so a rim cell keeps BOTH its walkable
// top and its wall.
//
// A record is self-contained -- cell, span and normal are the whole face, so
// nothing has to be inferred from a paired cell on a neighbouring layer -- and
// carries a full three-component normal rather than an assumed-horizontal pair,
// so a non-vertical face costs no format change.
//
// Invariant the sim relies on: `normal` is a unit vector with `normal_z == 0`.
// map_compile enforces it; layer_contact's plane solve and its cell-boundary
// offset would silently flatten a tilted one.
struct WallCell {
    std::uint32_t cell = 0;  // row-major index into the owning layer's grid
    float bottom_m = 0.0f;   // lower end of the face's vertical span
    float top_m = 0.0f;      // upper end
    float normal_x = 1.0f;   // outward unit normal, pointing into the opening
    float normal_y = 0.0f;
    float normal_z = 0.0f;
};

// One heightmap layer: a regular grid of baked height + normal samples
// covering the map's full horizontal extent, row-major (y outer, x
// inner). A single heightmap can't represent multiple floors/overhangs
// (only one height per (x, y)), so a map is a *list* of layers instead.
struct MapLayer {
    std::uint32_t grid_width = 0;
    std::uint32_t grid_height = 0;
    std::vector<float> heights_m;      // grid_width * grid_height
    std::vector<float> normals_xyz_m;  // 3 floats per cell, same ordering
    std::vector<CellKind> kinds;       // one per cell; empty == all k_surface
    std::vector<WallCell> walls;       // sorted ascending by cell, one per cell
};

// The wall face at `cell` on `layer`, or nullptr where it has none. Binary
// search over the sorted record list -- the sim probes this per column per tick.
[[nodiscard]] WallCell const* findWallCell(MapLayer const& layer, std::uint32_t cell);

// An entire map: physical extent + one or more height layers + the structure
// primitives (verticals/overhangs the single-valued heightfield cannot hold).
struct GameMap {
    double width_m = 0.0;
    double depth_m = 0.0;
    double cell_size_m = 0.0;
    std::vector<MapLayer> layers;
    std::vector<StructurePrimitive> structures;
};

// Loads a .fpsmap file written by SaveMap(). Throws std::runtime_error on
// any read/format error.
GameMap loadMap(std::string const& path);

// Writes a GameMap to disk in the .fpsmap binary format. Used by map
// generation tools, not by the running game.
void saveMap(GameMap const& map, std::string const& path);

// Bilinear-samples layer 0's height and normal at world (x, y), given in
// millimeters. World (0, 0) is the map's horizontal center; out-of-range
// coordinates clamp to the map edge.
GroundSample sampleGround(GameMap const& map, MilliMeterF64 x_mm, MilliMeterF64 y_mm);

// Highest surface a spawn at world (x, y) should stand on: layer-0 terrain or
// the top of any structure covering that point, whichever is higher. The
// highest surface always wins -- a spot under a roof cannot be spawned on,
// pick an uncovered one. Box/wedge tops are exact; an arc uses its outer
// shell as a full ring (sweep ignored -- a spawn over a missing top quarter
// starts at ring height and drops in). Spawn-time only, never the hot path.
MilliMeterF64 spawnSurfaceHeight(GameMap const& map, MilliMeterF64 x_mm, MilliMeterF64 y_mm);

}  // namespace fpsz
