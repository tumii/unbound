/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <array>
#include <cstdint>
#include <span>

#include "src/unbound/render/entity_vertex.hpp"
#include "src/unbound/render/mesh_quality.hpp"
#include "src/unbound/render/surface_nets.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/modelling/frame_offset.hpp"
#include "unbound/modelling/suit/thruster.hpp"
#include "unbound/modelling/suit/thruster_field.hpp"

// The boot of a suit as a solid, the carve its heel orbs cut into it (a round socket per orb and
// the orb's firing cone about its main directions), and the mesh of the carved boot. The boot lies
// in its bone's mesh frame (mm, `(x, y, z) = (right, up, forward)` minus the bone's rest joint);
// the carve is given in the body frame (right, forward, up), mm. `body(p)` below moves a
// mesh-frame point `p` of a bone with rest joint `joint` to the body frame: `(p[0] + joint.right,
// p[2] + joint.forward, p[1] + joint.up)`. Pure; presentation only; `buildSuitMeshes`
// (render/suit_mesh.hpp) builds the `k_foot` bases with it.
namespace unbound::render3d {

/// \brief One profile ring of the boot: `along` the share from the heel face (0) to the toe face
///   (1), `width` a share of the box's half width, `depth` the ring's full height as a share of
///   the box's full height.
struct BootProfileRing {
    double along;
    double width;
    double depth;
};

/// \brief The boot's six profile rings, `along` strictly rising from 0 to 1.
inline constexpr std::array<BootProfileRing, 6> k_boot_profile{{
    {0.0, 0.6, 0.75},
    {0.1, 0.88, 0.95},
    {0.35, 0.95, 1.0},
    {0.65, 1.0, 0.7},
    {0.88, 0.85, 0.5},
    {1.0, 0.5, 0.3},
}};

/// \brief The surface-nets cell (mm) of a carved boot at `k_high` (engineering: as the thruster
///   housing's).
inline constexpr double k_boot_cell_mm = 4.0;

/// \brief The half-angle (degrees) of a heel orb's carve cone about its main-direction hull (the
///   orb's firing range `k_heel_fire_cone`, modelling/suit/thruster_field.hpp, plus 5 degrees of
///   slack).
inline constexpr double k_heel_carve_cone_deg = 60.0;
static_assert(k_heel_carve_cone_deg == k_heel_fire_cone.numerical_value_in(deg) + 5.0);

/// \brief A boot box in its bone's mesh frame (mm, `(x, y, z) = (right, up, forward)`): centre and
///   half sizes; sole `center[1] - half[1]`, heel face `center[2] - half[2]`.
struct BootBox {
    std::array<double, 3> center;
    std::array<double, 3> half;
};

/// \brief The half width, in `along`, of the stretch about each inner profile ring over which the
///   round boot solid eases from one taper into the next (`bootEasedRingAt`; engineering: about
///   four cells of a medium boot to either side, so the surface nets shade across the bend).
inline constexpr double k_boot_ease_along = 0.04;

/// \brief The form of the boot solid (`bootSolidOutsideMm`). `k_round`: the eased rings'
///   ellipses between a flat heel face and a flat toe face (the capped smooth boot).
///   `k_octagon`: the convex octagons through the linear rings' points at `t = 2 pi j / 8` (`(A
///   cos t, B sin t)` about the ring centre) between flat end faces, the faceted boot.
///   `k_nosed`: as `k_round` with the rims of both end faces rounded off, so heel and toe close
///   in a dome without an edge (the skin boot).
enum class BootSection : std::uint8_t { k_round, k_octagon, k_nosed };

/// \brief One ring of a boot: its semi-axes along `x` (`half_width`) and `y` (`half_height`) and
///   its centre.
struct BootRing {
    double half_width;
    double half_height;
    std::array<double, 3> center;
};

/// \brief The ring of `box` at share `along`: semi-axes `A = half[0] width(along)`, `B = half[1]
///   depth(along)`, centre `(center[0], sole + B, heel + 2 half[2] along)`, `width`/`depth` linear
///   between neighbouring `k_boot_profile` rings, `along` clamped to [0, 1]. Pure.
[[nodiscard]] BootRing bootRingAt(BootBox const& box, double along);

/// \brief The ring of the round boot solid of `box` at share `along`: as `bootRingAt`, but with
///   `width` and `depth` eased across each inner profile ring. With ring `i` (`0 < i < 5`) at
///   `a_i` with value `v_i`, the linear slopes `s-` before and `s+` after it and `e =
///   k_boot_ease_along`: for `|along - a_i| < e` the value is `v_i + s- (along - a_i) + (s+ - s-)
///   (along - a_i + e)^2 / (4 e)`, elsewhere the linear one. `along` clamped to [0, 1]. Pure.
/// \detail The eased `width` and `depth` are continuous with a continuous slope over [0, 1]; they
///   equal `bootRingAt`'s outside the eased stretches (so at along 0 and 1 and at the middle of
///   every stretch between two rings) and differ from them by at most `|s+ - s-| e / 4` (at the
///   ring): below where the taper bends inward (`s+ < s-`, every ring of `width` and all of
///   `depth`'s but the one at 0.65), above by under 0.002 at `depth`'s ring at 0.65. The stretches
///   do not overlap and lie inside [0, 1].
[[nodiscard]] BootRing bootEasedRingAt(BootBox const& box, double along);

/// \brief Signed value (mm; negative inside; a bound, not an exact distance) of the boot solid
///   at `p`. With `heel_face = heel - p[2]`, `toe_face = p[2] - (heel + 2 half[2])`, `ends =
///   max(heel_face, toe_face)`, and `(dx, dy)` being `p` from the centre of the ring (semi-axes
///   `A`, `B`) at `p`'s `along` (`(p[2] - heel) / (2 half[2])`, clamped):
///   - `k_octagon`: `max(section, ends)`, the ring `bootRingAt`'s and `section` the largest
///     signed distance to the octagon's eight edge lines (outward normals);
///   - `k_round`: `max(section, ends)`, the ring `bootEasedRingAt`'s and `section = (sqrt((dx/A)^2
///     + (dy/B)^2) - 1) min(A, B)`;
///   - `k_nosed`: `max(section, ends) + max(k - |section - ends|, 0)^2 / (4 k)` with `k_round`'s
///     ring and `section` and `k = half[1] k_boot_profile.back().depth` (the toe ring's half
///     height): a smooth maximum, never below `k_round`'s value and equal to it wherever `section`
///     and `ends` differ by `k` or more.
///   So for `k_octagon` every ring point at `t = 2 pi j / 8` of `bootRingAt` at any `along` in
///   [0, 1] has value 0 within 1e-9, and for `k_round` every such point of `bootEasedRingAt`
///   (`bootRingAt`'s at along 0 and 1). For every section every point with `|dx| > A` at its
///   `along` is outside, the value is even in `p[0] - center[0]`, and no point behind the heel
///   face or past the toe face is inside; for `k_octagon` and `k_round` the ring centre is inside
///   for `along` in (0, 1). The `k_nosed` solid lies inside the `k_round` one. When `half[0] >=
///   0.6 half[1]` (every shipped box), the `k_nosed` ring centre is inside for `along` in (0, 1)
///   too and the `k_nosed` solid reaches the heel and toe planes at the end rings' centres; for a
///   narrower box neither is claimed. Pure.
/// \pre every `half` component > 0.
[[nodiscard]] double bootSolidOutsideMm(BootBox const& box, BootSection section,
                                        std::array<double, 3> const& p);

/// \brief The exhaust column radius (mm) of orb `pod`, as `suitExhaustRays`
///   (animation/thruster_firing.hpp) uses it: `k_pod_outlet_radius_share R +
///   k_thruster_exhaust_margin + k_pack_carve_extra_mm`, `R` the orb's radius. Pure.
[[nodiscard]] double heelColumnRadiusMm(ThrusterGeometry const& pod);

/// \brief How far body-frame `q` (mm) lies inside heel orb `pod`'s carve cone: with `c` the orb's
///   centre, `σ = +1` when `c.right > 0` else `-1`, `w = (σ (q.right - c.right), q.forward -
///   c.forward, q.up - c.up)` (the orb's `(out, forward, up)` axes), `P = heelHullNearest(pod.role,
///   w)` (modelling/suit/thruster_field.hpp): `(o, min(w.forward, 0), min(w.up, 0))` with `o =
///   max(w.out, 0)` for `k_heel_outer` and `o = 0` for `k_heel_inner`, `h = |P|`, `ρ = |w - P|`, `θ
///   = k_heel_carve_cone_deg`: `(h > 0 ? h sin θ - ρ cos θ : -ρ) + heelColumnRadiusMm(pod)`.
/// \detail `P` is the nearest point of the orb's main-direction hull: the octant of out, back and
///   down (outer) or the quarter plane of back and down (inner); both are convex, so the region
///   has no concave part between the single directions' cones. So with offset `r =
///   heelColumnRadiusMm(pod)`: a point at distance `d` from `c` along a hull direction has value
///   `d sin θ + r`; along a direction exactly `θ` from the hull, `r`; along a direction with
///   no main component (`P = 0`, e.g. straight forward or straight up), `r - d`. The region
///   (value `> 0`) is unbounded. Mirror: the left twin's value at `q` with `right` negated equals
///   the right twin's at `q`. Pure.
/// \pre `pod.role` is `k_heel_outer` or `k_heel_inner`.
[[nodiscard]] double heelConeCarveMm(ThrusterGeometry const& pod, Vec3<double> const& q);

/// \brief How far body-frame `q` (mm) lies inside the carve of `pods`: the max over `pods` of
///   the socket `R + k_pack_orb_gap_mm - |q - c|` (centre `c`, radius `R`, mm) and, for a pod of
///   role `k_heel_outer` or `k_heel_inner`, `heelConeCarveMm(pod, q)`. Positive inside;
///   `-infinity` with no pods. The caller passes the orbs that may cut the boot: on a suit, the
///   boot's own heel orbs. Pure.
[[nodiscard]] double bootCarveMm(std::span<ThrusterGeometry const> pods, Vec3<double> const& q);

/// \brief The surface-nets grid of `box` at `quality`, unshifted: cell `c = k_boot_cell_mm *
///   meshCellScale(quality)`, `min_mm = center - half - 2 c` and `cells[a] = ceil((2 half[a] +
///   4 c) / c)`: the box grown by two cells on every side, rounded up to whole cells. Pure.
/// \pre every `half` component > 0.
[[nodiscard]] SurfaceNetsGrid bootGrid(BootBox const& box, render::MeshQuality quality);

/// \brief Whether the carve reaches the boot: some corner `p` of `bootGrid(box, quality)` has
///   `bootSolidOutsideMm(box, section, p) < 0` and `bootCarveMm(pods, body(p)) > 0`. False with no
///   pods. Pure, deterministic.
/// \pre every `half` component > 0.
[[nodiscard]] bool bootCarved(BootBox const& box, BootSection section, FrameOffsetMm joint,
                              std::span<ThrusterGeometry const> pods, render::MeshQuality quality);

/// \brief The carved boot, the boot solid less the carve: surface nets (`buildSurfaceNets`) of
///   `value(p) = max(bootSolidOutsideMm(box, section, p), bootCarveMm(pods, body(p)))` over
///   `bootGrid(box, quality)`, the grid start moved back by one of 27 shifts (thirds of a cell
///   along x, y, z, x fastest, the unshifted grid first): the first whose mesh has no folded
///   triangle (one with a vertex normal at or past 90 degrees from its counter-clockwise face
///   normal), else the one with the fewest. Every vertex `tone`. Closed, non-empty when the carved
///   solid is, counter-clockwise from outside, unit normals; every vertex lies in a grid cell
///   with a corner where `value < 0` and one where `value >= 0`. No vertex lies closer to a pod's
///   centre than `R + k_pack_orb_gap_mm - cell` (cell at `quality`). Deterministic.
/// \pre every `half` component > 0. `bootCarved(...)` is expected (else the caller keeps its
///   loft); without it the result is the uncarved solid's mesh, still well formed.
[[nodiscard]] EntityMeshData buildCarvedBootMesh(BootBox const& box, BootSection section,
                                                 FrameOffsetMm joint,
                                                 std::span<ThrusterGeometry const> pods,
                                                 render::MeshQuality quality, MeshTone tone);

/// \brief The skin ring of a carved boot: for every vertex `(x, y, z)` of `mesh`, with `R =
///   bootRingAt(box, (z - heel) / (2 half[2]))`: `skin_ring = (cos phi, sin phi)`, `phi =
///   atan2((y - R.center[1]) / R.half_height, (x - R.center[0]) / R.half_width)` (the angle of a
///   loft ring's point about its own ring, the linear ring whatever the solid's section; 0 for a
///   vertex on the ring's axis); every
///   `skin_girth_mm` the largest ellipse perimeter (Ramanujan's approximation `pi (3 (A + B) -
///   sqrt((3 A + B) (A + 3 B)))`) of the box's six profile rings. Positions, normals, tones and
///   `skin_t_mm` unchanged.
/// \pre every `half` component > 0.
void bootSkinRing(BootBox const& box, EntityMeshData& mesh);

}  // namespace unbound::render3d
