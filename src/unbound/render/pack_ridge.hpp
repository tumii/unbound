/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <array>
#include <optional>

#include "src/unbound/animation/pack_shell.hpp"
#include "src/unbound/render/entity_vertex.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/modelling/frame_offset.hpp"

// The drawn pack: the pack body of animation/pack_shell.hpp cut off at the lowest stow with a fall
// into the back below it, and the narrow spine ridge that replaces it on the suits without a
// panel. Mesh convention as render/suit_mesh.hpp. Pure; built at start-up.
namespace unbound::render3d {

/// \brief Signed value of the drawn pack ridge of `suit` (MERC's panel) at body-frame point `(r,
///   f, u)` (mm): negative inside; a bound, not an exact distance: do not hand it to `surfaceHit`.
/// \pre `suit` valid.
/// \detail With `t = k_pack_shell_mm`, `F = suitGeometry(suit).stow_floor_up`, `B =
///   spineRidgeBottomMm(suit)`, `P = L.backpack_rear`, `w_b` the bottom half width of
///   `packSpinePart(suit)` (`taper_bottom_half_right`, or `half_extents.right` when that is 0),
///   `smax_k(a, b) = -smin_k(-a, -b)` (`smin_k` as animation/pack_shell.hpp): the panel
///   `smax_{2t}(packBodyOutsideMm(suit, r, f, u), F - u)` united by `smin_{2t}` with the fall, then
///   `max(·, B - u, h, min(max(P - f, exhaustCarveMm(suitExhaustRays(suit), (|r|, f, u))), F + 2t -
///   u))`, `h` the largest `R + k_pack_orb_gap_mm - |(r, f, u) - c|` over the chest orbs. A chest
///   orb is a pod of `suitThrusters(suit)` with `thrusterBone(pod) == Bone::k_chest`,
///   `c` its signed centre `pod.center` and `R` its `pod.radius` (mm). The fall is the spine foot's
///   solid (`spineRidgeOutsideMm`'s foot: under the floor, rear on `spineRidgeRearMm(suit, u, 0)`,
///   front `k_spine_ridge_sink_mm` inside the core back, cut at `B`, carved by every firable column
///   plus one `k_pack_cell_mm`) at half width `w_b` at every height, neither flared nor rounded
///   at its lower corners, also carved smoothly by every chest orb's
///   cavity `R + k_pack_orb_gap_mm`. So below the floor the panel's lower end turns down in a
///   steep, smooth fall into the back across its full width. The panel-and-fall union is united by
///   `smin_{2t}` with the ridge's top extension, the same as `spineRidgeOutsideMm`'s (the anvil on
///   a suit with a socket off the ridge's top, else the shoulder arms of `spineShoulderArm`, none
///   where an arm has `end == corner`), before the hard clips; right after that union, on a suit
///   with an arm, `max(·, min(P - f, 2t - (D - k_spine_arm_radius_mm)))`, `D` the distance from
///   `(|r|, f, u)` to the arm's segment `corner`–`end` (the arm's rear cut). Consequences:
///   - no point within `2t` of the arm's capsule lies behind `P`;
///   - `value(r) == value(-r)` exactly; deterministic;
///   - every point below `B` is outside;
///   - every point below `F + 2t` behind `P`, and every point below `F + 2t` with
///     `exhaustCarveMm(...) > 0`, is outside;
///   - for `u >= F + 3t` and outside the top extension's box grown by `2t` (the anvil's box, or
///     the arm's capsule `corner`–`end` of radius `k_spine_arm_radius_mm`, both sides), wherever
///     `packBodyOutsideMm` is at most `u - F - 2t` the point is inside exactly where the body is
///     (same sign; the values may differ), and it is positive elsewhere: above three walls over
///     the floor the drawn solid is exactly the pack body's, and each of the body's cuts and
///     exhaust clearances holds there; the ridge has an inside there on every suit;
///   - `spineShoulderArm(suit).corner` is inside on every suit, so every shoulder root has a
///     solid to grow from (MERC's pack);
///   - for `u <= F - t`, every point with `|r| >= w_b + t` is outside (at the floor itself the
///     union's blend may move the cut face of a cowl by about a millimetre);
///   - the fall is solid: for every `u` in `[B + t, F - t]` and `|r| <= w_b - 2t` the point `(r,
///     spineRidgeRearMm(suit, u, 0) + 1, u)` is inside, unless a firable column or a chest orb's
///     cavity reaches it (`exhaustCarveMm > -(k_pack_cell_mm + 2t)` or within `R + g + 2t` of a
///     chest orb's centre there, `g = k_pack_orb_gap_mm`);
///   - every point within `R + k_pack_orb_gap_mm` of a chest orb's centre is outside.
///   Pure.
[[nodiscard]] double packRidgeOutsideMm(suit::SuitType suit, double r, double f, double u);

/// \brief The ridge of `suit` in the chest bone's frame (rest joint `chest_joint`):
///   `buildPackSurfaceMesh` (render/mount_mesh.hpp) of `packRidgeOutsideMm` over
///   `packShellBounds(suit)` with its low `up` set to `spineRidgeBottomMm(suit)` less two
///   `k_pack_cell_mm`, its high `forward` raised to at least `b_F + k_spine_ridge_sink_mm +
///   k_pack_shell_mm` (`b_F` the core back at the stow floor), its `|right|` to at least `w_b +
///   2 k_pack_shell_mm` (`w_b` as `packRidgeOutsideMm`), and grown to cover the top extension's
///   part of `spineRidgeBounds(suit)` (the anvil or the shoulder arms). Every vertex `k_primary`;
///   closed, non-empty, deterministic; no vertex below `spineRidgeBottomMm(suit)` less
///   `k_pack_cell_mm` in the body frame; some vertex below `F - k_pack_shell_mm` (the fall is
///   drawn); every vertex within one cell of the zero set; at most `k_suit_mesh_vertex_max`
///   vertices; at rest every vertex at least `k_stow_gap - 1 mm` from every stow solid and its
///   mirror, and outside every firable column.
/// \pre `suit` valid.
/// \todo ISSUE 26-10-20-07 Pack ridge look: shading streaks, dark on dark
/// \todo ISSUE 26-11-02-14 MERC's pack panel keeps a straight top ledge
[[nodiscard]] EntityMeshData buildPackRidgeMesh(suit::SuitType suit, FrameOffsetMm chest_joint);

/// \brief The spine ridge's top half width as a share of `bodySilhouette(p).chest`.
inline constexpr double k_spine_ridge_width_share = 0.35;

/// \brief The share of the spine ridge's depth at the stow floor, from the pack's rear plane to
///   the core back, over which its rear falls back to the core back below the floor
///   (engineering: a steep, smooth end).
inline constexpr double k_spine_ridge_fall_share = 0.5;

/// \brief The half width (mm) of the spine ridge's foot per suit, indexed by `suit::SuitType`
///   (light, medium, heavy): the light's carries the inner main pair side by side
///   (`k_root_inner_x_mm + k_thruster_stalk_radius_mm`), the medium's and heavy's 15 mm more for
///   the corner roots (engineering, measured). Each lies strictly between
///   `spineRidgeHalfWidthMm(suit, F)` and `spineRidgeHalfWidthMm(suit, T)`.
inline constexpr std::array<double, 3> k_spine_foot_half_width_mm{52.0, 67.0, 67.0};

/// \brief How much wider (mm) the spine ridge's foot is at its bottom `B` than at the stow floor
///   `F`, per suit (light, medium, heavy): the foot's half width grows linearly from
///   `k_spine_foot_half_width_mm[suit]` at `F` to that plus this at `B`, so the main trunks
///   leave a flared base (art, at least `k_thruster_stalk_radius_mm`, at most 45). The bound
///   that binds is `buildSpineRidgeMesh`'s `|right| <= W_t + k_pack_shell_mm` clause, which the
///   foot's vertices have to keep too: the foot's widest half width is `W + D` less what its
///   rounded corner and smooth unions take, and at 30 it stays under that limit by about 2 mm
///   on the light and the medium (measured; the heavy's limit is its anvil's and far off), so
///   a larger flare there needs a narrower corner or a wider ridge top.
inline constexpr std::array<double, 3> k_spine_foot_flare_mm{30.0, 30.0, 30.0};

/// \brief The share of `T - F` (from `T` down) the DEEP spine chevrons cover and the rear inset
///   holds over: the chevron stack's lowest point and the top of the inset's return lie at `u_c =
///   T - k_spine_ridge_inset_share (T - F)`.
inline constexpr double k_spine_ridge_inset_share = 0.75;

/// \brief How far (mm) the ridge's flat front lies inside the back.
inline constexpr double k_spine_ridge_sink_mm = 18.0;

/// \brief The step (mm) of `spineRidgeRearSeat`'s walk along a line.
inline constexpr double k_spine_seat_step_mm = 2.0;

/// \brief The height of the rounded crown closing the ridge of a suit without a socket on it, as
///   a share of the ridge's top half width.
inline constexpr double k_spine_ridge_crown_share = 1.0;

/// \brief The half width (mm) of the spine ridge's section of `suit` at body-frame height `up`:
///   `W_t (1 - x / 2)`, `W_t = k_spine_ridge_width_share * bodySilhouette(p).chest`, `x =
///   clamp((T - up) / (T - F), 0, 1)`, `T = L.backpack_top`, `F = stow_floor_up`, `p` the suit's
///   body proportions, `L = bodyLandmarks(p)`. So `W_t` at and above `T`, half of it at and below
///   `F`, linear between. The drawn ridge is this wide up to `c`; above `c` on a suit without a
///   socket on the ridge the crown scales it (`spineRidgeOutsideMm`). Pure.
/// \pre `suit` valid.
[[nodiscard]] double spineRidgeHalfWidthMm(suit::SuitType suit, double up);

/// \brief The highest height (mm, body frame) at which `suit`'s spine ridge is its plain section,
///   so a seat's normal turns with the section alone: `T - 3 k_pack_shell_mm` on a suit with a
///   socket on the ridge, under the boss's blend; on one without, the foot of the crown, `c = T -
///   h` as `spineRidgeOutsideMm` defines it; on a suit with a shoulder arm
///   (`spineShoulderArm(suit).end != .corner`) no higher than the arm's lowest point less
///   `k_spine_arm_radius_mm + 2 k_pack_shell_mm`, under the arm's blend. Pure.
/// \pre `suit` valid.
[[nodiscard]] double spineRidgeWholeSectionTopMm(suit::SuitType suit);

/// \brief The forward (mm) of the spine ridge's section rear on the mirror plane at height `up`.
/// \pre `suit` valid; `0 <= rear_inset_mm < min(-torsoHalfForwardAt(p, T), b_F) +
///   k_spine_ridge_sink_mm - L.backpack_rear`, `T = L.backpack_top`, so the section keeps a
///   depth at the top and at `F`.
/// \detail The plane is `Q(up) = L.backpack_rear + I(up)`, `I(up) = rear_inset_mm s(τ_I)`, `τ_I =
///   clamp((up - (u_c - D)) / D, 0, 1)`, `s(τ) = τ² (3 - 2 τ)`, `u_c = T -
///   k_spine_ridge_inset_share (T - F)`, `D = k_spine_ridge_fall_share rear_inset_mm`; `I ≡ 0` at
///   inset 0. For `up >= F` the rear is `Q(up)`; below `F`, `Q(F) + (b_F - Q(F)) s(τ)`, `τ =
///   clamp((F - up) / H, 0, 1)`, with `F = stow_floor_up`, `b_F = -torsoHalfForwardAt(p, F)` the
///   core back at `F`, `H = k_spine_ridge_fall_share (b_F - L.backpack_rear)` (independent of the
///   inset), `p` the suit's body proportions, `L = bodyLandmarks(p)`. Consequences: the rear is
///   `L.backpack_rear + rear_inset_mm` at and above `u_c`; the plain plane `L.backpack_rear` at and
///   below `u_c - D` down to `F`; between, `I` falls strictly monotonically as `up` falls; `b_F` at
///   and below `F - H` at every inset. With inset 0 the rear lies on the plane from above the top
///   down to `F`, never decreases as `up` falls and never lies behind the plane. On every shipped
///   suit and legal inset `u_c - D > F`, so at and below `F` the rear does not depend on the inset.
///   Above `c` on a suit without a socket on the ridge the crown scales the section's depth
///   (`spineRidgeOutsideMm`). Pure.
[[nodiscard]] double spineRidgeRearMm(suit::SuitType suit, double up, double rear_inset_mm = 0.0);

/// \brief The height (mm, body frame) the spine ridge of `suit` ends at: `F - H`, `F` and `H`
///   as `spineRidgeRearMm`. Strictly below `F`; every point below it is outside
///   `spineRidgeOutsideMm` at every inset. Pure.
/// \pre `suit` valid.
[[nodiscard]] double spineRidgeBottomMm(suit::SuitType suit);

/// \brief Signed value of the spine ridge of `suit` at body-frame point `(r, f, u)` (mm): negative
///   inside; a bound, not an exact distance: do not hand it to `surfaceHit`.
/// \pre as `spineRidgeRearMm`.
/// \detail The section, united by `smin_{2 t}` with the foot, then clipped: `max(·, B - u,
///   min(L.backpack_rear - f, F + 2 t - u))`, `B = spineRidgeBottomMm(suit)`. The section is a
///   half-ellipse down the back, width `spineRidgeHalfWidthMm`, rear
///   `spineRidgeRearMm`, flat front `k_spine_ridge_sink_mm` inside the back, joined on the light
///   and medium to the socket's boss of `packBodyOutsideMm` at the ridge's top, cut at
///   `spineRidgeBottomMm`, carved by every firable column plus one `k_pack_cell_mm`. Those two
///   suits end in a flat top at `T`, its edge rounded by `2 t`, the boss's seat. A suit without a
///   socket on the ridge (the heavy) has no flat top: above `c = T - h`, `h =
///   k_spine_ridge_crown_share W_t`, the crown scales the section's half width and depth by `sqrt(1
///   - ((u - c) / h)^2)`, so the section closes by `T`; `T` is an upper bound, `smax_t` rounds the
///   tip a little short of it. Below `c` the section is unscaled. The back line under the section
///   is linear in `x` between the core back at `T` and at `F`, so the surface does not stair-step
///   on the integer profile. The foot, with `W = k_spine_foot_half_width_mm[suit]`, `D =
///   k_spine_foot_flare_mm[suit]`, `a = |r|`, `ρ(u) = spineRidgeRearMm(suit, u, 0)`, `ρ' = ρ(u +
///   0.5) - ρ(u - 0.5)`, `front = b_F + k_spine_ridge_sink_mm`, and the half width `w(u) = W + D
///   clamp((F - u) / (F - B), 0, 1) - (2 t - sqrt((2 t)² - d²))`, `d = clamp(B + 2 t - u, 0, 2
///   t)`: `smax_{2 t}(a - w(u), (ρ(u) - f) / sqrt(1 + ρ'²))`, then `smax_t(·, u - F)`, then
///   `max(·, B - u, f - front)`, carved by every firable column plus one cell as the section. So
///   the foot is the fall below the stow floor, `W` wide at `F` and flaring linearly to `W + D` at
///   `B`, its lower outer corners rounded by a quarter circle of radius `2 t` (no tip: `w(B) = W
///   + D - 2 t`, `w(u) <= W + D` everywhere), its underside the fall's rear curve, its top at `F`
///   blended into the narrower stem above; it does not depend on the inset. The last clip keeps
///   every point below `B` outside and
///   the region behind the rear plane below `F + 2 t`, which the blend would otherwise fill; above
///   `F + 2 t` its second term is negative wherever the first is. On a suit with an arm socket off
///   the ridge's top (`|root.right| >= W_t`, the heavy) the anvil is united with that by `smin_{2
///   t}`: the box `|r| <= X`, `L.backpack_rear <= f <= G`, `T <= u <= U` with its edges rounded by
///   `2 t`, `X = max (|root.right| + k_arm_pad_radius_share j + 2 t)`, `U = max (root.up -
///   k_socket_depth_share[0] j) + t`, `G = max (root.forward + k_socket_sink_mm +
///   k_arm_pad_radius_share j) + t` over those sockets (`j` the joint radius,
///   render/mount_mesh.hpp's pad radius share), carved by every firable column plus one
///   `k_pack_cell_mm` and by the helmet's sweep: `smax_{k_neck_fillet_cut_round_mm}(·,
///   k_neck_fillet_gap_mm - helmetSweepOutsideMm(suit, r, f, u))` (render/neck_form.hpp). The
///   anvil's rear is `L.backpack_rear` at every inset. On a suit without the anvil whose shoulder
///   arm (`spineShoulderArm`) has `end != corner`, the arm takes the anvil's place: the capsule
///   of radius `k_spine_arm_radius_mm` about the segment `corner`–`end` at `|r|` (both sides),
///   carved like the anvil, united by `smin_{2 t}`; the result is then cut by `max(·, min(P -
///   f, 2 t - (D - k_spine_arm_radius_mm)))`, `P = L.backpack_rear` at every inset, `D` the
///   distance from `(|r|, f, u)` to the arm's segment (the arm's rear cut, which only removes
///   solid). The anvil or the arms are the ridge's top extension. Consequences, with `t =
///   k_pack_shell_mm`, `W_t`, `T`, `F`, `p`, `L` as `spineRidgeHalfWidthMm`:
///   - `value(r) == value(-r)` exactly;
///   - every point below `spineRidgeBottomMm(suit)` is outside;
///   - every point with `|r| >= W_t + t` and `u <= T - 2 t` outside the arm's capsule grown by
///     `2 t` is outside (the back shows either side), on a suit without an anvil or arm at every
///     height; with the anvil, every point with `|r| >= X + t` or `u >= U + t` is outside; for `u
///     <= F` every point with `|r| >= W + D + t` is outside;
///   - every point on the segment `corner`–`end` of `spineShoulderArm(suit)` is inside;
///   - every point behind `L.backpack_rear` and below `T - 3 t` is outside (the stows' plane;
///     near the arm by its rear cut), and no point within `2 t` of the arm's capsule lies behind
///     `L.backpack_rear` at any height;
///   - every point with `exhaustCarveMm(suitExhaustRays(suit), p) > -k_pack_cell_mm` is outside;
///   - the foot's underside is solid: for every `u` in `[B + t, F - t]` and `|r| <= W - 2 t`, the
///     point `(r, ρ(u) + 1, u)` is inside unless a firable column's rounded rim reaches it
///     (`exhaustCarveMm > -(k_pack_cell_mm + 2 t)` there: the carve's `smax_{2 t}` blend lifts
///     points up to `2 t` past the column's own exclusion);
///   - on the mirror plane the ridge's actual rear stays within one shell wall of the rule: for `F
///     + 2 t <= u <= T - 3 t` (on a suit without a socket on the ridge up to `min(T - 3 t, c)`) and
///     every legal inset, `spineRidgeRearSeat(suit, 0, u, rear_inset_mm)` exists and its `point[1]`
///     lies in `[spineRidgeRearMm(suit, u, rear_inset_mm) - 0.01, spineRidgeRearMm(suit, u,
///     rear_inset_mm) + k_pack_shell_mm]`. The lower bound holds by construction (the smooth cuts
///     only remove solid); the upper bound is measured: the exhaust columns that rise just behind
///     the pack's rear plane (the main orbs' upward clearance rays) carve the ridge to within one
///     cell of that plane, and their rounded rim moves the rear forward by less than one wall;
///     below `F + 2 t` the foot's blend moves the rear by a few mm,
///     unbounded here;
///   - `(0, -torsoHalfForwardAt(p, u) + 1, u)`, one millimetre inside the core back, is inside for
///     `F - H / 2 <= u <= T - 3 t`, with the same exception: no gap between the ridge and the back
///     (on every suit, crown included);
///   - every socket's cup bottom `root + (0, k_socket_sink_mm, -k_socket_depth_share[0] j)`, `j`
///     its joint radius, is inside on every suit (in the boss on the light and medium, in the
///     anvil on the heavy); on a suit with an anvil so is every point of an off-ridge socket's
///     cup bottom circle (radius `k_socket_radius_share[0] j + k_socket_radius_extra_mm[0]` about
///     it, horizontal); on the light and medium that circle is not promised inside (parts of it
///     lie outside the boss);
///   - under every point of an off-ridge socket's pad cone (`buildArmPadMesh`'s profile from the
///     bottom circle to the top band's lower circle) the ridge or the drawn torso
///     (`suitBody(suit)`'s yoke, chest, neck and shoulder joints) starts within `k_pack_shell_mm /
///     2` straight below;
///   - every inside point at or above `T` has `helmetSweepOutsideMm(suit, r, f, u) >=
///     k_neck_fillet_gap_mm`;
///   - the crown's clauses hold below `T - 2 t` on a suit with an anvil (above it the anvil's
///     bottom blends in); there, unlike the crown, some point on the mirror plane just above `T`
///     is inside (measured on the heavy: `(0, -200, T + 0.5)` at -0.21).
///   With `rear_inset_mm` every consequence but the core-back one holds, outside the arm's capsule
///   grown by `2 t` (the arm does not follow the inset: it may stand behind the moved plane down
///   to `L.backpack_rear`), with
///   `spineRidgeRearMm(suit, u, rear_inset_mm)` for the rear and `L.backpack_rear + I(u)`
///   (`spineRidgeRearMm`'s `I`) for the rear plane. The core-back point, with its stated exception,
///   is inside only where `spineRidgeRearMm(suit, u, rear_inset_mm) <= back` and, on a suit without
///   a socket on the ridge, up to `min(T - 3 t, c)`, and the `< 1` mm bound does not hold;
///   elsewhere the rear lies inside the body, so no gap can show. The inset moves the section's
///   rear and so its depth, the crown scaling that depth; the crown's height and `c` do not change,
///   nor does the socket's boss, which stays on `L.backpack_rear` above `T - 3 t`. Pure,
///   deterministic.
[[nodiscard]] double spineRidgeOutsideMm(suit::SuitType suit, double r, double f, double u,
                                         double rear_inset_mm = 0.0);

/// \brief The axis-aligned box the spine ridge of `suit` lies in: no point outside it is inside
///   `spineRidgeOutsideMm`, at any `rear_inset_mm`, and it is mirror
///   symmetric (`low[0] == -high[0]`); its low `up` is at most `spineRidgeBottomMm(suit) - 2
///   k_pack_shell_mm`; its `high[0]` is at least `k_spine_foot_half_width_mm[suit] +
///   k_spine_foot_flare_mm[suit] + 2 k_pack_shell_mm` (the flared foot). On a suit with an anvil
///   (`spineRidgeOutsideMm`'s `X`, `U`, `G`) it also covers `|right| <= X + 2 k_pack_shell_mm`,
///   `forward <= G + k_pack_shell_mm` and `up <= U + 2 k_pack_shell_mm`; on a suit with shoulder
///   arms, the box of `corner` and `end`
///   (`spineShoulderArm`) and their mirrors grown by `k_spine_arm_radius_mm + 2
///   k_pack_shell_mm`. Pure.
/// \pre `suit` valid.
[[nodiscard]] PackBounds spineRidgeBounds(suit::SuitType suit);

/// \brief The heavy's anvil as `spineRidgeOutsideMm` builds it, body frame (mm): `half_width`
///   `X`, `front` `G`, `top` `U` (its rear is `L.backpack_rear`, its bottom `T =
///   L.backpack_top`).
struct SpineAnvil {
    double half_width = 0.0;
    double front = 0.0;
    double top = 0.0;
};

/// \brief The anvil of `suit`'s spine ridge, or nullopt on a suit without one (no arm socket
///   off the ridge's top: the light and the medium).
/// \pre `suit` valid.
/// \detail The same `X`, `G`, `U` as `spineRidgeOutsideMm`'s Doxygen defines. Consequences on a
///   suit with an anvil: `X > spineRidgeHalfWidthMm(suit, T)`, `U > T`, `G > L.backpack_rear`;
///   `(0, (L.backpack_rear + G) / 2, (T + U) / 2)` and `(X - 2t, (L.backpack_rear + G) / 2,
///   U - 2t)` lie inside `spineRidgeOutsideMm` unless a firable column or the helmet's sweep carves
///   them; `spineRidgeBounds(suit)` covers `|right| <= X + 2t`, `forward <= G + t`, `up <= U + 2t`
///   (`t = k_pack_shell_mm`). Pure, deterministic.
[[nodiscard]] std::optional<SpineAnvil> spineAnvil(suit::SuitType suit);

/// \brief A shoulder arm's reach: its end lies at `|right| = k_spine_arm_reach_share |J.right|`,
///   `J` the drawn shoulder joint, unless a firable column stops it first (engineering).
inline constexpr double k_spine_arm_reach_share = 0.75;
/// \brief A shoulder arm's radius (mm): the thruster trunk's, so the trunk leaves the arm's tip
///   at its own thickness (engineering, measured: 33 mm left a medium arm 3.78 mm off a stow).
inline constexpr double k_spine_arm_radius_mm = 25.0;

/// \brief Where a suit's right shoulder trunk leaves the ridge from: `corner` the point inside the
///   ridge's top corner the trunk's line starts at, `end` the shoulder arm's end (`end == corner`
///   without an arm: on a suit with the anvil, or when the columns leave no room).
struct SpineShoulderArm {
    std::array<double, 3> corner{};
    std::array<double, 3> end{};
};

/// \brief The right shoulder arm of `suit`, body frame at rest (the left is its mirror in `right`).
/// \pre `suit` valid.
/// \detail With `t = k_pack_shell_mm`, `W_t`, `T`, `P = L.backpack_rear` as
///   `spineRidgeHalfWidthMm`, `c` the right `k_shoulder` orb's centre of `suitThrusters(suit)`,
///   `J` the drawn right shoulder joint of `suitBody(suit)`:
///   - on a suit with the anvil (`X`, `U` as `spineRidgeOutsideMm`): `corner = (X - 2t, P + 3t, U
///     - 2t)`, `end = corner`;
///   - otherwise `corner = (W_t - 2t, (P + front_T) / 2, T - 2t)`, `front_T =
///     -torsoHalfForwardAt(p, T) + k_spine_ridge_sink_mm` (the ridge's flat front at `T`), and
///     `end = corner + s (c - corner)`, `s = min(s_share, s_clear)`, `s_share = max(0,
///     (k_spine_arm_reach_share |J.right| - corner.right) / (c.right - corner.right))`, `s_clear`
///     the last `s` of the grid `0, 0.002, 0.004, …` (at most `s_share`) up to which every grid
///     point's `exhaustCarveMm(suitExhaustRays(suit), (|right|, forward, up))` is at most
///     `-(k_pack_cell_mm + k_spine_arm_radius_mm)` (0 when `corner` itself fails).
///   Consequences: `corner` lies inside `spineRidgeOutsideMm` and `packRidgeOutsideMm`; `end` lies
///   on the segment from `corner` toward `c`, on a suit without the anvil its `right` at most
///   `k_spine_arm_reach_share |J.right|`; every point within `k_spine_arm_radius_mm` of the segment
///   `corner`–`end` keeps `exhaustCarveMm <= -k_pack_cell_mm`. Pure, deterministic, built once per
///   suit.
[[nodiscard]] SpineShoulderArm spineShoulderArm(suit::SuitType suit);

/// \brief The spine ridge of `suit` in the chest bone's frame (rest joint `chest_joint`):
///   `buildPackSurfaceMesh` of `spineRidgeOutsideMm` over `spineRidgeBounds(suit)` with its low
///   `up` set to `spineRidgeBottomMm(suit)` less two `k_pack_cell_mm`, `rear_inset_mm` as
///   `spineRidgeOutsideMm`. Every vertex `k_primary`; closed,
///   non-empty, deterministic; outward; no vertex below `spineRidgeBottomMm(suit)` less
///   `k_pack_cell_mm` in the body frame; every vertex within one cell of the zero set; at most
///   `k_suit_mesh_vertex_max` vertices; at rest every vertex at least `k_stow_gap - 1 mm` from
///   every stow solid of `armLayoutStows(suit)` and each solid's mirror image in `x`, and outside
///   every firable column; within `k_suit_mesh_envelope_tolerance_mm` (surface-net rounding) every
///   vertex has `|right| <= W_t + k_pack_shell_mm` outside the arms' capsules grown by 2
///   `k_pack_shell_mm` (on a suit with an anvil only below `T - 2 k_pack_shell_mm`, and `|right|
///   <= X + k_pack_shell_mm` everywhere, `X` as `spineRidgeOutsideMm`); below `T - 3
///   k_pack_shell_mm` `forward >= L.backpack_rear`, and from `u_c + k_pack_cell_mm` (`u_c` as
///   `spineRidgeRearMm`) up to there, outside the arms' capsules grown by 2 `k_pack_shell_mm`,
///   `forward >= L.backpack_rear + rear_inset_mm`.
/// \pre as `spineRidgeRearMm`.
[[nodiscard]] EntityMeshData buildSpineRidgeMesh(suit::SuitType suit, FrameOffsetMm chest_joint,
                                                 double rear_inset_mm = 0.0);

/// \brief A point on the spine ridge's rear and the outward unit normal there, body frame
///   `(right, forward, up)`, mm.
struct SpineRidgeSeat {
    std::array<double, 3> point{};
    std::array<double, 3> normal{};
};

/// \brief Where the line `(r, ·, u)` first meets the spine ridge coming from behind, within 0.01
///   mm of the zero set; `normal` the unit gradient of `spineRidgeOutsideMm` by central differences
///   of half step 1 mm, so it points outward and `normal.forward < 0`. nullopt where the line
///   misses the ridge: below `T - 3 k_pack_shell_mm`, with `|r|` past the larger of
///   `spineRidgeHalfWidthMm(suit, u)` and, for `u <= F + 2 k_pack_shell_mm` (the foot's top blends
///   into the stem up to there), `k_spine_foot_half_width_mm[suit] +
///   k_spine_foot_flare_mm[suit]`, plus `k_pack_shell_mm`; below
///   `spineRidgeBottomMm(suit)`; (the flank clause only below the shoulder arm's band, `u <
///   min(corner.up, end.up) - k_spine_arm_radius_mm - 2 k_pack_shell_mm` of `spineShoulderArm`, on
///   a suit with an arm); above its top: the crown's, closing just below `T`, on a suit with
///   neither a socket on the ridge nor an anvil; on a suit with an anvil every `u >= U`
///   (`spineRidgeOutsideMm`'s `U`; the top edge is rounded, so the line already misses at `U`).
///   On a suit with an anvil, for `T + 2 k_pack_shell_mm <= u <= U - 2 k_pack_shell_mm` and `|r|
///   <= X - 2 k_pack_shell_mm` at every legal inset, the seat exists and `point[1] -
///   L.backpack_rear` lies in `[-0.01, k_pack_shell_mm]`: the anvil's rear face on the rear
///   plane (measured on the heavy: at most 4 mm forward, the firable columns carving none of that
///   face); nearer `T` or `U` the box's rear edges, rounded by `2 k_pack_shell_mm`, move the seat
///   forward. Across the foot's
///   underside the line hits near the fall's rear: for every `u` in `[B + k_pack_shell_mm, F -
///   k_pack_shell_mm]` and `|r| <= k_spine_foot_half_width_mm[suit] - 2 k_pack_shell_mm` with `(r,
///   ρ(u), u)` outside every firable column's rounded rim (`exhaustCarveMm > -(k_pack_cell_mm + 2
///   k_pack_shell_mm)` there), `B = spineRidgeBottomMm(suit)`, `ρ(u) = spineRidgeRearMm(suit, u,
///   0)`, the seat exists at every legal inset with `ρ(u) - point[1] <= k_pack_shell_mm sqrt(1 +
///   ρ'²)` and `point[1] - ρ(u) <= k_pack_shell_mm`, `ρ' = ρ(u + 0.5) - ρ(u - 0.5)` (measured: the
///   foot's value is the distance normal to the fall, so its blend moves the zero set along
///   `forward` by up to that factor more). The line is walked in steps of `k_spine_seat_step_mm`,
///   so a sliver thinner than one step can be passed. `r` and `-r` give mirrored seats. Pure,
///   deterministic.
/// \pre as `spineRidgeRearMm`.
[[nodiscard]] std::optional<SpineRidgeSeat> spineRidgeRearSeat(suit::SuitType suit, double r,
                                                               double u, double rear_inset_mm);

}  // namespace unbound::render3d
