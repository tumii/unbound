#pragma once

#include <array>
#include <vector>

#include "src/unbound/render/entity_vertex.hpp"
#include "src/unbound/render/faction_style.hpp"
#include "unbound/common/suit/suit_type.hpp"

// The helmet per `HelmetStyle`: the team-colour shell, the glowing optics mesh and the shell's
// signed distance for parts seated on it. Pure; mesh convention as render/suit_mesh.hpp.
namespace unbound::render3d {

/// \todo ISSUE 26-11-04-03 CORE eyes unlit and DEEP chin guard invisible in the head shots
/// \brief How much longer the `k_twin_domes` chin is than the core jaw, as a share of the core
///   jaw's `half_extents.up`, applied as a lowered bottom face. Engineering (tuned in playtest).
inline constexpr double k_core_chin_drop_share = 0.6;
/// \brief The `k_twin_domes` chin's bottom half width as a share of `jaw_bottom_half_right`,
///   rounded to whole mm (`lround`). Floor: the rounded width must stay above the jaw's `rounding`
///   (a well-formed box); the light keeps a margin of 1 mm. Engineering (tuned in playtest).
inline constexpr double k_core_chin_taper_share = 0.6;
/// \brief Where a `k_twin_domes` dome is cast from: `right = ±share * G`, `G` the grown head's half
///   width (`helmet_half.right + inflation - plate_thickness`), on the head's side, as in the
///   concept art. Engineering (tuned in playtest).
inline constexpr double k_core_dome_right_share = 0.85;
/// \brief A `k_twin_domes` dome's radius as a share of `helmet_half.right`.
///   Engineering (tuned in playtest).
inline constexpr double k_core_dome_radius_share = 0.48;
/// \brief How far a dome stands out of the unsocketed shell, as a share of its radius. Engineering
///   (tuned in playtest).
inline constexpr double k_core_dome_proud_share = 0.5;
/// \brief The gap (mm) between a dome and its socket. Engineering (tuned in playtest).
inline constexpr double k_core_socket_gap_mm = 3.0;
/// \brief The width (mm) of the smooth maximum that rounds a socket's rim: a narrow bevel.
///   The mesher promises a closed shell only below the thinnest feature, so closure is verified per
///   suit by test and any retune of the domes, this width or the cell can reopen it. Engineering
///   (tuned in playtest).
/// \todo ISSUE 26-11-02-16 Surface nets: ambiguous faces open the CORE head
inline constexpr double k_core_socket_rim_mm = 8.25;
/// \brief The surface-nets cell (mm) of the `k_twin_domes` shell: fine enough to resolve the
///   socket gap and rim. Engineering (tuned in playtest).
// ISSUE 26-11-01-08 A uniform 3 mm cell costs 58k to 110k triangles per head.
inline constexpr double k_core_shell_cell_mm = 3.0;
/// \brief Rings pole to pole of a dome's sphere loft (the suit meshes' joint sphere resolution).
inline constexpr int k_dome_rings = 12;
/// \brief Points per ring of a dome's sphere loft (the suit meshes' joint sphere resolution).
inline constexpr int k_dome_segments = 24;

/// \brief Azimuths per elevation ring of the `k_slit_visor` facets. Engineering (tuned in
/// playtest).
inline constexpr int k_merc_helmet_azimuths = 10;
/// \brief How far a `k_slit_visor` blade's tip lies from `head_center`, as a share of `head_reach`:
///   past the head-reach sphere, so the blade breaks the silhouette at 5 m, and short of every
///   stow. Engineering (tuned in playtest).
// ISSUE 26-11-02-00 The arm layout does not know the blades.
inline constexpr double k_merc_blade_reach_share = 1.75;
/// \brief The azimuth (degrees) of a blade's tip: back and out. Engineering (tuned in playtest).
inline constexpr double k_merc_blade_tip_azimuth_deg = 150.0;
/// \brief The elevation (degrees) of a blade's tip. Engineering (tuned in playtest).
inline constexpr double k_merc_blade_tip_elevation_deg = 15.0;
/// \brief The azimuth (degrees) of a blade's root, behind the slit's end. Engineering (tuned in
///   playtest).
inline constexpr double k_merc_blade_root_azimuth_deg = 100.0;
/// \brief The elevation (degrees) of a blade's upper root. Engineering (tuned in playtest).
inline constexpr double k_merc_blade_root_top_elevation_deg = 25.0;
/// \brief The elevation (degrees) of a blade's lower root. Engineering (tuned in playtest).
inline constexpr double k_merc_blade_root_bottom_elevation_deg = -15.0;
/// \brief How thick (mm) a `k_slit_visor` blade is: enough to show at 30 m. Engineering (tuned in
///   playtest).
inline constexpr double k_merc_blade_thickness_mm = 8.0;
/// \brief How far (degrees of azimuth) the slit runs each way round the face. Engineering (tuned in
///   playtest).
inline constexpr double k_merc_slit_half_angle_deg = 70.0;
/// \brief Half the slit's height (mm), about one small optic's radius. Engineering (tuned in
///   playtest).
inline constexpr double k_merc_slit_half_height_mm = 6.0;
/// \brief The slit's sampling step (degrees of azimuth). Engineering (tuned in playtest).
inline constexpr double k_merc_cast_step_deg = 2.0;
/// \brief How far (mm) the optics stand out of the shell, and how thick their slabs are.
///   Engineering (tuned in playtest).
inline constexpr double k_merc_optics_proud_mm = 1.5;
/// \brief A stitch triangle's base half width (mm). Engineering (tuned in playtest).
inline constexpr double k_merc_stitch_half_width_mm = 6.0;
/// \brief A stitch triangle's height (mm). Engineering (tuned in playtest).
inline constexpr double k_merc_stitch_height_mm = 10.0;
/// \brief The medium's stitch offset (mm) from the centre line: `k_eye_inner_right +
///   k_eye_line_step` (unbound/modelling/suit/body.hpp), the middle of a side's optics line.
inline constexpr double k_merc_stitch_right_mm = 39.0;
/// \brief Half the distance (mm) between the two stitches of a heavy's pair. Engineering (tuned in
///   playtest).
inline constexpr double k_merc_stitch_pair_half_gap_mm = 9.0;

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
///   cast from `(k_core_dome_right_share G, head_center.forward + 1000, eye_up)`
///   along `-forward` onto `B` (`surfaceHit(outside, origin, direction, 2000)`,
///   render/surface_hit.hpp: steps of `0.9 B`, hit at `B <= 0.01`, normal the unit
///   central-difference gradient with half step 0.5 mm), radius `R = k_core_dome_radius_share
///   helmet_half.right` (`G = helmet_half.right + inflation - plate_thickness`), centre the hit
///   point moved `R (1 - k_core_dome_proud_share)` against the hit normal. The left dome is the
///   right one mirrored in `right`, so both share `forward` and `up` exactly. The two balls are
///   disjoint (centre distance > `2 R` on every shipped suit), and each dome stands out of the
///   shell around it, measured along its outward direction across the head (level, from the head's
///   centre axis through the dome's centre). Pure, deterministic.
[[nodiscard]] std::array<HelmetDome, 2> coreHelmetDomes(suit::SuitType suit);

/// \brief The `right` coordinates (mm, ascending) of the stitch marks on `suit`'s `k_slit_visor`
///   slit: light `{0}`; medium `{-s, s}`; heavy `{-s - g, -s + g, s - g, s + g}` with `s =
///   k_merc_stitch_right_mm`, `g = k_merc_stitch_pair_half_gap_mm`. Pure.
/// \pre `suit` valid.
[[nodiscard]] std::vector<double> mercStitchRights(suit::SuitType suit);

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
///   longer chin). Each call casts the domes anew.
///   `k_slit_visor`: `min(P, blade_+, blade_-)` with `P(q) = max over the facet normals n of (n · q
///   - h(n))` and each blade the max of its five face planes' signed distances. The facet normals
///   are `d(a, e) = (sin a cos e, cos a cos e, sin e)` for `e` in 60, 30, 0, -30, -60 degrees and
///   `a = 360 k / k_merc_helmet_azimuths` degrees, plus straight up and straight down; `h(n)` is
///   the largest `n · v` over the vertices `v` of `buildHelmetShellMesh(suit)` in the body frame
///   and their mirror images in `right`. A blade (side `σ`) is the triangle `R1, R2, T` extruded
///   `k_merc_blade_thickness_mm` along its unit normal pointing toward the centre line: `R1`, `R2`
///   where the rays from `head_center` along `d(σ r, t)` and `d(σ r, b)` leave `P` (`r`, `t`, `b`
///   the `k_merc_blade_root_*` constants), `T = head_center + k_merc_blade_reach_share head_reach
///   d(σ k_merc_blade_tip_azimuth_deg, k_merc_blade_tip_elevation_deg)`. Consequences: every
///   vertex of `buildHelmetShellMesh(suit)` lies inside or on `P` (within 1e-3 mm). The solid is
///   built once per suit. Pure.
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
///   vertex `k_primary`; closed on every shipped suit as verified by test, not by construction (a
///   retune can reopen it, see `k_core_socket_rim_mm`); every vertex within one cell of the shell's
///   zero set. `optics`: for each dome of `coreHelmetDomes(suit)` (right first) a smooth
///   `buildLoft` sphere of `k_dome_rings` rings of `k_dome_segments` points (end rings 5 degrees
///   from the poles, axis along `y`, the two fan centres moved out to the poles) of the dome's
///   radius about its centre; every vertex `k_emissive`; every vertex on its sphere (1e-3 mm). Both
///   meshes: counter-clockwise seen from outside, unit normals, mirror-symmetric in `x` (right)
///   within one cell for the shell, exactly for the optics (up to float rounding). Clearance (body
///   frame, at rest): every vertex of `optics` within `head_reach` of `head_center`
///   (`bodyLandmarks`); every vertex of both meshes at least `k_stow_gap - 1 mm` from every stow
///   solid of `armLayoutStows(suit)` (`weaponBoxOutsideMm`); every shell vertex above the jaw's top
///   face (`up >= chin_up + 2 jaw_half.up`) within `head_reach` of `head_center`. Below that the
///   chin is not held to `head_reach`. It enters the drawn `k_chest` or `k_yoke` part on every
///   suit; the `k_compound_optics` shell clears them on the light, stays within about 1 mm of them
///   on the medium and enters them on the heavy. `k_slit_visor`: `shell` the faces of `P`
///   (`helmetStyleOutsideMm`; each plane's polygon clipped by the others, faces with fewer than 3
///   corners dropped, equal corners welded so neighbouring faces share them exactly) followed by
///   the right blade's five faces and the left blade's, all through `buildFacetedSolid`, every
///   vertex `k_primary`, flat normals. Both blade tips lie at least 40 mm behind `P`'s rearmost
///   vertex. `optics` the slit slab followed by one pair of stitch slabs (up triangle, then down
///   triangle) per entry of `mercStitchRights(suit)` in order, all through `buildFacetedSolid` as
///   single triangles, every vertex `k_emissive`, flat normals. The slit: heights `eye_up ±
///   k_merc_slit_half_height_mm`, azimuths `±k_merc_slit_half_angle_deg` in steps of
///   `k_merc_cast_step_deg`, each sample where the horizontal ray from `(0, head_center.forward,
///   height)` along `(sin a, cos a, 0)` leaves `P`. A stitch at `right = x`: the triangle of base
///   half width `k_merc_stitch_half_width_mm` on the slit's edge and height
///   `k_merc_stitch_height_mm` away from the slit, at most 4 mm between grid points, each point the
///   front of `P` at its `(right, up)`. Each slab's outer face is its samples moved
///   `k_merc_optics_proud_mm` along the normal of the face they lie on, its inner face the samples
///   themselves, so every optics vertex lies between 0 and `k_merc_optics_proud_mm` outside `P`
///   (1e-3), where an optics triangle spanning a facet edge dips under the edge only on its inner
///   face. The slit and the stitches lie on the horizontal `e = 0` facets, so the slit's vertices
///   have `up` within `k_merc_slit_half_height_mm` (1e-3) of `eye_up` and every stitch's vertices
///   within `k_merc_slit_half_height_mm + k_merc_stitch_height_mm` (1e-3) of `eye_up`; the proud
///   offset follows the facet sideways, so a stitch's vertices lie within
///   `k_merc_stitch_half_width_mm + k_merc_optics_proud_mm` of its `right`. Both meshes:
///   mirror-symmetric in `right` (1e-3 mm), closed, counter-clockwise seen from outside. Clearance
///   (body frame, at rest), the facets and the optics: as `k_twin_domes` for `head_reach`. The
///   blades alone pass `head_reach`: every blade point lies within `k_merc_blade_reach_share
///   head_reach + k_merc_blade_thickness_mm` of `head_center`. Every point of the shell's and the
///   optics' surfaces, edges and faces included and not only vertices, lies at least `k_stow_gap -
///   1 mm` from every stow solid of `armLayoutStows(suit)`. Below the jaw's top face the shell is
///   not held to `head_reach`; its chin enters the core `k_chest` or `k_yoke` part grown by
///   `inflation` on every suit, less than 5 mm deeper than the `k_compound_optics` shell.
///   Deterministic.
[[nodiscard]] HelmetMeshes buildHelmetStyleMeshes(suit::SuitType suit, render::HelmetStyle style);

}  // namespace unbound::render3d
