/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>
#include <optional>
#include <span>
#include <vector>

#include "src/unbound/physics/solid_set.hpp"
#include "src/unbound/physics/surface_contact.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/volume_sample.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/kinematics/volume.hpp"
#include "unbound/structure/structure_primitive.hpp"

namespace unbound {

/// \brief One horizontal map face a body resolves against: its height and the unit normal oriented
///   to point AT the body, so a ceiling's arrives pointing down.
/// \detail Normals are the baked values, never recomputed.
struct VolumePlane {
    MilliMeterF64 height_mm = 0.0 * mm;
    Vec3<double> normal{0.0, 0.0, 1.0};
};

/// \brief The solid volume bounding a body at one world column -- the sim-side half of the
///   geometry/classification split world/volume_sample draws.
/// \detail `ground` is the top of the interval bearing the body: the stand/ski surface. It is
///   absent only where the column is unbounded solid rock, which offers nothing to stand on at
///   all. `ceiling` is the bottom of the interval above the bearing one. It blocks and is never
///   stood on. A column whose intervals have merged -- a cavern ceiling descended onto its floor --
///   has no ceiling because it has no void left; it is rock straight through, and the bearing face
///   is that rock's own top. `face` identifies the bearing face, so a second classify in the same
///   tick can pass it back as `prev_face` and keep support continuous across the tick. Never
///   serialized. A region-free single-layer map presents exactly one interval, so `ground`
///   reproduces sampleGround's height and normal bit for bit and `ceiling` is never set: terrain
///   behavior is unchanged by construction.
struct VolumeContact {
    std::optional<VolumePlane> ground;
    std::optional<VolumePlane> ceiling;
    std::optional<FaceId> face;
};

/// \brief Classifies the column under `disc` for a body whose own reference point (a capsule's
///   feet, a sphere's centre) is at `z_mm`; the caller applies its own clearance to the returned
///   faces.
/// \detail `prev_face` is the face already bearing the body. A caller that classifies a DESTINATION
///   column against the body's start-of-tick z should pass it, so a body carried onto higher ground
///   keeps standing on the surface it is walking on instead of reading as being under the slab
///   above it. Pure -- a function of (map, query) only, so step() stays deterministic.
/// \todo ISSUE 26-11-19-09 Volume contact picks the layer above for a round entering a closed
///   tunnel band
VolumeContact classifyVolumeContact(GameMap const& map, FootprintDisc const& disc,
                                    MilliMeterF64 z_mm,
                                    std::optional<FaceId> prev_face = std::nullopt);

/// \brief `classifyVolumeContact` that also hands back the disc centre's column.
/// \detail Returns exactly what the overload without `centre_intervals` returns, and replaces
///   `*centre_intervals` with `solidIntervals(map, disc.x_mm, disc.y_mm)`, which the
///   classification reads anyway; a caller that queries the same column again (insideSolid's
///   interval form) reuses it. Pure in its result.
/// \pre `centre_intervals` is not null.
VolumeContact classifyVolumeContact(GameMap const& map, FootprintDisc const& disc,
                                    MilliMeterF64 z_mm, std::optional<FaceId> prev_face,
                                    std::vector<SolidInterval>* centre_intervals);

/// \brief How much taller a body of `body_height`, whose lowest point is at `bottom_z_mm`, is than
///   the void between layer `floor_layer` and the layer directly above it at one column. Positive
///   means the body does not fit there and the column blocks it laterally.
/// \pre Every layer height of `map` is finite (MapLayer).
/// \detail Read from the two layers' own heights (`body_height - (h[k+1] - h[k])`), never from the
///   merged solid intervals, so it stays continuous -- and keeps growing -- past the column where
///   the two faces cross. Exactly zero in each of these cases:
///   (1) there is no layer `floor_layer + 1`; a single-layer map therefore reports zero everywhere
///   and never enters the pinch path; (2) the raw depth is not positive: the body fits, and the
///   negative raw depth is returned, not zero; (3) the raw depth is positive, but at this column
///   `solidIntervals` holds no interval whose lower bound is layer `floor_layer + 1` (a void region
///   carved it, or it merged into the rock below), AND the solid interval holding layer
///   `floor_layer`'s height (within `k_ground_epsilon_mm`) has a finite top at or below
///   `bottom_z_mm + body_height`. Such a pair encloses nothing the body could be in; (4) the raw
///   depth is positive, the solid interval of `solidIntervals` at this column whose lower bound is
///   layer `floor_layer + 1` has a finite top, and `bottom_z_mm` is at or above the middle of that
///   interval (`(lower + upper) / 2`): the body's lowest point is on the upper side of the slab
///   that closes the void, where bearingFace resolves it onto the slab's top, so it passes over the
///   void, not into it. Below the middle case (4) does not apply; (5) the raw depth is positive and
///   layer `floor_layer`'s own height at this column lies in no interval of `solidIntervals` (each
///   widened by `k_ground_epsilon_mm` at both ends, the widened ends included): a void region
///   removed the floor surface there, so the pair encloses nothing the body could be in. A floor
///   surface buried in rock (two layers that converged and crossed) is inside an interval and keeps
///   the positive depth. Outside the footprints of a bounded pair (MapLayer::pair_bounded) whose
///   ceiling is `floor_layer + 1`, that layer bounds no void, so the result is 0 by the same rule
///   as for a carved or merged pair. Otherwise the positive raw depth. Pure -- a function of (map,
///   query) only.
/// \pre `body_height > 0`.
[[nodiscard]] MilliMeterF64 pinchDepth(GameMap const& map, std::size_t floor_layer,
                                       MilliMeterF64 x_mm, MilliMeterF64 y_mm,
                                       MilliMeterF64 body_height, MilliMeterF64 bottom_z_mm);

/// \brief The lateral block a converging column imposes on one tick's horizontal motion.
/// \detail A wedge cannot be resolved by a push-out along a face normal -- a push-out still leaves
///   the tangential slide that carried the body in -- so the motion is clipped where the void first
///   closes to less than the body instead. `travel` is the fraction of the tick's horizontal motion
///   the body may spend, solved closed form on the two endpoint depths, so a body is caught at any
///   speed without substepping; it is meaningless when `blocked` is false. A body that already does
///   not fit keeps the depth it started with and is held exactly where it is (travel 0), never
///   pushed out: that is what makes a converging cavern enclose rather than eject.
struct PinchClip {
    bool blocked = false;
    double travel = 1.0;
};

/// \brief Solves the pinch clip described by PinchClip between the given start/end interval depths.
[[nodiscard]] PinchClip clipPinch(MilliMeterF64 start_depth, MilliMeterF64 end_depth);

/// \brief Whether `z_mm` is inside the solid set at one column -- the column offers no void at that
///   height at all.
/// \detail `tolerance_mm` insets both bounds of every interval, so a body resting exactly on a face
///   (authoritative z is a whole millimetre, a face's height is continuous) never reads as buried
///   in it.
[[nodiscard]] bool insideSolid(GameMap const& map, MilliMeterF64 x_mm, MilliMeterF64 y_mm,
                               MilliMeterF64 z_mm, MilliMeterF64 tolerance_mm);

/// \brief `insideSolid` over a column the caller already holds: `intervals` is
///   `solidIntervals(map, x_mm, y_mm)` of that column, and the result is the same.
[[nodiscard]] bool insideSolid(std::span<SolidInterval const> intervals, MilliMeterF64 z_mm,
                               MilliMeterF64 tolerance_mm);

/// \brief The nearest feet height at which a body `height_mm` tall at column (`x_mm`, `y_mm`)
///   leaves the solid interval that holds `z_mm`, or nullopt when `insideSolid(map, x_mm, y_mm,
///   z_mm, tolerance_mm)` is false or that interval has neither bound.
/// \detail With the holding interval's bounds: up is its upper bound (the feet on its top); down
///   is its lower bound minus `height_mm` (the head under its underside), taken only when the feet
///   there are not `insideSolid` with `tolerance_mm`. The result is the candidate nearer `z_mm`,
///   up on a tie; a missing bound gives no candidate. Pure.
[[nodiscard]] std::optional<MilliMeterF64> nearestOpenFeetZ(GameMap const& map, MilliMeterF64 x_mm,
                                                            MilliMeterF64 y_mm, MilliMeterF64 z_mm,
                                                            MilliMeterF64 height_mm,
                                                            MilliMeterF64 tolerance_mm);

/// \brief The cylinder an upright body at `feet` presents to region boundaries: its own radius
///   over the z span it occupies, INSET by the grounded tolerance at both ends.
/// \detail The inset is bearingFace's rest-tolerance argument restated laterally: authoritative z
///   is a whole millimetre while a region's span bound is continuous, so without it a body resting
///   exactly on a region's top reads as being inside that region and gets shoved sideways off it.
FootprintCylinder bodyCylinder(Vec3<Length> const& feet, Length radius, Length rise);

/// \brief One region boundary a body must be pushed out of: the horizontal outward unit normal
///   (from the solid toward the body) and how far along it the body must move to separate.
struct BoundaryPush {
    Vec3<double> normal{1.0, 0.0, 0.0};
    Length penetration{};
};

/// \brief Every region boundary `cylinder` is in contact with, as push-outs, in map (region) order
///   for deterministic resolution.
/// \detail Two-sided by construction: a solid region resolves a body on either side of it, since
///   the boundary curve is the same curve from both. A body whose centre is more than its own
///   radius deep inside a solid is skipped -- that body is embedded, not in lateral contact, and
///   classifyVolumeContact's bearing face is what lifts it out. A body dipped into a solid region's
///   EXPOSED top by less than its lateral penetration is skipped too: it is landing on that top,
///   and the interval clamp's lift is the smaller resolution (least penetration, as everywhere
///   else). Without it a region's top is not a standable surface at all -- every landing off its
///   centreline is ejected sideways off the edge instead. A top buried under more rock is never a
///   landing and still resolves laterally. Symmetrically, a body whose head pokes into a solid
///   region's EXPOSED underside by less than its lateral penetration is skipped: the ceiling clamp
///   lowers it. A top or underside counts as exposed when it is an interval bound of the column at
///   the boundary point OR at the cylinder's own axis, so a region whose nearest boundary is a face
///   it shares with abutting solid rock (a ledge against a taller wall) never ejects a body
///   sideways through that face into the rock. Pure -- a function of (map, cylinder) only.
///   A void region pushes only a body whose axis is inside its footprint; a void z-span or
///   layer-offset region pushes it only where rock stands outside it at the body's height (see
///   nearestBoundaries). A body standing outside a void region is never pushed by it.
std::vector<BoundaryPush> boundaryPushOuts(GameMap const& map, FootprintCylinder const& cylinder);

/// \brief A structure face classified as walking SUPPORT this tick: its outward unit normal and its
///   contact height (which breaks the competition against terrain ground).
/// \detail Only `supported` is meaningful when it is false.
struct FaceSupport {
    bool supported = false;
    Vec3<double> normal{0.0, 0.0, 1.0};
    double height_mm = 0.0;
};

/// \brief Whether a face bears the body as walking support: `outward_normal.z >=
///   k_walk_support_cos && gap_mm <= k_ground_epsilon_mm`.
/// \pre `outward_normal` is a unit vector; `gap_mm` is the capsule-to-face clearance (negative =
///   penetrating). Pure.
[[nodiscard]] bool faceSupportsBody(Vec3<double> const& outward_normal, double gap_mm);

/// \brief Whether a structure face bears the upright capsule whose feet are at `feet` as walking
///   support (`classifyStructureSupport` over `map.structures`).
/// \detail Region boundaries are vertical and so never walking support. This form forwards to the
///   `solids`-taking overload below with `map.structures`. Pure.
FaceSupport classifyFaceSupport(GameMap const& map, Vec3<Length> const& feet,
                                Capsule const& volume);

/// \brief Same as the three-argument classifyFaceSupport, but against `solids`
///   (`SolidSet{map, deployableSolids(...)}`: the map structures first, then the deployables)
///   instead of `map.structures`, so a deployable in `solids` past `map.structures.size()` can be
///   stood on exactly like a map structure.
FaceSupport classifyFaceSupport(Vec3<Length> const& feet, Capsule const& volume, SolidSet solids);

/// \brief Whether `map` has any analytic region boundary at all.
/// \detail A region-free map has none, so its bodies provably never enter the boundary sweep, the
///   push-out or the ski field's region candidates -- which is what keeps plain terrain
///   byte-identical.
[[nodiscard]] bool mapHasRegionBoundaries(GameMap const& map);

}  // namespace unbound
