#pragma once

// Torque's TerrainBlock::getHeight rule (docs/ISSUES.md "Tribes 2 terrain is
// faceted"): a heightfield square is two triangles, not a flat cell -- the
// diagonal is chosen per square to best match the four corner heights, and
// height is linearly interpolated within whichever triangle a query point
// falls into. Every heightfield reader (the sim's ground query, the render
// mesh) shares this leaf so both cut the same squares the same way from the
// same stored samples -- no other place in the game decides a diagonal.
//
// Pure math, no map_data.hpp dependency: corner heights come in as plain
// doubles (any unit, since only relative deviation and linear blends are
// computed), so this sits below world/map_data.hpp and can be shared by
// world/map_data.cpp, world/volume_sample.cpp and render/terrain_mesh.cpp
// without an include cycle.

namespace unbound {

/// \brief True when a heightfield square's least-deviation diagonal runs
/// bottom-left -> top-right (Torque's "Split45"), false when it runs
/// bottom-right -> top-left ("Split135").
/// \detail This is Torque's own leaf rule, confirmed against the engine
/// source (`TerrainFile::_buildGridMap`), not an approximation of it: with
/// corners named `h0`=`z_bl`, `h1`=`z_br`, `h2`=`z_tl`, `h3`=`z_tr`,
/// `split45 = d1 < d2` where `d1 = |h0 - h3|` (the Split45 diagonal's own
/// two endpoints) and `d2 = |h1 - h2|` (the Split135 diagonal's own two
/// endpoints) -- the diagonal whose own endpoint heights are closer
/// together, i.e. the one leaving the LESS visible crease, is picked.
/// Split45 wins strictly (`<`, ties keep Split135, so an exactly-planar
/// square is deterministic one way). NaN-safe: a NaN corner makes both
/// comparisons false (IEEE comparisons against NaN are always false), so a
/// legacy hole corner (world/map_data.hpp CellKind::k_hole) deterministically
/// falls back to Split135 rather than propagating NaN or being
/// indeterminate. Pure function of the four corner heights only.
[[nodiscard]] bool terrainSquareSplit45(double z_bl, double z_br, double z_tl, double z_tr);

/// \brief Barycentric weight of each of a heightfield square's four corners
/// at fractional position (xp, yp) in [0, 1] x [0, 1], for the two-triangle
/// interpolation `split45` selects.
/// \pre `xp` and `yp` are each in [0, 1] (the fractional position within the
/// square; a caller sampling outside the square's own cell has a bug
/// upstream of this call, e.g. in its own gridAxis-style clamp).
/// \detail Exactly one of the four weights is always precisely 0.0 -- the
/// corner that is NOT a vertex of the (xp, yp)-containing triangle -- and the
/// other three sum to 1 and are each in [0, 1], a genuine barycentric blend
/// (never an extrapolation) for (xp, yp) inside the unit square. Callers
/// building a value from these weights (terrainSquareBlend) must skip any
/// exactly-0.0-weight corner rather than fold it into a generic 4-term sum:
/// IEEE `0.0 * NaN` is NaN, not 0, so a naive full-weighted-sum would still
/// poison a finite result with a legacy NaN (hole) corner this weighting
/// deliberately excludes. Pure function of (split45, xp, yp) only.
struct TerrainSquareWeights {
    double bl = 0.0;
    double br = 0.0;
    double tl = 0.0;
    double tr = 0.0;
};
[[nodiscard]] TerrainSquareWeights terrainSquareWeights(bool split45, double xp, double yp);

/// \brief Blends one scalar carried at each of a heightfield square's four
/// corners (a height, or one component of a normal) with `weights`.
/// \pre `weights`' four members already sum to 1 (as terrainSquareWeights
/// produces); this does not renormalize, so a caller-built `weights` that
/// does not sum to 1 silently yields a scaled/skewed blend, not an error.
/// \detail Skips any corner whose weight is exactly 0.0 instead of adding
/// `0.0 * value` (see TerrainSquareWeights) -- the property that makes this
/// NaN-safe against a zero-weight legacy hole corner.
[[nodiscard]] double terrainSquareBlend(TerrainSquareWeights const& weights, double bl, double br,
                                        double tl, double tr);

}  // namespace unbound
