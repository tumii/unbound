#pragma once

#include <array>

#include "src/unbound/render/entity_vertex.hpp"
#include "src/unbound/render/faction_style.hpp"
#include "unbound/common/suit/suit_type.hpp"

// The helmet per `HelmetStyle`: the team-colour shell, the glowing optics mesh and the shell's
// signed distance for parts seated on it. Pure; mesh convention as render/suit_mesh.hpp.
namespace unbound::render3d {

/// \brief How much longer the `k_twin_domes` chin is than the core jaw, as a share of the core
///   jaw's `half_extents.up`, applied as a lowered bottom face. Engineering (tuned in playtest).
inline constexpr double k_core_chin_drop_share = 0.6;
/// \brief The `k_twin_domes` chin's bottom half width as a share of `jaw_bottom_half_right`,
///   rounded to whole mm (`lround`). Floor: the rounded width must stay above the jaw's `rounding`
///   (a well-formed box); the light keeps a margin of 1 mm. Engineering (tuned in playtest).
inline constexpr double k_core_chin_taper_share = 0.6;
/// \brief Where a `k_twin_domes` dome is cast from: `right = ±share * helmet_half.right`.
///   Engineering (tuned in playtest).
inline constexpr double k_core_dome_right_share = 0.5;
/// \brief A `k_twin_domes` dome's radius as a share of `helmet_half.right`. Engineering (tuned in
///   playtest).
inline constexpr double k_core_dome_radius_share = 0.36;
/// \brief How far a dome stands out of the unsocketed shell, as a share of its radius. Engineering
///   (tuned in playtest).
inline constexpr double k_core_dome_proud_share = 0.5;
/// \brief The gap (mm) between a dome and its socket. Engineering (tuned in playtest).
inline constexpr double k_core_socket_gap_mm = 3.0;
/// \brief The width (mm) of the smooth maximum that rounds a socket's rim: a narrow bevel, wide
///   enough that the rim is no knife edge thinner than a mesh cell. Engineering (tuned in
///   playtest).
inline constexpr double k_core_socket_rim_mm = 4.0;
/// \brief The surface-nets cell (mm) of the `k_twin_domes` shell: fine enough to resolve the
///   socket gap and rim. Engineering (tuned in playtest).
// ISSUE 26-11-01-08 A uniform 3 mm cell costs 58k to 110k triangles per head.
inline constexpr double k_core_shell_cell_mm = 3.0;
/// \brief Rings pole to pole of a dome's sphere loft (the suit meshes' joint sphere resolution).
inline constexpr int k_dome_rings = 12;
/// \brief Points per ring of a dome's sphere loft (the suit meshes' joint sphere resolution).
inline constexpr int k_dome_segments = 24;

/// \brief One helmet: `shell` the team-colour head mesh (the `k_head` part's base), `optics` the
///   glowing parts drawn in the optics colour, empty when the style draws the small optic spheres
///   instead. Both in the head bone's rest frame (local `(x, y, z) = (right, up, forward)` minus
///   `suitSkeleton(suit).joint[k_head]`), mm.
struct HelmetMeshes {
    EntityMeshData shell;
    EntityMeshData optics;
};

/// \brief One glowing dome of the `k_twin_domes` helmet: centre (body frame `(right, forward,
///   up)`, mm) and radius (mm).
struct HelmetDome {
    std::array<double, 3> center{};
    double radius = 0.0;
};

/// \brief The two domes of `suit`'s `k_twin_domes` helmet, the right one (`right > 0`) first.
/// \pre `suit` valid.
/// \detail With `B` the blended head-and-chin solid (`helmetStyleOutsideMm`), the right dome is
///   cast from `(k_core_dome_right_share helmet_half.right, head_center.forward + 1000, eye_up)`
///   along `-forward` onto `B` (`surfaceHit(outside, origin, direction, 2000)`,
///   render/surface_hit.hpp: steps of `0.9 B`, hit at `B <= 0.01`, normal the unit
///   central-difference gradient with half step 0.5 mm), radius `R = k_core_dome_radius_share
///   helmet_half.right`, centre the hit point moved `R (1 - k_core_dome_proud_share)` against the
///   hit normal. The left dome is the right one mirrored in `right`, so both share `forward` and
///   `up` exactly. The two balls are disjoint (centre distance > `2 R` on every shipped suit), and
///   each dome stands out of the shell around it.
///   Pure, deterministic.
[[nodiscard]] std::array<HelmetDome, 2> coreHelmetDomes(suit::SuitType suit);

/// \brief How far body-frame point `(right, forward, up)` (mm) lies outside the shell of `suit`'s
///   helmet in `style`; negative inside; never above the Euclidean distance to the shell (usable
///   by `surfaceHit`).
/// \pre `suit` valid; `style` a declared enumerator.
/// \detail `k_compound_optics`: `helmetShellOutsideMm(suit, ·)` (modelling/anatomy.hpp).
///   `k_twin_domes`: `-smin(-B, -S, k_core_socket_rim_mm)` (the smooth maximum of `B` and `S`,
///   at or above `max(B, S)`) with `S = k_core_socket_gap_mm + R - min over the two domes of
///   |q - c|` and
///   `B = smin(E, J', 2 jaw_rounding)`: `E` the core head ellipsoid and `J'` the core jaw box with
///   its bottom face lowered by `k_core_chin_drop_share jaw_half.up` (top face kept; the lowering
///   is rounded to a whole even number of mm) and its bottom half width `k_core_chin_taper_share
///   jaw_bottom_half_right`, both grown by `inflation - plate_thickness`; `smin` the smooth
///   minimum of `helmetShellOutsideMm`. Consequences for `k_twin_domes`: where `|B - S| >=
///   k_core_socket_rim_mm` the value is exactly `max(B, S)`, so such a point of the core head lies
///   inside unless it lies within a socket (`|q - c| < R + k_core_socket_gap_mm`); within the rim
///   band the value is up to `k_core_socket_rim_mm / 4` higher (the bevel). The chin reaches below
///   the `k_compound_optics` shell's lowest point; 5 mm above its own lowest point it is
///   narrower than the compound chin 5 mm above that shell's lowest point, both widths measured on
///   the line `forward = jaw_forward` (at equal height it is wider, the taper being spread over a
///   longer chin). Each call casts the domes anew. Pure.
[[nodiscard]] double helmetStyleOutsideMm(suit::SuitType suit, render::HelmetStyle style,
                                          double right, double forward, double up);

/// \brief The helmet of `suit` in `style`.
/// \pre `suit` valid; `style` a declared enumerator.
/// \detail `k_compound_optics`: `shell = buildHelmetShellMesh(suit)` (identical vertices and
///   indices), `optics` empty. `k_twin_domes`: `shell` the surface nets of
///   `helmetStyleOutsideMm(suit, k_twin_domes, ·)` over the bounds of the grown head ellipsoid
///   and the grown lowered jaw box, grown by two cells, cell `k_core_shell_cell_mm`; normals the
///   distance function's gradient; a vertex where the socket governs (`S > B`, the socket wall
///   behind the rim, which reads as the dark line round each eye) is `k_undersuit`, every other
///   vertex `k_primary`; closed; every vertex within one cell of the shell's zero set.
///   `optics`: for each dome of `coreHelmetDomes(suit)` (right first) a smooth `buildLoft` sphere
///   of `k_dome_rings` rings of `k_dome_segments` points (end rings 5 degrees from the poles,
///   axis along `y`, the two fan centres moved out to the poles) of the dome's radius about its
///   centre; every vertex `k_emissive`; every vertex on its sphere (1e-3 mm). Both meshes:
///   counter-clockwise seen from outside, unit normals, mirror-symmetric in `x` (right) within one
///   cell for the shell, exactly for the optics (up to float rounding).
///   Clearance (body frame, at rest): every vertex of `optics` within `head_reach` of
///   `head_center` (`bodyLandmarks`); every vertex of both meshes at least `k_stow_gap - 1 mm` from
///   every stow solid of `armLayoutStows(suit)` (`weaponBoxOutsideMm`); every shell vertex above
///   the jaw's top face (`up >= chin_up + 2 jaw_half.up`) within `head_reach` of `head_center`.
///   Below that the chin is not held to `head_reach`. It enters the drawn `k_chest` or `k_yoke`
///   part on every suit; the `k_compound_optics` shell clears them on the light, stays within about
///   1 mm of them on the medium and enters them on the heavy. Deterministic.
[[nodiscard]] HelmetMeshes buildHelmetStyleMeshes(suit::SuitType suit, render::HelmetStyle style);

}  // namespace unbound::render3d
