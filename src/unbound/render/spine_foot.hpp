#pragma once

#include "src/unbound/animation/pack_shell.hpp"
#include "src/unbound/render/entity_vertex.hpp"
#include "src/unbound/render/thruster_stalk.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/modelling/frame_offset.hpp"

// The spine ridge as it is drawn: the ridge's solid with a fillet where each main trunk leaves its
// foot. Presentation only; every clearance and root contract reads `spineRidgeOutsideMm`
// (render/pack_ridge.hpp), which the fillets do not enter. Body frame (right, forward, up), mm.
namespace unbound::render3d {

/// \brief How far (mm) a fillet's capsule runs from a main root along the root's tangent (art,
///   within `[20, 60]`: long enough to leave the foot, which the tangent does 10 to 14 mm from
///   the root, short enough that the trunk's bend toward its nozzle stays near the tangent:
///   measured at rest, the trunk's centre line is at most 8 mm from the segment's end).
inline constexpr double k_spine_foot_fillet_length_mm = 24.0;

/// \brief A fillet capsule's radius (mm) (art, at most `k_thruster_stalk_radius_mm - 2`, so the
///   capsule stays inside the drawn trunk over its first stretch and only the blend shows).
inline constexpr double k_spine_foot_fillet_radius_mm = render::k_thruster_stalk_radius_mm - 3.0;

/// \brief The blend width (mm) of the smooth unions of the fillet capsules with each other and
///   with the ridge (art, within `[10, 30]`): the fillet reaches this far over the foot round a
///   trunk and stands a quarter of it proud where trunk and foot meet.
inline constexpr double k_spine_foot_fillet_blend_mm = 28.0;

/// \brief The spine ridge as drawn (mm, body frame; negative inside): `spineRidgeOutsideMm(suit,
///   r, f, u, rear_inset_mm)` united smoothly with one capsule per main pod, so every main trunk
///   leaves the foot through a fillet.
/// \pre `suit` valid.
/// \detail With `S = spineRidgeOutsideMm(suit, r, f, u, rear_inset_mm)`, `k =
///   k_spine_foot_fillet_blend_mm`, `t = k_pack_shell_mm`, `smin_k` and `smax_k` as
///   render/pack_ridge.hpp, and `c = exhaustCarveMm(suitExhaustRays(suit), (|r|, f, u)) +
///   k_pack_cell_mm`: a capsule is the exact distance to the segment from a root's `point` to
///   `point + k_spine_foot_fillet_length_mm * tangent`, less `k_spine_foot_fillet_radius_mm`, one
///   per main pod (`isMainThruster`) of `thrusterRoots(suit)`. `C` is the capsules' union: each
///   mirror pair by `smin_k`, the pairs then folded by `smin_k` in the order of `suitThrusters`.
///   The value is `max(smin_k(S, smax_{2 t}(C, c)), min(S, max(c, P - f, B - u)))`, `P =
///   L.backpack_rear` the pack's rear plane (`L` as render/pack_ridge.hpp), `B =
///   spineRidgeBottomMm(suit)`. Consequences:
///   - at most `S` everywhere;
///   - exactly `S` wherever `C >= S + k`;
///   - at every point farther than `k_spine_foot_fillet_length_mm +
///     k_spine_foot_fillet_radius_mm + 2 k` from every main root's `point`, `C >= k` (a suit has
///     at most four main pods a side and each union lowers the capsules' least by at most `k /
///     4`), so there the value is `S` where `S <= 0` and positive where `S > 0`: the drawn zero
///     set is the ridge's;
///   - not negative where `c > 0` and `S >= 0`, so, as the ridge itself, at no point with
///     `exhaustCarveMm > -k_pack_cell_mm` (no fillet inside a firable column);
///   - not negative where `f < P` and `S >= 0`: the fillets add nothing behind the rear plane,
///     where the stows lie;
///   - every point below `B` is outside, as the ridge's;
///   - negative at `point + (k_spine_foot_fillet_length_mm / 2) * tangent` of every main root
///     (measured: the columns' carve leaves that point inside on every suit);
///   - `value(r) == value(-r)` exactly; pure, deterministic.
[[nodiscard]] double spineRidgeDrawnOutsideMm(suit::SuitType suit, double r, double f, double u,
                                              double rear_inset_mm = 0.0);

/// \brief The axis-aligned box the drawn spine ridge of `suit` lies in: `spineRidgeBounds(suit)`
///   (render/pack_ridge.hpp) grown to hold both ends of every fillet capsule's segment plus
///   `k_spine_foot_fillet_radius_mm + 2 k_spine_foot_fillet_blend_mm` on every axis (outside the
///   ridge the drawn value is negative only where the capsules' union is below one blend width,
///   which the unions keep within two of the capsules). No point outside it is inside
///   `spineRidgeDrawnOutsideMm`, at any `rear_inset_mm`; mirror symmetric (`low[0] == -high[0]`).
///   Pure.
/// \pre `suit` valid.
[[nodiscard]] PackBounds spineRidgeDrawnBounds(suit::SuitType suit);

/// \brief `buildSpineRidgeMesh`'s mesh (render/pack_ridge.hpp) of `spineRidgeDrawnOutsideMm`
///   instead of `spineRidgeOutsideMm`: `buildPackSurfaceMesh` over `spineRidgeDrawnBounds(suit)`
///   with its low `up` lowered to at most `spineRidgeBottomMm(suit)` less two `k_pack_cell_mm`,
///   relative to `chest_joint`.
///   Every vertex `k_primary`; closed, non-empty, deterministic; every vertex within one cell of
///   the zero set of `spineRidgeDrawnOutsideMm`; no vertex below `spineRidgeBottomMm(suit)` less
///   `k_pack_cell_mm` in the body frame.
/// \pre `suit` valid.
[[nodiscard]] EntityMeshData buildDrawnSpineRidgeMesh(suit::SuitType suit,
                                                      FrameOffsetMm chest_joint,
                                                      double rear_inset_mm);

}  // namespace unbound::render3d
