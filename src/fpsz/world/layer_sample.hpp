#pragma once

#include <cstddef>
#include <optional>
#include <vector>

#include "src/fpsz/core/units.hpp"
#include "src/fpsz/world/map_data.hpp"

namespace fpsz {

// One horizontal surface a map layer presents over a sampled world column, read
// straight from the baked cells. Normals are the baked values -- never
// recomputed here.
struct LayerFace {
    std::size_t layer = 0;
    MilliMeterF64 height_mm = 0.0 * mm;
    double normal_x = 0.0;
    double normal_y = 0.0;
    double normal_z = 1.0;
};

// One vertical face a layer's WallCell records present over a sampled column:
// the span [`bottom_mm`, `top_mm`] carrying the baked normal, constant along it.
struct WallFace {
    std::size_t layer = 0;
    MilliMeterF64 bottom_mm = 0.0 * mm;
    MilliMeterF64 top_mm = 0.0 * mm;
    double normal_x = 1.0;
    double normal_y = 0.0;
    double normal_z = 0.0;
};

// The horizontal surface layer `layer_index` presents at world (x, y) in
// millimeters, or nullopt where it has none. World (0, 0) is the map's
// horizontal center and out-of-range coordinates clamp to the map edge, exactly
// as sampleGround does.
//
// Interpolation contract: four k_surface neighbours bilinearly blend, a quad
// holding any hole falls back to the nearest cell alone -- a NO-SURFACE hole has
// no height to blend. A shaft's rim cell is an ordinary surface (its wall is a
// separate record), so it both blends with its solid neighbours and stands on
// its own over the half cell it owns toward the opening. Layer 0 is all-surface
// by the format's guarantee, so it always takes the blend and reproduces
// sampleGround bit for bit.
//
// A non-finite height is no face, so a hole's NaN never escapes.
std::optional<LayerFace> sampleLayerFace(GameMap const& map, std::size_t layer_index,
                                         MilliMeterF64 x_mm, MilliMeterF64 y_mm);

// The wall face layer `layer_index` presents at world (x, y), or nullopt where
// that layer has no record at the nearest column. Walls are per-column, not
// interpolated: the column owning the queried point (round-half-up nearest, the
// same rule sampleFootprintWalls applies) answers alone.
std::optional<WallFace> sampleLayerWall(GameMap const& map, std::size_t layer_index,
                                        MilliMeterF64 x_mm, MilliMeterF64 y_mm);

// The faces bounding the gap one world column offers a body at z, plus the wall
// spanning z (the lowest, on the z where two stacked wall segments meet).
// Motion direction is not a parameter -- both faces are returned, so the caller
// picks by its own velocity.
//
// `support` is the face BEARING the body, taken in this order: `bearing_layer`'s
// face if the caller named one, else the lowest face within `rest_tolerance_mm`
// of z (the face the body is standing on), else the highest below z, else -- when
// the body is under every face in the column -- the lowest above it, the one it
// is penetrating and will be pushed out onto. `ceiling` is the lowest face at or
// above the support, never the support itself.
//
// `rest_tolerance_mm` is the half-width of the band around z that counts as
// standing on a face. A resting body's z is a whole millimetre (the
// authoritative fixed-point grid) while a face's height is continuous, so a body
// standing on a face sits a rounded fraction of a millimetre either side of it;
// without the band a face a hair above z classifies as a ceiling and the layer
// beneath it becomes the support, which drops the body through the surface it is
// standing on. Pass the same tolerance the caller uses to call a body grounded.
//
// `bearing_layer` is the layer already bearing the body, when the caller knows
// one. Its face bears the body at this column whatever its height, so a body
// carried onto a column where that surface has RISEN keeps standing on it and is
// snapped up, exactly as a single-layer heightfield has always behaved. Without
// it a body walking uphill -- whose z is momentarily below the surface it stands
// on -- classifies as being under the slab, and the layer beneath becomes its
// support: the body is then pushed a full body height under the ground it was
// walking on. Only ever a query about the SAME column's layers, so the result
// stays a pure function of (map, position, hint).
//
// Anchoring the ceiling to the support rather than to z is what makes a closing
// cavern hold: where a ceiling has descended onto its floor the two faces
// coincide, `support` takes the lower layer and `ceiling` the upper one, and the
// pair survives the body sitting a rounded millimetre either side of both. A
// ceiling can therefore be below the body -- that is the map saying the body is
// inside solid geometry, not a contradiction.
//
// Geometry only: whether a face actually supports the body (walk vs ski,
// hysteresis, push-out) is the sim's classification job, the same split
// classifyStructureSupport draws. Pure -- a function of (map, position) only.
struct ColumnSample {
    std::optional<LayerFace> support;
    std::optional<LayerFace> ceiling;
    std::optional<WallFace> wall;
};

ColumnSample sampleColumn(GameMap const& map, MilliMeterF64 x_mm, MilliMeterF64 y_mm,
                          MilliMeterF64 z_mm, MilliMeterF64 rest_tolerance_mm = 0.0 * mm,
                          std::optional<std::size_t> bearing_layer = std::nullopt);

// One wall face found by sampleFootprintWalls, tagged with the world-space
// position of the grid lattice point (see MapLayer) it was read from -- the
// caller needs that position to test a body's actual distance to the face
// plane, since the probe only proves the column and z-span overlap the
// footprint, not exact contact. `column_x_mm`/`column_y_mm` are the lattice
// point itself, not the shaft rim boundary the wall physically sits on;
// sub-cell placement is a Phase 3 decision, not this probe's.
struct FootprintWallHit {
    WallFace face;
    MilliMeterF64 column_x_mm = 0.0 * mm;
    MilliMeterF64 column_y_mm = 0.0 * mm;
};

// Every wall face a circular footprint can touch: columns within `radius_mm`
// of world (x_mm, y_mm) whose wall z-span [bottom_mm, top_mm] overlaps the
// body's own [z_bottom_mm, z_top_mm] (closed on both ends, as sampleColumn's
// wall test already is; callers must pass z_bottom_mm <= z_top_mm). The
// footprint-aware counterpart to sampleColumn's single-column wall lookup: a
// body standing over a shaft's hole is on the k_hole column and reports no
// wall from sampleColumn, but its capsule radius can still touch the rim
// columns around it -- this reaches those.
//
// Footprint rule: each grid lattice point owns the square of world space
// nearest to it (half a cell wide, the same round-half-up nearest-column rule
// sampleLayerFace's own quad fallback uses); the visited set is every column
// whose square overlaps [x-r, x+r] x [y-r, y+r], i.e. the AABB of that square,
// not the exact circle -- the four corners outside the true circle can still
// be visited. A corner false-positive still needs a genuine wall cell with
// real z-overlap to produce a hit, so the only cost is a few wasted lookups,
// never a phantom face. radius_mm == 0.0 degenerates to the single nearest
// column to (x_mm, y_mm).
//
// Dedupe rule: at most one hit per (column, layer), since a layer holds at
// most one WallCell per cell. Two columns that are genuinely different wall
// cells (e.g. two rim cells ringing the same shaft) each produce their own
// hit; that is correct multiplicity, not a duplicate.
//
// Order: layers ascending by index, then rows then columns ascending
// (row-major, matching MapLayer's own storage) -- a pure function of (map,
// footprint), so the same input always yields the same sequence.
//
// Returns by value, reserved once to the visited column x layer count before
// the scan, so a call costs one allocation -- the same shape of answer
// queryStructureContacts already returns for structure geometry. A
// caller-owned reusable buffer would only save that one allocation; not worth
// the extra parameter until profiling says otherwise.
//
// Geometry only, like sampleColumn: whether a returned face actually supports
// or grabs the body is the sim's classification job (Phase 3), not this
// probe's. Pure -- a function of (map, footprint) only.
std::vector<FootprintWallHit> sampleFootprintWalls(GameMap const& map, MilliMeterF64 x_mm,
                                                   MilliMeterF64 y_mm, MilliMeterF64 radius_mm,
                                                   MilliMeterF64 z_bottom_mm,
                                                   MilliMeterF64 z_top_mm);

}  // namespace fpsz
