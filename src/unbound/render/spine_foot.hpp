/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <algorithm>
#include <array>
#include <vector>

#include "src/unbound/animation/pack_shell.hpp"
#include "src/unbound/render/entity_vertex.hpp"
#include "src/unbound/render/thruster_stalk.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/modelling/frame_offset.hpp"

// The spine ridge as it is drawn: the ridge's solid with a neck where each main trunk leaves its
// foot. Presentation only; every clearance and root contract reads `spineRidgeOutsideMm`
// (render/pack_ridge.hpp), which the necks do not enter. Body frame (right, forward, up), mm.
namespace unbound::render3d {

/// \brief How far (mm) a neck runs from a main root along the root's tangent to its tip (art,
///   within `[20, 60]`: short, because a trunk bends toward its nozzle soon after its root and
///   the neck's tip has to stay inside it).
inline constexpr double k_spine_foot_fillet_length_mm = 24.0;

/// \brief A neck's radius at its tip (mm) (art, at most `k_thruster_stalk_radius_mm - 2`: the
///   neck ends inside the drawn trunk, so the trunk's surface crosses the neck's once, on the
///   cone between root and tip).
inline constexpr double k_spine_foot_fillet_radius_mm = 12.0;

/// \brief A neck's radius about the trunk's start (mm), from the lead-in's start to the root
///   (art, at least `k_thruster_stalk_radius_mm + k_pack_cell_mm`: the neck covers the trunk's
///   first stretch and its socket sphere by a mesh cell or more, so the trunk leaves the neck
///   through one clean ring and no part of it shows through the neck's surface).
inline constexpr double k_spine_foot_neck_radius_mm = 32.0;

/// \brief The blend width (mm) of the smooth unions of the necks with each other and with the
///   ridge (art, within `[10, 30]`): a neck's base runs into the foot over this distance.
inline constexpr double k_spine_foot_fillet_blend_mm = 16.0;

/// \brief How far (mm) from its root's `point` a neck's surface reaches at most: the larger of
///   `k_thruster_lead_in_mm + k_spine_foot_neck_radius_mm` (the lead-in's end) and
///   `k_spine_foot_fillet_length_mm + k_spine_foot_fillet_radius_mm` (the tip).
inline constexpr double k_spine_foot_fillet_reach_mm =
    std::max(render::k_thruster_lead_in_mm + k_spine_foot_neck_radius_mm,
             k_spine_foot_fillet_length_mm + k_spine_foot_fillet_radius_mm);

/// \brief The box (body frame `(right, forward, up)`, mm) of one tube-root socket before its
///   edges are rounded: `low`, `high` inclusive.
struct TubeRootSocket {
    std::array<double, 3> low{};
    std::array<double, 3> high{};
};

/// \brief The tube-root sockets of `suit`'s drawn ridge at `rear_inset_mm`, in `k_tube_rows`
///   slot order: one per slot row whose root lies where the ridge is inset.
/// \pre `suit` valid; `rear_inset_mm` as `spineRidgeRearMm` (render/pack_ridge.hpp).
/// \detail With `t = k_pack_shell_mm`, `P = L.backpack_rear`, and per row its right tube's `x =
///   base.right`, `f = base.forward`, `u = base.up`, `r = radius` (`tube_arms.hpp`): a row has a
///   socket exactly when `spineRidgeRearMm(suit, u, rear_inset_mm) > spineRidgeRearMm(suit, u,
///   0) + 0.5`; its box is `low = (-(x + r + 2t), P, u - r - 2t)`, `high = (x + r + 2t, f + r +
///   2t, u + r + 2t)`. Consequences: empty at `rear_inset_mm == 0`; on the light empty at every
///   legal inset; on the medium and the heavy at their DEEP inset (`k_plate_seat_gap + 3
///   plate_thickness`) exactly the medium-slot row's; every box is mirror symmetric (`low[0] ==
///   -high[0]`), holds the row's inner end disc (`(±x, f + r cos a, u + r sin a)`), and lies inside
///   `spineRidgeBounds(suit)`. Pure, deterministic.
/// \todo ISSUE 26-12-01-05 DEEP: the tube-root socket's rounded top corners tear the scale skin
[[nodiscard]] std::vector<TubeRootSocket> tubeRootSockets(suit::SuitType suit,
                                                          double rear_inset_mm);

/// \brief The spine ridge as drawn (mm, body frame; negative inside): `spineRidgeOutsideMm(suit,
///   r, f, u, rear_inset_mm)` united smoothly with one neck per main pod, so every main trunk
///   leaves the foot through a neck wider than itself that tapers into it, and with one socket
///   per tube slot row whose root lies where the ridge is inset (`tubeRootSockets`), so the
///   resting tubes leave a block of the ridge rather than stand off it.
/// \pre `suit` valid; `rear_inset_mm` as `spineRidgeRearMm` (render/pack_ridge.hpp).
/// \detail With `S = spineRidgeOutsideMm(suit, r, f, u, rear_inset_mm)`, `k =
///   k_spine_foot_fillet_blend_mm`, `t = k_pack_shell_mm`, `smin_k` and `smax_k` as
///   render/pack_ridge.hpp, and `c = exhaustCarveMm(suitExhaustRays(suit), (|r|, f, u)) +
///   k_pack_cell_mm`. A neck, one per main pod (`isMainThruster`) of `thrusterRoots(suit)` with
///   its root's `point` and `tangent`, is the exact distance to the union of two solids: the
///   capsule of radius `k_spine_foot_neck_radius_mm` about the segment from `lead = point +
///   k_thruster_lead_in_mm * thrusterLeadDirection(tangent, (0, 0, 1), (0, 1, 0))`
///   (render/thruster_stalk.hpp: where a CORE trunk's drawn tube starts) to `point`, and the
///   round cone from the sphere of that radius on `point` to the sphere of
///   `k_spine_foot_fillet_radius_mm` on `tip = point + k_spine_foot_fillet_length_mm * tangent`
///   (the hull of the two spheres). `C` is the necks' union: each mirror pair by `smin_k`, the
///   pairs then folded by `smin_k` in the order of `suitThrusters`.
///   With the sockets of `tubeRootSockets(suit, rear_inset_mm)`, `S` is replaced everywhere below
///   by `S' = smin_{2t}(S, smax_{2t}(rbox_1, c), smax_{2t}(rbox_2, c), ...)` (folded left to
///   right; `rbox_i` the exact distance to socket `i`'s box with its edges rounded by `2t`,
///   `t = k_pack_shell_mm`); without sockets `S' = S`, and the value is the one below unchanged.
///   The value is `max(smin_k(S', smax_{2 t}(C, c)), min(S', max(c, P - f, B - u)))`, `P =
///   L.backpack_rear` the pack's rear plane (`L` as render/pack_ridge.hpp), `B =
///   spineRidgeBottomMm(suit)`; `S'` on a suit without necks. Consequences:
///   - at most `S'` everywhere;
///   - exactly `S'` wherever `C >= S' + k`;
///   - at `rear_inset_mm == 0` (and on the light at every inset) the value is the socketless one;
///   - every point of each socketed row's inner end disc rim, `(±base.right, base.forward +
///     radius cos a, base.up + radius sin a)`, has a value of at most 2 mm (measured: medium
///     1.06, heavy 1.85; the columns' carve lifts it from 0), and its centre is inside;
///   - on every shipped suit at its DEEP inset no point behind `P` (`f < P`) is inside and no
///     point with `exhaustCarveMm > -k_pack_cell_mm` is inside. Neither holds by construction:
///     `smin_{2t}` can lie up to `2t / 4` below the smaller of its two values, so a socket whose
///     surface met the ridge's near `P` or near a column could dip inside there; the shipped
///     sockets do not (measured up to 3 mm behind `P` around each socket: least value 0.54 on
///     the medium, 0.10 on the heavy). `spineRidgeDrawnBounds` still holds every inside point;
///   - `C` is at least the least neck's distance less `k`: `smin_k` is at least the smaller of
///     its two values less `k / 4`, a pair's union is one such step and the fold adds one per
///     further pair, and a suit has at most four main pods a side. So at every point farther
///     than `k_spine_foot_fillet_reach_mm + 2 k` from every main root's `point`, `C >= k`, and
///     there the value is `S'` where `S' <= 0` and positive where `S' > 0`: the drawn zero set
///     is the socketed ridge's;
///   - not negative where `c > 0` and `S' >= 0`, so, as the ridge itself, at no point with
///     `exhaustCarveMm > -k_pack_cell_mm` (no neck inside a firable column);
///   - not negative where `f < P` and `S' >= 0`: the necks add nothing behind the rear plane,
///     where the stows lie;
///   - every point below `B` is outside, as the ridge's;
///   - negative at `point + (k_spine_foot_fillet_length_mm / 2) * tangent` of every main root
///     (measured: the columns' carve leaves that point inside on every suit);
///   - `value(r) == value(-r)` exactly; pure, deterministic.
[[nodiscard]] double spineRidgeDrawnOutsideMm(suit::SuitType suit, double r, double f, double u,
                                              double rear_inset_mm = 0.0);

/// \brief The axis-aligned box the drawn spine ridge of `suit` lies in: `spineRidgeBounds(suit)`
///   (render/pack_ridge.hpp) grown to hold every neck's `lead`, `point` and `tip`
///   (`spineRidgeDrawnOutsideMm`) plus `k_spine_foot_neck_radius_mm + 2
///   k_spine_foot_fillet_blend_mm` on every axis (outside the ridge the drawn value is negative
///   only where the necks' union is below one blend width, which the unions keep within two of
///   the necks). No point outside it is inside `spineRidgeDrawnOutsideMm`, at any
///   `rear_inset_mm`; mirror symmetric (`low[0] == -high[0]`). Pure.
/// \pre `suit` valid.
[[nodiscard]] PackBounds spineRidgeDrawnBounds(suit::SuitType suit);

/// \brief `buildSpineRidgeMesh`'s mesh (render/pack_ridge.hpp) of `spineRidgeDrawnOutsideMm`
///   instead of `spineRidgeOutsideMm`: `buildPackSurfaceMesh` over `spineRidgeDrawnBounds(suit)`
///   with its low `up` lowered to at most `spineRidgeBottomMm(suit)` less two `k_pack_cell_mm`,
///   relative to `chest_joint`.
///   Every vertex `k_primary`; closed, non-empty, deterministic; every vertex within one cell of
///   the zero set of `spineRidgeDrawnOutsideMm`; no vertex below `spineRidgeBottomMm(suit)` less
///   `k_pack_cell_mm` in the body frame.
/// \pre `suit` valid; `rear_inset_mm` as `spineRidgeRearMm` (render/pack_ridge.hpp).
[[nodiscard]] EntityMeshData buildDrawnSpineRidgeMesh(suit::SuitType suit,
                                                      FrameOffsetMm chest_joint,
                                                      double rear_inset_mm);

}  // namespace unbound::render3d
