#pragma once

#include <array>
#include <vector>

#include "src/unbound/render/entity_vertex.hpp"
#include "src/unbound/render/faction_style.hpp"
#include "src/unbound/render/mesh_quality.hpp"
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
/// \brief A `k_twin_domes` dome's radius as a share of `helmet_half.right`: sized so the cap
///   standing out of the shell is as wide as a ball of 0.48 of it. Engineering.
inline constexpr double k_core_dome_radius_share = 0.537;
/// \brief How far a dome stands out of the shell, as a share of its radius: its centre lies
///   0.24 `helmet_half.right` inside the shell. Engineering.
inline constexpr double k_core_dome_proud_share = 0.553;
/// \brief The surface-nets cell (mm) of the `k_twin_domes` shell at `MeshQuality::k_high`.
inline constexpr double k_core_shell_cell_mm = 16.0;
/// \brief Rings pole to pole of a dome's sphere loft (the suit meshes' joint sphere resolution).
inline constexpr int k_dome_rings = 12;
/// \brief Points per ring of a dome's sphere loft (the suit meshes' joint sphere resolution).
inline constexpr int k_dome_segments = 24;

/// \brief Azimuths per elevation ring of the `k_slit_visor` facets. Engineering (tuned in
/// playtest).
inline constexpr int k_merc_helmet_azimuths = 20;
/// \brief The elevations (degrees) of the `k_slit_visor` facet rings. Engineering (tuned in
///   playtest).
inline constexpr std::array<double, 11> k_merc_helmet_elevations_deg{
    75.0, 60.0, 45.0, 30.0, 15.0, 0.0, -15.0, -30.0, -45.0, -60.0, -75.0};
/// \brief The brow rim's front height (mm) over `eye_up`. Engineering (tuned in playtest).
inline constexpr double k_merc_brow_rise_mm = 32.0;
/// \brief How far (mm) the brow points stand out of the dome along their azimuth. Engineering
///   (tuned in playtest).
inline constexpr double k_merc_brow_overhang_mm = 8.0;
/// \brief The azimuth (degrees) the brow runs to each way. Engineering (tuned in playtest).
inline constexpr double k_merc_brow_half_angle_deg = 60.0;
/// \brief The azimuth (degrees) between two brow points. Engineering (tuned in playtest).
inline constexpr double k_merc_brow_step_deg = 15.0;
static_assert(k_merc_brow_half_angle_deg == 4.0 * k_merc_brow_step_deg,
              "MercBrowLens::rim holds five brow points a side: indices 0 to 4");
/// \brief The ear tip's azimuth (degrees). Engineering (tuned in playtest).
inline constexpr double k_merc_ear_azimuth_deg = 120.0;
/// \brief How far (mm) the ear tip stands out of the dome along its azimuth. Engineering (tuned in
///   playtest).
inline constexpr double k_merc_ear_length_mm = 30.0;
/// \brief The rim plane's rise (degrees) toward the back. Engineering (tuned in playtest).
inline constexpr double k_merc_brow_tilt_deg = 10.0;
/// \brief How far (mm) the rear rim point lies inside the dome. Engineering (tuned in playtest).
inline constexpr double k_merc_brow_back_inset_mm = 25.0;
/// \brief How far (mm) the upper apex lies under the dome, along the rim plane's normal: the same
///   on every suit, so a larger head has a taller lens and its top faces keep their pitch.
///   Engineering (tuned in playtest).
inline constexpr double k_merc_brow_apex_inset_mm = 11.5;
/// \brief The lower apex's depth (mm) under the rim plane. Engineering (tuned in playtest).
inline constexpr double k_merc_brow_apex_down_mm = 60.0;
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
inline constexpr double k_merc_stitch_height_mm = 18.0;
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
///   centre axis through the dome's centre). Each ball meets the shell: its centre lies inside `B`
///   and its outward pole (centre plus `R` along `B`'s gradient at the centre) outside. The cap
///   outside the shell is as wide as a ball of 0.48 `helmet_half.right` would be: half the
///   distance between two opposite points of its rim (where the sphere meets `B`'s zero set,
///   opposite about `B`'s gradient at the centre) is at least 0.47 `helmet_half.right` on every
///   shipped suit. The rim is not a circle about that axis: on the light its lowest point, over
///   the chin's blend, lies 0.43 `helmet_half.right` from the axis. Pure, deterministic.
[[nodiscard]] std::array<HelmetDome, 2> coreHelmetDomes(suit::SuitType suit);

/// \brief The brow lens of `suit`'s `k_slit_visor` helmet: its rim and its two apexes, body frame
///   `(right, forward, up)`, mm.
struct MercBrowLens {
    /// Rim points, clockwise seen from above. Indices 0 to 4: the brow points at azimuths `k
    /// k_merc_brow_step_deg`, `k = 0 .. 4`, the last at `k_merc_brow_half_angle_deg` (the two
    /// constants are held to that ratio). Index 5: the right ear tip at `k_merc_ear_azimuth_deg`.
    /// Index 6: the rear point at 180 degrees. Index `12 - k`, `k = 1 .. 5`: the mirror image in
    /// `right` of index `k`.
    std::array<std::array<double, 3>, 12> rim{};
    /// The apex above the rim plane, on the centre plane `right = 0`.
    std::array<double, 3> apex_up{};
    /// The apex below the rim plane, on the centre plane `right = 0`.
    std::array<double, 3> apex_down{};
};

/// \brief The brow lens of `suit`. Pure, deterministic; built once per suit.
/// \pre `suit` valid.
/// \detail With `P` the dome (see `helmetStyleOutsideMm`), `O = (0, head_center.forward, eye_up +
///   k_merc_brow_rise_mm)`, `d(a) = (sin a, cos a, 0)` and `E(a)` the point where the ray from `O`
///   along `d(a)` leaves `P`: the right-side rim points are `E(a) + k_merc_brow_overhang_mm d(a)`
///   for `a = 0, k_merc_brow_step_deg, ..., k_merc_brow_half_angle_deg`, `E(a) +
///   k_merc_ear_length_mm d(a)` for `a = k_merc_ear_azimuth_deg`, and `E(180) -
///   k_merc_brow_back_inset_mm d(180)`. Then every point's `up` is set to `eye_up +
///   k_merc_brow_rise_mm + tan(k_merc_brow_tilt_deg) (F.forward - forward)`, `F` the point at `a =
///   0`, so the rim lies in one plane that contains the `right` axis direction and rises toward
///   the back. `M` is the point of that plane at `(0, head_center.forward)`, `n = (0, sin tilt, cos
///   tilt)` its unit normal: `apex_up = T - k_merc_brow_apex_inset_mm n`, `T` the point
///   where the ray from `M` along `n` leaves `P`, and `apex_down = M - k_merc_brow_apex_down_mm
///   n`. The lens `L` is the convex hull of the rim and the two apexes:
///   24 triangles, each a rim edge with one apex.
///   Held on every shipped suit: the rim is mirror-symmetric in `right` (1e-9) and strictly convex
///   in plan (every corner turns the same way); every rim point and both apexes lie behind or on
///   all 24 face planes (1e-6); the brow points and both ear tips lie outside `P` and on the
///   helmet's surface (`helmetStyleOutsideMm` within 1e-6 of 0 there); the rear point and both
///   apexes lie inside the helmet (`helmetStyleOutsideMm < 0`); every rim point lies within
///   `head_reach + 10 mm` of `head_center` (`bodyLandmarks`); each ear tip lies farther
///   from the vertical line through `O` (horizontal distance to `(0, head_center.forward)`) than
///   every rim point that is not an ear tip, has the largest `|right|` of the rim, and lies above
///   every brow point.
[[nodiscard]] MercBrowLens mercBrowLens(suit::SuitType suit);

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
///   `k_twin_domes`: `B = smin(E, J', 2 jaw_rounding)`: `E` the core head ellipsoid and `J'` the
///   core jaw box with its bottom face lowered by `k_core_chin_drop_share jaw_half.up` (top face
///   kept; the lowering is rounded to a whole even number of mm) and its bottom half width
///   `k_core_chin_taper_share jaw_bottom_half_right`, both grown by `inflation - plate_thickness`;
///   `smin` the smooth minimum of `helmetShellOutsideMm`. The domes are not part of it: a dome
///   stands partly inside `B` and partly outside. Consequences for `k_twin_domes`: every point of
///   the core head lies inside. The chin reaches below the `k_compound_optics` shell's lowest
///   point; 5 mm above its own lowest point it is narrower than the compound chin 5 mm above that
///   shell's lowest point, both widths measured on the line `forward = jaw_forward` (at equal
///   height it is wider, the taper being spread over a longer chin). `k_slit_visor`: `min(P, L)`.
///   `P(q) = max over the facet normals n of (n · q - h(n))`; the facet normals are `d(a, e) =
///   (sin a cos e, cos a cos e, sin e)` for `e` in `k_merc_helmet_elevations_deg` and `a = 360 k /
///   k_merc_helmet_azimuths` degrees, plus straight up and straight down; `h(n)` is the largest
///   `n · v` over the vertices `v` of `buildHelmetShellMesh(suit)` in the body frame and their
///   mirror images in `right`. `L(q)` is the largest signed distance of `q` to the 24 face planes
///   of `mercBrowLens(suit)`. Consequences: every vertex of `buildHelmetShellMesh(suit)` lies
///   inside or on `P` (within 1e-3 mm); the value is mirror-symmetric in `right`. The solid is
///   built once per suit. Pure.
[[nodiscard]] double helmetStyleOutsideMm(suit::SuitType suit, render::HelmetStyle style,
                                          double right, double forward, double up);

/// \brief The helmet of `suit` in `style` at `quality`.
/// \pre `suit` valid; `style` and `quality` declared enumerators.
/// \detail `k_compound_optics`: `shell = buildHelmetShellMesh(suit)` (identical vertices and
///   indices), `optics` empty; the same mesh at every `quality`. `k_twin_domes`: `shell` the
///   surface nets of `helmetStyleOutsideMm(suit, k_twin_domes, ·)` over the bounds of the grown
///   head ellipsoid and the grown lowered jaw box, grown by two cells, cell `k_core_shell_cell_mm *
///   meshCellScale(quality)`; every vertex `k_primary`; normals the distance function's gradient;
///   every vertex within one cell of the zero set; closed (every edge shared by exactly two
///   triangles) on every suit at both qualities. `optics`: for each dome of `coreHelmetDomes(suit)`
///   (right first) a smooth `buildLoft` sphere of `k_dome_rings` rings of `k_dome_segments` points
///   (end rings 5 degrees from the poles, axis along `y`, the two fan centres moved out to the
///   poles) of the dome's radius about its centre; every vertex `k_emissive`; every vertex on its
///   sphere (1e-3 mm); the same mesh at every `quality`. Each dome's sphere meets the shell: its
///   centre is inside the solid and its outward pole (centre plus radius along the solid's gradient
///   at the centre) outside. Both meshes: counter-clockwise seen from outside, unit normals,
///   mirror-symmetric in `x` (right) within one cell for the shell, exactly for the optics (up to
///   float rounding). Clearance (body frame, at rest): every vertex of `optics` within `head_reach`
///   of `head_center`
///   (`bodyLandmarks`); every vertex of both meshes at least `k_stow_gap - 1 mm` from every stow
///   solid of `armLayoutStows(suit)` (`weaponBoxOutsideMm`); every shell vertex above the jaw's top
///   face (`up >= chin_up + 2 jaw_half.up`) within `head_reach` of `head_center`. Below that the
///   chin is not held to `head_reach`. It enters the drawn `k_chest` or `k_yoke` part on every
///   suit; the `k_compound_optics` shell clears them on the light, stays within about 1 mm of them
///   on the medium and enters them on the heavy. `k_slit_visor` (the same meshes at every
///   `quality`): `shell` the faces of `P` (`helmetStyleOutsideMm`; each plane's polygon clipped by
///   the others, faces with fewer than 3 corners dropped, equal corners welded so neighbouring
///   faces share them exactly) followed by the 24 triangles of `mercBrowLens(suit)` (rim edge by
///   rim edge, upper apex before lower), all through `buildFacetedSolid`, every vertex `k_primary`,
///   flat normals; no shell vertex lies outside the solid (`helmetStyleOutsideMm <= 1e-3`).
///   `optics` the slit slab followed by one pair of stitch slabs (up triangle, then down triangle)
///   per entry of `mercStitchRights(suit)` in order, all through `buildFacetedSolid` as single
///   triangles, every vertex `k_emissive`, flat normals. The slit: heights `eye_up ±
///   k_merc_slit_half_height_mm`, azimuths `±k_merc_slit_half_angle_deg` in steps of
///   `k_merc_cast_step_deg`, each sample where the horizontal ray from `(0, head_center.forward,
///   height)` along `(sin a, cos a, 0)` leaves `P`. A stitch at `right = x`: the triangle of base
///   half width `k_merc_stitch_half_width_mm` on the slit's edge and height
///   `k_merc_stitch_height_mm` away from the slit, at most 4 mm between grid points, each point the
///   front of `P` at its `(right, up)`. Each slab's outer face is its samples moved
///   `k_merc_optics_proud_mm` along the normal of the facet they lie on, its inner face the samples
///   themselves. So every optics vertex lies between 0 and `k_merc_optics_proud_mm` outside the
///   helmet (`helmetStyleOutsideMm`, 1e-3): none is covered by the lens. The slit's vertices have
///   `up` within `k_merc_slit_half_height_mm + k_merc_optics_proud_mm` of `eye_up`, every stitch's
///   vertices within `k_merc_slit_half_height_mm + k_merc_stitch_height_mm +
///   k_merc_optics_proud_mm` of `eye_up` and within `k_merc_stitch_half_width_mm +
///   k_merc_optics_proud_mm` of its `right`. Both meshes: mirror-symmetric in `right` (1e-3 mm),
///   closed, counter-clockwise seen from outside. Clearance (body frame, at rest): every optics
///   vertex and every shell vertex above the jaw's top face
///   (`up >= chin_up + 2 jaw_half.up`) lies within `head_reach + 10 mm` of `head_center`, and every
///   shell vertex there that is not a lens vertex within `head_reach`. Every point of the shell's
///   and the optics' surfaces, edges and faces included, lies at least `k_stow_gap - 1 mm` from
///   every stow solid of `armLayoutStows(suit)`. Below the jaw's top face the shell is not held to
///   `head_reach`; its chin enters the core `k_chest` or `k_yoke` part grown by `inflation` on
///   every suit, less than 5 mm deeper than the `k_compound_optics` shell. Deterministic.
[[nodiscard]] HelmetMeshes buildHelmetStyleMeshes(
    suit::SuitType suit, render::HelmetStyle style,
    render::MeshQuality quality = render::MeshQuality::k_high);

}  // namespace unbound::render3d
