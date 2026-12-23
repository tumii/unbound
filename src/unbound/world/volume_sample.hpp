/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>
#include <optional>
#include <span>
#include <vector>

#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/plan_shape.hpp"
#include "unbound/common/units.hpp"

namespace unbound {

/// \brief Which analytic surface produced a solid-interval bound or a
/// bearing face: a layer's baked heightfield, or a region's boundary.
/// \detail `index` is the layer index or the GameMap::regions[] index, per
/// `origin`. A region's top vs. bottom bound is not distinguished here --
/// the bound's own normal_z sign (+1 upper/standable, -1 lower/ceiling)
/// already says which, and a region never contributes more than one bound
/// of each polarity to a given column.
enum class FaceOrigin : std::uint8_t {
    k_layer = 0,
    k_region = 1,
};

/// \brief Identifies one analytic face: which kind produced it (FaceOrigin)
/// plus its index into that kind's own array.
struct FaceId {
    FaceOrigin origin = FaceOrigin::k_layer;
    std::uint32_t index = 0;

    friend bool operator==(FaceId const&, FaceId const&) = default;
};

/// \brief A layer's own horizontal surface at one world column: triangle-
/// interpolated height + baked normal, read straight from the grid (never
/// recomputed).
struct LayerSurface {
    MilliMeterF64 height_mm = 0.0 * mm;
    double normal_x = 0.0;
    double normal_y = 0.0;
    double normal_z = 1.0;
};

/// \brief Triangle-interpolated height + normal of `layer_index` at world
/// (x_mm, y_mm), on the same centered/clamped grid convention sampleGround
/// uses.
/// \detail Within a cell, height and normal are linearly interpolated on
/// Torque's two-triangle-per-square rule (world/terrain_square.hpp
/// `terrainSquareSplit45`/`terrainSquareWeights`): the cell's least-deviation diagonal picks
/// which of its two triangles (x_mm, y_mm) falls in, and the result is the linear
/// blend of that triangle's three corners -- never a smooth bilinear blend
/// of all four, and never a single flat cell height.
///
/// Heights are total, so this is always defined for a valid layer index, and the returned height
/// is finite; an out-of-range index or an empty grid returns the degenerate default (0 height, +z
/// normal) rather than a nullopt, since there is no such layer to have an opinion.
/// \pre Every layer height of `map` is finite (MapLayer).
LayerSurface layerSurfaceAt(GameMap const& map, std::size_t layer_index, MilliMeterF64 x_mm,
                            MilliMeterF64 y_mm);

/// \brief One bound of a solid z-interval: its height, the face that
/// produced it, and that face's outward unit normal.
/// \detail A layer bound carries the layer's real baked normal (which can
/// tilt on sloped terrain); a region bound is always exactly +z (top) or -z
/// (bottom) -- regions are analytic flat-capped volumes, never tilted.
struct IntervalBound {
    MilliMeterF64 height_mm = 0.0 * mm;
    FaceId face;
    double normal_x = 0.0;
    double normal_y = 0.0;
    double normal_z = 1.0;
};

/// \brief One z-interval a body cannot occupy at a column: rock, a slab, or
/// a region fill.
/// \detail `upper` is a standable surface (the top of the interval,
/// approached from above); `lower` is a ceiling (the bottom, approached
/// from below). `nullopt` means unbounded that direction: the lowest
/// interval always has `lower == nullopt` (bedrock going to -infinity); an
/// unpaired trailing ceiling layer (see solidIntervals) has
/// `upper == nullopt` (rock going to +infinity, nothing above it to close
/// it off).
struct SolidInterval {
    std::optional<IntervalBound> lower;
    std::optional<IntervalBound> upper;
};

/// \brief The column's solid z-intervals at world (x_mm, y_mm): sorted
/// ascending, disjoint, touching/overlapping runs merged into one (a merge
/// drops the interior bounds entirely -- where a ceiling has descended
/// exactly onto its floor there is no zero-thickness face left to stand on,
/// just solid rock).
/// \detail Base solidity is layer parity: for the heights h[0], h[1],
/// ... (bottom to top), the solid set is (-inf, h[0]], then
/// [h[1], h[2]], [h[3], h[4]], ... pairing each odd (ceiling) layer with
/// the next (ground) layer above it -- the slab between them. Void is
/// everything else: the cave interior between a ground and the ceiling
/// above it. A trailing unpaired odd layer (an odd layer count, e.g. a
/// floor + a lone ceiling with no roof closing it) leaves [h[last], +inf)
/// solid: an unclosed ceiling has rock above it forever, the reading that
/// keeps twoStackedGaps' and flatSlabWithShaft's topmost ground exposed to
/// open sky while an unclosed cave roof stays buried.
///
/// A pair whose ceiling layer is `pair_bounded` (MapLayer) contributes its slab only at a column
/// inside one of the pair's footprint regions; elsewhere the pair is left out and every other
/// layer keeps its own role. A footprint region adds no span of its own in the region pass, so
/// it never re-fills what a k_void region listed before it carved; every other region acts on
/// the result in stored order as described below. Bounds of a bounded pair's slab are layer
/// faces, as for any pair.
///
/// Regions then override that base set inside their plan-view footprint,
/// over the vertical span their extent resolves to at THIS column
/// (k_layer_gap / k_layer_offset read the relevant layer's height here, not
/// at the region's own center) -- a k_void region subtracts its span from
/// the accumulated solid set, a k_solid region adds it, both APPLIED IN
/// GameMap::regions' STORED ORDER, so a later region can re-carve or
/// re-fill what an earlier one did; that order is the authoring contract,
/// not an implementation detail. Candidate regions are read from the
/// per-cell region index (a conservative superset), then each is confirmed
/// with an exact point-in-shape test -- the index alone is never enough to
/// decide membership.
///
/// Pure -- a function of (map, position) only. The composition runs in
/// per-thread scratch buffers, so the returned vector is the only
/// allocation once those have grown; solidIntervalsInto writes into a
/// caller's vector instead.
/// \pre Every layer height of `map` is finite (MapLayer).
std::vector<SolidInterval> solidIntervals(GameMap const& map, MilliMeterF64 x_mm,
                                          MilliMeterF64 y_mm);

/// \brief Writes `solidIntervals(map, x_mm, y_mm)` into `*out`, replacing its contents.
/// \detail The same intervals, bounds, faces and normals, bit for bit. Allocates only when `*out`
///   or the per-thread scratch must grow, so a caller that keeps `*out` across queries does not
///   allocate per query.
/// \pre Every layer height of `map` is finite (MapLayer); `out` is not null.
void solidIntervalsInto(GameMap const& map, MilliMeterF64 x_mm, MilliMeterF64 y_mm,
                        std::vector<SolidInterval>* out);

/// \brief `solidIntervals` at world (x_mm, y_mm) composed as if `map.regions[region_id]` were
///   absent: layer parity, then every other region in stored order.
/// \detail The column an open void's boundary is judged against (nearestBoundaries: a wall only
///   where this rock stands outside the void). A `region_id` that names no region, or a region
///   that does not contain the point, gives exactly `solidIntervals`. Pure.
/// \pre Every layer height of `map` is finite (MapLayer).
std::vector<SolidInterval> solidIntervalsWithout(GameMap const& map, MilliMeterF64 x_mm,
                                                 MilliMeterF64 y_mm, std::uint32_t region_id);

/// \brief Whether `z_mm` lies inside (bounds inclusive) one of `solidIntervals(map, x_mm, y_mm)`;
///   a nullopt bound is unbounded, without building the result vector.
/// \pre For exact agreement with `solidIntervals`, the map passes `validateLayerOrder`
/// (map_compile_lib.cpp).
/// \detail In a column without regions the answer comes from the layer parity intervals alone
///   and allocates nothing. Under the precondition it agrees with `solidIntervals` except for a z
///   strictly inside a gap of at most `k_touch_eps_mm` (1e-6 mm, volume_sample.cpp) between two
///   layer parity intervals, which `solidIntervals`' merge reports as solid and this path does not.
///   Out-of-order slabs (a map failing the precondition) can also differ, since the merge assumes
///   sorted input. In a column with regions it runs the full interval build and tests its merged
///   result, matching `solidIntervals` exactly; the layer-sample and interval scratch buffers are
///   reused per thread, as are the span subtraction and merge buffers. A bounded pair follows
///   the same rule in both paths. Pure in its result.
/// \pre Every layer height of `map` is finite (MapLayer).
[[nodiscard]] bool pointInSolidColumn(GameMap const& map, MilliMeterF64 x_mm, MilliMeterF64 y_mm,
                                      MilliMeterF64 z_mm);

/// \brief A circular footprint plus a body's full vertical extent -- what
/// nearestBoundaries needs to decide which regions the body's cylinder can
/// possibly reach, both horizontally (via the region index) and vertically
/// (via the resolved z-span test).
struct FootprintCylinder {
    MilliMeterF64 x_mm = 0.0 * mm;
    MilliMeterF64 y_mm = 0.0 * mm;
    MilliMeterF64 radius_mm = 0.0 * mm;
    MilliMeterF64 z_bottom_mm = 0.0 * mm;
    MilliMeterF64 z_top_mm = 0.0 * mm;
};

/// \brief One vertical face a footprint cylinder can touch: the closest
/// point on a region's plan-view boundary curve, the resolved z-span of
/// that region AT THAT POINT (not at the cylinder's center -- what makes a
/// shaft's rim meet a curved floor/ceiling exactly, see
/// hillyGroundWithRoundShaft), the signed distance from the cylinder's axis
/// to that point, and the outward unit normal.
/// \detail Sign convention: `signed_distance_mm` is POSITIVE when (x_mm,
/// y_mm) is on the region's SOLID side (rock; the body would need to be
/// pushed out along `normal` by this much), NEGATIVE when on the open/void
/// side (clear by this much). `normal` always points away from the solid
/// side toward the body. For a k_void region (a shaft) the rock is OUTSIDE
/// the footprint, so normal points INWARD, toward the shape's own
/// interior/axis; for a k_solid region (a divider) the rock IS the
/// footprint, so normal points OUTWARD, away from its interior. Both signs
/// are real and both are tested -- getting this backwards silently inverts
/// every push-out in the game.
struct BoundaryContact {
    FaceId face;
    MilliMeterF64 point_x_mm = 0.0 * mm;
    MilliMeterF64 point_y_mm = 0.0 * mm;
    MilliMeterF64 z_bottom_mm = 0.0 * mm;
    MilliMeterF64 z_top_mm = 0.0 * mm;
    MilliMeterF64 signed_distance_mm = 0.0 * mm;
    double normal_x = 1.0;
    double normal_y = 0.0;
};

/// \brief Every region boundary `cylinder` can touch.
/// \detail The candidate regions are those the region index (buildRegionIndex) lists at the
/// lattice vertices from the one nearest (x_mm - radius_mm, y_mm - radius_mm) to the one nearest
/// (x_mm + radius_mm, y_mm + radius_mm), clamped to the grid: at an interior vertex the regions
/// whose plan shape reaches that vertex's square, at a border vertex every region whose bounding
/// box overlaps it. So a region whose bounding box reaches those vertices' squares while its
/// shape does not (and none of them is a border vertex) yields no contact, and a map whose index
/// is empty yields none. Each
/// candidate is confirmed by resolving its z-span at the closest
/// boundary point and testing it against [z_bottom_mm, z_top_mm] (closed
/// at both ends). Geometry only -- whether a returned face actually
/// supports or grabs the body is the sim's classification job, not this
/// probe's. Pure -- a function of (map, cylinder) only.
///
/// A k_void region (any extent) yields no contact for a cylinder whose axis lies outside its
/// footprint: a body standing or embedded on the rock side of a void's boundary is never pushed
/// toward the void (an embedded one is lifted by bearingFace). A k_void region whose extent is
/// k_z_span or k_layer_offset is, besides, a wall for a cylinder inside only where rock stands
/// outside it: only when the rock test holds at the closest boundary point. There, a face is
/// a solid interval of the column built without this region (layer parity, then every other
/// region in stored order) intersected with the region's span (closed; a single height
/// counts). The test holds when some face [fa, fb] has fa <= z_top_mm and
/// fb > z_bottom_mm + min(2 mm, z_top_mm - z_bottom_mm). So a rim of rock whose top is at most
/// 2 mm above a body's feet does not hold it, a cylinder shorter than 2 mm is held only by a
/// face whose top lies above the cylinder's TOP (fb > z_top_mm; a cylinder [0, 1] against a
/// face [-5, 0.5] is not held), and a zero-height cylinder at z is held exactly when
/// fa <= z < fb for some face. Such a region whose span reaches far above the terrain has no
/// face in open air. k_solid regions are not affected by this paragraph. A k_layer_gap void
/// takes no rock test, so its whole boundary is a wall from inside; bakeMap refuses two such
/// voids of one gap whose footprints touch, whose shared edge would otherwise hold a body back.
/// Equals `nearestBoundariesWithin` with an infinite reach.
/// \pre Every layer height of `map` is finite (MapLayer).
std::vector<BoundaryContact> nearestBoundaries(GameMap const& map,
                                               FootprintCylinder const& cylinder);

/// \brief `nearestBoundaries` without the boundaries farther than `reach_mm` from the cylinder's
///   axis.
/// \pre `reach_mm >= 0`, infinity allowed; every layer height of `map` is finite (MapLayer).
/// \detail Exactly the contacts of `nearestBoundaries(map, cylinder)` with
///   `|signed_distance_mm| <= reach_mm`, in the same order, bit for bit. A `reach_mm` above
///   `radius_mm` adds no candidate region: those come from the cylinder's radius alone. Pure.
std::vector<BoundaryContact> nearestBoundariesWithin(GameMap const& map,
                                                     FootprintCylinder const& cylinder,
                                                     MilliMeterF64 reach_mm);

/// \brief How far a horizontal sweep gets before the footprint first
/// reaches a region boundary.
/// \detail `travel` is the fraction of the sweep at which that happens (0
/// when the footprint already touches one at the start), meaningless when
/// `hit` is false.
struct BoundarySweep {
    bool hit = false;
    double travel = 1.0;
    /// \brief The region whose boundary gives `travel`: the lowest id on a tie; meaningless when
    ///   `hit` is false.
    std::uint32_t region = 0;
};

/// \brief Sweeps `start` horizontally to (end_x_mm, end_y_mm) -- its z span
/// and radius held -- and reports the earliest fraction at which its disc
/// touches any region boundary curve.
/// \detail Closed form per shape, never substepped: the disc touches a
/// shape's boundary exactly while its centre's distance to that shape's
/// SKELETON (a circle's centre point, a wall's centre segment, a polygon's
/// own edges) lies in the band [half_width - radius, half_width + radius],
/// so the first contact is the earliest root of a distance-equals-threshold
/// equation -- a quadratic against an endpoint, a linear solve against a
/// side. A body at any speed is caught.
///
/// Sign-free by construction: the boundary curve is the same whichever
/// side the body is on, which is what makes a solid region block from both
/// sides. Two asymmetries are deliberate. A region whose solid the body's
/// centre already starts more than `radius` deep inside is skipped,
/// because that body is embedded rather than in lateral contact and
/// depenetrating it is the interval rule's job (bearingFace), not a
/// lateral push that could be arbitrarily large. And an open void (last
/// paragraph) acts only on a sweep that starts inside it.
///
/// A candidate region's vertical extent is resolved at the boundary points
/// nearest the sweep's start, middle and end, and the region is in play
/// when any of the three overlaps the cylinder's z span -- an extent that
/// follows a curved layer varies along the sweep, so one probe point is
/// not enough. Pure -- a function of (map, sweep) only.
///
/// A k_void region whose extent is k_z_span or k_layer_offset is skipped when the sweep's
/// start lies outside its footprint, and is in play only when the rock test of
/// nearestBoundaries holds for the cylinder's z span at one of the three boundary points
/// (nearest the sweep's start, middle and end). Once in play it is a curve like any other: the
/// sweep stops at the first crossing of its boundary, whether or not rock stands outside at
/// that crossing. A sweep inside such a region whose three boundary points all lack rock at its
/// height leaves it unhindered.
///
/// Regions whose id is in `skipped` are not considered, so a caller that passes `region` of one
/// sweep gets the next boundary on the same path.
/// \pre Every layer height of `map` is finite (MapLayer).
BoundarySweep sweepBoundaries(GameMap const& map, FootprintCylinder const& start,
                              MilliMeterF64 end_x_mm, MilliMeterF64 end_y_mm,
                              std::span<std::uint32_t const> skipped = {});

/// \brief A circular plan-view footprint at one height -- what bearingFace
/// needs: which face bears the body is a question about the disc's
/// footprint, not its full vertical extent.
struct FootprintDisc {
    MilliMeterF64 x_mm = 0.0 * mm;
    MilliMeterF64 y_mm = 0.0 * mm;
    MilliMeterF64 radius_mm = 0.0 * mm;
};

/// \brief The face bearing a body whose footprint is `disc`, resting at
/// height z_mm.
/// \detail `found` is always true in practice -- layer 0's own (-inf, h0]
/// interval always contributes an upper bound somewhere, so there is
/// always some face to fall back to.
struct BearingFace {
    bool found = false;
    FaceId face;
    MilliMeterF64 height_mm = 0.0 * mm;
    double normal_x = 0.0;
    double normal_y = 0.0;
    double normal_z = 1.0;
};

/// \brief Footprint-aware support selection (the volume doctrine):
/// WHICH face bears the body is decided by the footprint, the
/// HEIGHT/normal reported is always the CENTER sample of that one face.
/// \detail Per-column rule (applied at each sample point): a body whose z
/// lies strictly INSIDE a solid interval -- above its lower bound, more
/// than `rest_tolerance_mm` below its upper -- is depenetrated along the
/// LEAST-PENETRATION direction, the smaller of the two translations that
/// free it. Nearer the top: that interval's own top bears the body and it
/// resolves up. Nearer the bottom: the interval is skipped, so the support
/// is whatever lies below it and the interval's own underside becomes the
/// ceiling that presses the body out the way it came -- a head poking into
/// a mountain must not be lifted the mountain's whole thickness. An
/// interval unbounded below (bedrock) can only ever resolve up. A body
/// that fits between NEITHER bound is a pinch, not a lift: blocking it is
/// the caller's lateral job (physics' pinchDepth), and this query only
/// ever reports a face.
///
/// Otherwise the support is the highest upper bound at or below
/// z + `rest_tolerance_mm`, "the top of the interval the body is resting
/// on or fallen onto". A column of unbounded rock (no interval has an
/// upper bound at all) has no support face and reports none. The
/// footprint samples alone reproduce a bearing-layer hint's effect
/// without needing one: a body walking uphill has its trailing footprint
/// samples still at or below the rising surface, so the surface keeps
/// qualifying.
///
/// `rest_tolerance_mm` exists for a different reason: authoritative z is a
/// whole millimetre (the fixed-point sim grid) while a face's height is
/// continuous, so a body resting on a face sits a rounded fraction of a
/// millimetre either side of it. Without the band, a face a hair above z
/// stops qualifying and support falls through to whatever is next below --
/// on a multi-layer map, that can be tens of metres down. Pass the same
/// tolerance the caller uses to call a body grounded (physics passes its
/// own ground epsilon); the default here is a safe standalone value for a
/// caller with no opinion, not a claim about any particular sim's epsilon.
///
/// Footprint rule: `disc`'s center plus 8 points evenly spaced around its
/// radius (0, 45, ... 315 degrees; skipped when radius_mm <= 0) are each
/// run through the per-column rule above, so a face bears while ANY of
/// those 9 samples is currently resting on/embedded in it. `prev_face`,
/// the face already bearing the body last tick, is preferred when it is
/// among the qualifying set AND its height at the disc's centre is no
/// LOWER than the centre sample's own pick (continuity across the tick;
/// `prev_face` is never serialized); otherwise the center sample's own pick is used. This is
/// what makes support continuous while any part of a capsule overhangs a
/// rim, and a clean stop the instant every sample clears the solid: the
/// qualifying set changes, prev_face falls out of it, and the center pick
/// takes over.
///
/// The height condition is what keeps continuity one-directional: it may
/// hold support UP while a footprint overhangs a rim, never drag it DOWN.
/// Without it, a body flying over a shaft's rim keeps the cave floor seen
/// through the shaft as its bearing face for as long as one ring sample
/// still overhangs the opening -- tens of metres below the mountain top it
/// is actually over, which makes the caller's ceiling clamp slam it into
/// the cave.
///
/// The reported height/normal is always layerSurfaceAt/the region's own
/// top, evaluated at the disc's CENTER -- never a max over the footprint --
/// so on a region-free single-layer map (only one face ever exists) this
/// is bit-for-bit sampleGround: same grid, same blend, same center point.
/// The tolerance only ever changes WHICH face is picked, never the
/// height/normal reported for it, so it cannot perturb that bit-identity.
///
/// Pure -- a function of (map, disc, z_mm, prev_face, rest_tolerance_mm)
/// only.
/// \pre Every layer height of `map` is finite (MapLayer).
BearingFace bearingFace(GameMap const& map, FootprintDisc const& disc, MilliMeterF64 z_mm,
                        std::optional<FaceId> prev_face = std::nullopt,
                        MilliMeterF64 rest_tolerance_mm = 2.0 * mm);

/// \brief `bearingFace` for a caller that already holds the disc centre's column, so that column
///   is not composed a second time.
/// \detail Returns exactly what the overload without `centre_intervals` returns. Pure.
/// \pre `centre_intervals` equals `solidIntervals(map, disc.x_mm, disc.y_mm)`; every layer height
///   of `map` is finite (MapLayer).
BearingFace bearingFace(GameMap const& map, FootprintDisc const& disc,
                        std::span<SolidInterval const> centre_intervals, MilliMeterF64 z_mm,
                        std::optional<FaceId> prev_face, MilliMeterF64 rest_tolerance_mm);

/// \brief One vertex of a region's plan-view boundary loop: the point, the shape's own outward
///   unit normal there (interior -> exterior, before any void/solid sign flip; see
///   BoundaryContact), and the region's vertical span at that exact point.
/// \detail `z_bottom_mm <= z_top_mm` always. For a k_layer_gap region the two are the heights of
///   base_layer and base_layer + 1 at the point (layerSurfaceAt), lower first; where the two
///   layers coincide there, `z_bottom_mm == z_top_mm` (a zero-height span: the wall has no height
///   at this vertex). For k_layer_offset and k_z_span the span is always positive.
struct BoundaryLoopVertex {
    MilliMeterF64 x_mm = 0.0 * mm;
    MilliMeterF64 y_mm = 0.0 * mm;
    double normal_x = 1.0;
    double normal_y = 0.0;
    MilliMeterF64 z_bottom_mm = 0.0 * mm;
    MilliMeterF64 z_top_mm = 0.0 * mm;
};

/// \brief Tessellates `region`'s plan-view boundary into a closed loop (last vertex == first),
///   counter-clockwise in plan view, with a vertex wherever the boundary crosses an edge of a
///   terrain triangle its span follows.
/// \detail Base vertices: a circle emits max(3, ceil(2*pi*radius/arc_length_mm)) points; a wall
///   shape its two straight sides plus its two round caps tessellated the same way; a polygon its
///   own vertices, one normal per outgoing edge. A polygon authored counter-clockwise is walked
///   in authored order; one authored clockwise is walked from its first point backwards (point
///   0, then the last, down to point 1, then point 0 again), so the loop is counter-clockwise
///   for either and each vertex's normal is that of the edge leaving it in loop order, pointing
///   out of the shape.
///
///   Resampling: the span of a k_layer_gap region follows layers base_layer and base_layer + 1,
///   that of a k_layer_offset region layer base_layer. A k_void k_z_span region follows every
///   layer whose grid has layer 0's size (its walls end at layer surfaces); a k_solid k_z_span
///   region follows no layer and its loop holds exactly the base vertices. On
///   every segment between two base vertices a vertex is inserted where the segment crosses a
///   lattice line of the map grid (x or y of a grid sample) or, within a grid cell, the diagonal
///   on which a followed layer splits that cell (terrainSquareSplit45 of its four heights). So
///   between two consecutive loop vertices each followed layer's surface is one plane, and the
///   straight line between their z_bottom_mm (and z_top_mm) values is the region's exact span
///   along the segment. Inserted vertices lie on the straight segment (a circle's chord, not its
///   arc); on a polygon they carry the edge's normal, elsewhere the renormalised blend of the
///   segment's two base normals. A segment along a lattice line gets a vertex at every grid
///   sample on it. A crossing that coincides with a base vertex adds nothing.
///   A k_void k_z_span loop gets one more kind of vertex: on a segment between two vertices of
///   the loop resampled as above, at each point where a followed layer's height along the segment
///   (linear between layerSurfaceAt at its two ends) equals min(z_min_mm, z_max_mm) or
///   max(z_min_mm, z_max_mm), provided the two ends lie on opposite sides of that height, each
///   more than 1e-6 mm from it; such a vertex carries the normal an inserted vertex of that
///   segment carries. So between two consecutive vertices of such a loop every followed layer is
///   one plane that stays on one side of each of the span's two heights. Every vertex of such a
///   loop has z_bottom_mm == min(z_min_mm, z_max_mm) and z_top_mm == max(z_min_mm, z_max_mm).
///   A resampled loop starts at the first base vertex. Resampling never adds a vertex coinciding
///   with a neighbour: crossings within 1e-9 grid units of each other or of a segment end merge
///   (the base vertices themselves may still coincide, e.g. a wall shape with half_width_mm == 0
///   or a polygon with repeated points).
///
///   Every vertex carries the region's span at that point (see BoundaryLoopVertex). A k_layer_gap
///   span of zero height, at some or at all vertices, is a legal vertex and does not empty the
///   loop. The result is EMPTY when the span is unresolvable at any vertex, base or inserted: a
///   k_layer_gap or k_layer_offset region whose layer (base_layer, and base_layer + 1 for
///   k_layer_gap) does not exist, or a k_layer_offset / k_z_span
///   region with z_min_mm == z_max_mm; and when the shape yields fewer than three distinct vertices
///   (a polygon with point_count < 3). Callers treat empty as "nothing to draw for this region".
///   The simulation queries (solidIntervals, nearestBoundaries, sweepBoundaries) are independent
///   of this loop: a region has no effect on them at a point where its span is zero.
///   A footprint region of a bounded pair (MapLayer::pair_bounded) is no exception: its loop here
///   and its contacts in nearestBoundaries and sweepBoundaries come from the raw samples of
///   layers i and i + 1 (the flag does not apply), while the column queries add the slab only
///   where h(i) < h(i + 1); where the samples are left inverted inside a footprint, a wall is
///   reported with no solid behind it.
/// \pre Every layer height of `map` is finite (MapLayer).
[[nodiscard]] std::vector<BoundaryLoopVertex> regionBoundaryLoop(GameMap const& map,
                                                                 Region const& region,
                                                                 double arc_length_mm);

}  // namespace unbound
