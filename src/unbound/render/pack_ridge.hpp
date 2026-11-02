#pragma once

#include <array>
#include <optional>

#include "src/unbound/animation/pack_shell.hpp"
#include "src/unbound/render/entity_vertex.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/modelling/frame_offset.hpp"

// The drawn pack: the pack body of animation/pack_shell.hpp cut off at the lowest stow, and the
// narrow spine ridge that replaces it on the suits without a panel. Mesh convention as
// render/suit_mesh.hpp. Pure; built at start-up.
namespace unbound::render3d {

/// \brief Signed value of the drawn pack ridge of `suit` at body-frame point `(r, f, u)` (mm):
///   negative inside; a bound, not an exact distance.
/// \pre `suit` valid.
/// \detail `smax_{2 t}(packBodyOutsideMm(suit, r, f, u), floor - u)`, `floor =
///   suitGeometry(suit).stow_floor_up`, `t = k_pack_shell_mm`, `smax_k(a, b) = -smin_k(-a, -b)`
///   (`smin_k` as animation/pack_shell.hpp). Consequences: value >= the pack body's everywhere, so
///   every point outside the pack body is outside, and each of the body's cuts and exhaust
///   clearances holds; every point below `floor` is outside; the ridge has an inside above
///   `floor`, on every suit; every point at least `3 t` above
///   `floor` has exactly the body's value, because the body is never below `-t`; `value(r) ==
///   value(-r)` exactly. The rounding raises the value by up to `t / 2` near the cut, so this is
///   not a lower bound of the Euclidean distance: do not hand it to `surfaceHit`. Pure,
///   deterministic.
[[nodiscard]] double packRidgeOutsideMm(suit::SuitType suit, double r, double f, double u);

/// \brief The ridge of `suit` in the chest bone's frame (rest joint `chest_joint`), as
///   `buildPackShellMesh` builds the shell: `buildPackSurfaceMesh` (render/mount_mesh.hpp) of
///   `packRidgeOutsideMm` over `packShellBounds(suit)` with its low `up` set to `floor` less two
///   `k_pack_cell_mm`. Every vertex `k_primary`; closed, non-empty, deterministic; no vertex below
///   `floor` less `k_pack_cell_mm` in the body frame; every vertex within one cell of the ridge's
///   zero set; at most `k_suit_mesh_vertex_max` vertices.
/// \pre `suit` valid.
/// \todo ISSUE 26-10-20-07 Pack ridge look: shading streaks, dark on dark
/// \todo ISSUE 26-11-02-14 MERC's pack panel keeps a hanging lower end and a straight top ledge
[[nodiscard]] EntityMeshData buildPackRidgeMesh(suit::SuitType suit, FrameOffsetMm chest_joint);

/// \brief The spine ridge's top half width as a share of `bodySilhouette(p).chest`.
inline constexpr double k_spine_ridge_width_share = 0.35;

/// \brief The share of the ridge's height, from the top, over which its rear stays on the pack's
///   rear plane.
inline constexpr double k_spine_ridge_knee_share = 0.35;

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

/// \brief The height `c` (mm, body frame) where the crown of `suit`'s spine ridge starts, `T - h`
///   as `spineRidgeOutsideMm` states; nullopt on a suit with a socket on the ridge, which has no
///   crown. Pure.
/// \pre `suit` valid.
[[nodiscard]] std::optional<double> spineRidgeCrownFootMm(suit::SuitType suit);

/// \brief The highest height (mm, body frame) at which `suit`'s spine ridge is its plain section,
///   so a seat's normal turns with the section alone: `T - 3 k_pack_shell_mm` on a suit with a
///   socket on the ridge, under the boss's blend; the crown's foot `c` on one without. Pure.
/// \pre `suit` valid.
[[nodiscard]] double spineRidgeWholeSectionTopMm(suit::SuitType suit);

/// \brief The `forward` (mm) of the spine ridge's section rear on the mirror plane at height `up`:
///   `L.backpack_rear` for `x <= k_spine_ridge_knee_share`, then eased by `τ² (3 - 2 τ)`, `τ = (x -
///   κ) / (1 - κ)`, to the core back `-torsoHalfForwardAt(p, F)` at `x = 1`, with `x`, `L`, `p`
///   and `F` as `spineRidgeHalfWidthMm`, `κ = k_spine_ridge_knee_share`. Never decreases as `up`
///   falls; never behind `L.backpack_rear`. Above `c` on a suit without a socket on the ridge the
///   crown scales the section's depth (`spineRidgeOutsideMm`). With `rear_inset_mm` the top plane
///   is `L.backpack_rear + rear_inset_mm`, eased from there the same way, so the value at and below
///   `F` is unchanged and the result is never behind the moved plane. Inset 0 is the plain ridge.
///   Pure.
/// \pre `suit` valid; `0 <= rear_inset_mm < -torsoHalfForwardAt(p, T) + k_spine_ridge_sink_mm -
///   L.backpack_rear`, so the section keeps a depth at the top.
[[nodiscard]] double spineRidgeRearMm(suit::SuitType suit, double up, double rear_inset_mm = 0.0);

/// \brief Signed value of the spine ridge of `suit` at body-frame point `(r, f, u)` (mm): negative
///   inside; a bound, not an exact distance: do not hand it to `surfaceHit`.
/// \pre `suit` valid.
/// \detail A half-ellipse section down the back, width `spineRidgeHalfWidthMm`, rear
///   `spineRidgeRearMm`, flat front `k_spine_ridge_sink_mm` inside the back, joined on the light
///   and medium to the socket's boss of `packBodyOutsideMm` at the ridge's top, cut at the stow
///   floor, carved by every firable column plus one `k_pack_cell_mm`. Those two suits end in a
///   flat top at `T`, its edge rounded by `2 t`, the boss's seat. A suit without a socket on the
///   ridge (the heavy) has no flat top: above `c = T - h`, `h = k_spine_ridge_crown_share W_t`, the
///   crown scales the section's half width and depth by `sqrt(1 - ((u - c) / h)^2)`, so the solid
///   closes by `T`; `T` is an upper bound, `smax_t` rounds the tip a little short of it. Below `c`
///   the section is unscaled. The back line under the section is linear in `x` between the core
///   back at `T` and at `F`, so the surface does not stair-step on the integer profile.
///   Consequences, with `t = k_pack_shell_mm`, `W_t`, `T`, `F`, `p`, `L` as
///   `spineRidgeHalfWidthMm`:
///   - `value(r) == value(-r)` exactly;
///   - every point below `F` is outside;
///   - every point with `|r| >= W_t + t` is outside (the back shows either side);
///   - every point behind `L.backpack_rear` and below `T - 3 t` is outside (the stows' plane);
///   - every point with `exhaustCarveMm(suitExhaustRays(suit), p) > -k_pack_cell_mm` is outside;
///   - `(0, spineRidgeRearMm(suit, u) + 1, u)` is inside for `F + 3 t <= u <= T - 3 t`, on a suit
///     without a socket on the ridge only up to `min(T - 3 t, c)`, except within a column's rounded
///     rim (`exhaustCarveMm(...) > -(k_pack_cell_mm + 2 t)` there);
///   - `(0, -torsoHalfForwardAt(p, u) + 1, u)`, one millimetre inside the core back, is inside for
///     `F + 4 t <= u <= T - 3 t` with the same exception: no gap between the ridge and the back
///     (on every suit, crown included; below `F + 4 t` the eased rear passes that point, with
///     `spineRidgeRearMm(suit, u) - (back + 1) < 1` mm, `back = -torsoHalfForwardAt(p, u)`);
///   - with a socket root on the ridge (`|root.right| < W_t`: light, medium) the socket's cup
///     bottom `root + (0, k_socket_sink_mm, -k_socket_depth_share[0] j)`, `j` its joint radius, is
///     inside; a suit without a socket on the ridge (the heavy) has every socket's cup bottom
///     outside it.
///   With `rear_inset_mm` every consequence but the core-back one holds with
///   `spineRidgeRearMm(suit, u, rear_inset_mm)` for the rear and `L.backpack_rear + rear_inset_mm`
///   for the rear plane. The core-back point, with its stated exception, is inside only where
///   `spineRidgeRearMm(suit, u, rear_inset_mm) <= back` and, on a suit without a socket on the
///   ridge, up to `min(T - 3 t, c)`, and the `< 1` mm bound does not hold; elsewhere the rear lies
///   inside the body, so no gap can show. The inset moves the
///   section's rear and so its depth, the crown scaling that depth; the crown's height and `c` do
///   not change, nor does the socket's boss, which stays on `L.backpack_rear` above `T - 3 t`.
///   Pure, deterministic.
/// \pre as `spineRidgeRearMm`.
[[nodiscard]] double spineRidgeOutsideMm(suit::SuitType suit, double r, double f, double u,
                                         double rear_inset_mm = 0.0);

/// \brief The axis-aligned box the spine ridge of `suit` lies in: no point outside it is inside
///   `spineRidgeOutsideMm`, at any `rear_inset_mm` (an inset only removes solid), and it is mirror
///   symmetric (`low[0] == -high[0]`). Pure.
/// \pre `suit` valid.
[[nodiscard]] PackBounds spineRidgeBounds(suit::SuitType suit);

/// \brief The spine ridge of `suit` in the chest bone's frame (rest joint `chest_joint`):
///   `buildPackSurfaceMesh` of `spineRidgeOutsideMm` over `spineRidgeBounds(suit)` with its low
///   `up` set to the stow floor less two `k_pack_cell_mm`, `rear_inset_mm` as
///   `spineRidgeOutsideMm`. Every vertex `k_primary`; closed,
///   non-empty, deterministic; outward; no vertex below the floor less `k_pack_cell_mm` in the
///   body frame; every vertex within one cell of the zero set; at most `k_suit_mesh_vertex_max`
///   vertices; at rest every vertex at least `k_stow_gap - 1 mm` from every stow solid of
///   `armLayoutStows(suit)` and each solid's mirror image in `x`, and outside every firable column;
///   within `k_suit_mesh_envelope_tolerance_mm` (surface-net rounding) every vertex has `|right| <=
///   W_t + k_pack_shell_mm` and, below `T - 3 k_pack_shell_mm`, `forward >= L.backpack_rear +
///   rear_inset_mm`.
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
///   misses the ridge: below `T - 3 k_pack_shell_mm`, with `|r|` past `spineRidgeHalfWidthMm(suit,
///   u)` plus `k_pack_shell_mm`; below the floor; above its top, which on a suit without a
///   socket on the ridge means the crown, closing just below `T`. The line is walked in steps of
///   `k_spine_seat_step_mm`, so a sliver thinner than one step can be passed. `r` and `-r` give
///   mirrored seats. Pure, deterministic.
/// \pre as `spineRidgeRearMm`.
[[nodiscard]] std::optional<SpineRidgeSeat> spineRidgeRearSeat(suit::SuitType suit, double r,
                                                               double u, double rear_inset_mm);

}  // namespace unbound::render3d
