#pragma once

#include <cstdint>
#include <optional>
#include <span>
#include <vector>

#include "src/unbound/core/units.hpp"
#include "src/unbound/core/vec3.hpp"
#include "src/unbound/physics/surface_contact.hpp"
#include "src/unbound/physics/volume.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/structure_primitive.hpp"
#include "src/unbound/world/volume_sample.hpp"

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
VolumeContact classifyVolumeContact(GameMap const& map, FootprintDisc const& disc,
                                    MilliMeterF64 z_mm,
                                    std::optional<FaceId> prev_face = std::nullopt);

/// \brief How much taller a body of `body_height` is than the void between layer `floor_layer` and
///   the layer directly above it at one column: positive means the body does not fit there and the
///   column blocks it laterally.
/// \detail Read from the two layers' own heights, never from the merged solid intervals: layer
///   heights are total, so this stays continuous -- and keeps growing -- past the column where the
///   two faces cross and the merged model has no bounds left to report. A column with no layer
///   above `floor_layer` (or a non-finite one) is unbounded above and reports exactly zero: it
///   fits, but it can never open a column that does not. A single-layer map therefore reports zero
///   everywhere and provably never enters the pinch path.
[[nodiscard]] MilliMeterF64 pinchDepth(GameMap const& map, std::size_t floor_layer,
                                       MilliMeterF64 x_mm, MilliMeterF64 y_mm,
                                       MilliMeterF64 body_height);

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
///   landing and still resolves laterally. Pure -- a function of (map, cylinder) only.
std::vector<BoundaryPush> boundaryPushOuts(GameMap const& map, FootprintCylinder const& cylinder);

/// \brief Which kind of analytic face bore the body.
/// \detail The two latches these drive (PlayerState::body.structure_supported / wall_supported)
/// stay
///   separate: each is its own hysteresis input.
enum class SupportedFaceKind : std::uint8_t {
    k_structure = 0,
    k_region = 1,
};

/// \brief An analytic face classified as skiable SUPPORT this tick: the outward unit normal of the
///   face ridden, its contact height (which breaks the competition against terrain ground), and
///   the body-to-face gap (0 in contact or deeper; step()'s gap-tracking spring closes it).
/// \detail Only `supported` is meaningful when it is false.
struct FaceSupport {
    bool supported = false;
    SupportedFaceKind kind = SupportedFaceKind::k_structure;
    Vec3<double> normal{0.0, 0.0, 1.0};
    double height_mm = 0.0;
    double gap_mm = 0.0;
};

/// \brief Last tick's attach latch per face kind -- separate inputs, never one bool.
struct FaceAttachState {
    bool structure = false;
    bool region = false;
};

/// \brief Whether a face bears the body: walking support in true contact, or ski support inside the
/// attach/detach band.
/// \pre `outward_normal` is a unit vector; `gap_mm` is the capsule-to-face clearance (negative =
/// penetrating).
/// \detail Walking support: `outward_normal.z >= k_walk_support_cos && gap_mm <=
/// k_ground_epsilon_mm`. Ski support:
///   `ski_held`, `gap_mm` within `k_support_attach_mm` (fresh) / `k_support_detach_mm`
///   (`was_attached`), and -- for a FRESH attach only -- the overhang gate `outward_normal.z >=
///   -k_attach_overhang_slack` AND `judgeFreshGrab(velocity, outward_normal) == k_grab`. A
///   continued ride (`was_attached`) has neither gate. `velocity` is ignored when `was_attached`.
///   Pure.
[[nodiscard]] bool faceSupportsBody(Vec3<double> const& outward_normal, double gap_mm,
                                    bool ski_held, bool was_attached, Vec3<Speed> const& velocity);

/// \brief Whether any analytic face supports the upright capsule whose feet are at `feet` -- one
///   classification over structure primitives and region boundaries, sharing faceSupportsBody's
///   rules and constants.
/// \detail A structure face wins whenever it qualifies (deepest contact among them); a region
/// boundary is
///   vertical and can only ever bear a body nothing else bears, which is what `allow_region` says
///   -- the caller alone knows about terrain support. Among region boundaries the nearest wins.
///   `velocity` is forwarded to classifyStructureSupport and faceSupportsBody for the fresh-grab
///   rule: pass the body's velocity at the pose being classified (start-of-tick `prev_v` or
///   end-of-tick `new_v`); ignored for any face where `was_attached` is already true. This form
///   forwards to the `solids`-taking overload below with `map.structures`. Pure.
FaceSupport classifyFaceSupport(GameMap const& map, Vec3<Length> const& feet, Capsule const& volume,
                                bool ski_held, FaceAttachState const& was_attached,
                                bool allow_region, Vec3<Speed> const& velocity);

/// \brief Same as the six-argument classifyFaceSupport, but classifies structure support against
///   `solids` (physics/deployable_step.hpp's worldSolids) instead of `map.structures` directly, so
///   a deployable in `solids` past `map.structures.size()` can be stood/skied on exactly like a
///   map structure. `map` is still consulted for region boundaries (`allow_region`), which have no
///   deployable equivalent.
FaceSupport classifyFaceSupport(GameMap const& map, Vec3<Length> const& feet, Capsule const& volume,
                                bool ski_held, FaceAttachState const& was_attached,
                                bool allow_region, Vec3<Speed> const& velocity,
                                std::span<StructurePrimitive const> solids);

/// \brief Whether `map` has any analytic region boundary at all.
/// \detail A region-free map has none, so its bodies provably never enter the boundary sweep, the
///   push-out or the region half of the face-support classification -- which is what keeps plain
///   terrain byte-identical.
[[nodiscard]] bool mapHasRegionBoundaries(GameMap const& map);

}  // namespace unbound
