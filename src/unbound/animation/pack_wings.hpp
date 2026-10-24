#pragma once

#include <cstddef>
#include <vector>

#include "unbound/common/suit/suit_type.hpp"

// The pack's shoulder wings and the drawn pack shell of a suit at rest, body frame `(right,
// forward, up)`, mm, origin at the feet: each shoulder orb's bracket tubes, the web filling its
// corner and a cup round the orb, joined to the pack body (animation/pack_shell.hpp) and carved by
// every firable rest exhaust, by the stowed guns' gap and by the orbs' cavities. Never flame
// obstacles. Pure; presentation only.
//
// Notation, for a suit `s` (as animation/pack_shell.hpp's header, plus): `t = k_pack_shell_mm`,
// `g = k_pack_orb_gap_mm`, `p` the point. Per bracket `b` of `packBrackets(s)`, `r_s =
// b.radius_mm`:
// - `Tubes_b`: the left fold `smin_{r_s / 2}` of `capsule(b.orb, b.elbow, r_s)`, `capsule(b.elbow,
//   b.knee, r_s)` (only when `b.knee != b.elbow`) and `capsule(b.knee, b.foot, r_s)`;
// - `Web_b(p) = dist(p, b.web) - k_wing_web_half_mm`, `dist` the exact distance to the filled
//   triangle `b.web`;
// - `Cup_b(p) = thrusterHousingOutsideMm(h, {}, p)` with `h = thrusterHousing(s, b.pod)` and
//   `h.bridge_radius_mm = 0` (animation/thruster_housing.hpp: the cup on the orb's forbidden side,
//   its cavity included, no rays);
// - `W_b = smin_{r_s / 2}(smin_{r_s / 2}(Tubes_b, Web_b), Cup_b)`; `W = min_b W_b` (`+infinity`
//   without brackets).
// The carve: `rays = suitExhaustRays(s)` (animation/thruster_firing.hpp); `S` every one of the
// first `solid_count` solids of every entry of `armLayoutStows(s)` (animation/arm_layout.hpp)
// together with its mirror image (the centre and the three axes with their `right` component
// negated); `stow(p) = min over S of weaponBoxOutsideMm(σ,
// p)` (animation/thruster_layout_check.hpp; `+infinity` without stows); `Cav(p) = max over the
// k_shoulder orbs i of (R_i + g - |p - c_i|)` (`-infinity` without one); `Carve(p) =
// max(exhaustCarveMm(rays, p), (k_stow_gap - 1 mm) - stow(p), Cav(p))`. The carved wings: `W'(p) =
// smax_e(W(p), Carve(p))`, `e = k_wing_carve_round_mm`, `smax_k(a, b) = -smin_k(-a, -b)` (the
// plain `max` when a term is infinite), so `max(W, Carve) <= W' <= max(W, Carve) + e / 4` and `W' =
// W` wherever `Carve <= W - e`.
namespace unbound {

/// \brief The rounding (mm) of the edges the carve cuts into the wings (engineering: the pack
///   body's own cut rounding, twice the shell wall `k_pack_shell_mm`, so a surface-nets mesh of the
///   shell has no crease its gradient normals fold on where a column crosses the thin web).
inline constexpr double k_wing_carve_round_mm = 16.0;

/// \brief Signed value (mm, negative inside; a bound, not an exact distance) of the shoulder wings
///   of `suit` at body-frame point `(r, f, u)`.
/// \pre `suit` valid.
/// \detail `W'(p)` (header notation), evaluated at `p = (|r|, f, u)`, so `value(r) == value(-r)`
///   exactly (the brackets, the rays, the cavities and `S` are mirror-symmetric sets). Never below
///   `max(W, Carve)`; consequences, at every point:
///   - (i) every point with `exhaustCarveMm(suitExhaustRays(suit), p) > 0` (inside a firable rest
///     column) is outside (value `> 0`);
///   - (ii) every point within `k_stow_gap - 1 mm` (Euclidean, exclusive) of a stow solid of
///     `armLayoutStows(suit)` is outside;
///   - (iii) every point strictly within `R + g` of a shoulder orb's centre is outside;
///   - `W <= -radius_mm` at every bracket's elbow, knee and foot and `W <= -k_wing_web_half_mm` on
///     every web triangle, so each such point where `Carve <= -e / 4` (at least `k_stow_gap - 1 mm
///     + e / 4` from every stow solid, `exhaustCarveMm <= -e / 4`, at least `R + g + e / 4` from
///     every shoulder orb's centre) is inside (value `<= 0`);
///   - no point outside `packShellBounds(suit)` is inside.
///   `+infinity` for a suit without brackets. Pure, deterministic.
[[nodiscard]] double packWingsOutsideMm(suit::SuitType suit, double r, double f, double u);

/// \brief The drawn pack shell of `suit` at body-frame point `(r, f, u)` (mm): the pack body and
///   the wings joined with a fillet, then carved. Negative inside; a bound, not an exact distance.
/// \pre `suit` valid.
/// \detail With `B = packBodyOutsideMm(suit, p)` and `t = k_pack_shell_mm`: `max(smin_t(B,
///   W'(p)), Carve(p))`, `W'` and `Carve` as the header's, evaluated at `p = (|r|, f, u)`
///   (mirror-symmetric exactly). So:
///   - consequences (i)-(iii) of `packWingsOutsideMm` hold for the whole shell (the value is never
///     below `Carve`);
///   - `min(B, packWingsOutsideMm) - t / 4 <= value <= packWingsOutsideMm` everywhere;
///   - wherever `Carve <= B`, `value <= B`;
///   - wherever `Carve <= min(B, W) - max(t / 4, e)` (the carve does not bind) the value is
///     `smin_t(B, W)`, so `min(B, W) - t / 4 <= value <= min(B, W)`, and it equals `B` where also
///     `W >= B + t` (the wings are far);
///   - no point outside `packShellBounds(suit)` is inside.
///   Pure, deterministic.
/// \todo ISSUE 26-10-20-07 Pack shell look: no C-lip, shading streaks, dark on dark
/// \todo ISSUE 26-10-24-02 Pack wings: shoulder orbs float, straps meet the wing post, waist cups
/// read as pegs
[[nodiscard]] double packShellOutsideMm(suit::SuitType suit, double r, double f, double u);

/// \brief The chest orbs of `suit` drawn with a generic housing (`buildThrusterHousingMesh`,
///   render/mount_mesh.hpp), in `suitThrusters` order: every orb whose `thrusterBone` is
///   `Bone::k_chest` and whose role is `k_waist`, or which is a chest main with `!packHasCowl(suit,
///   pod)` (animation/pack_shell.hpp). Empty when there is none. Pure.
/// \pre `suit` valid.
[[nodiscard]] std::vector<std::size_t> packChestHousings(suit::SuitType suit);

}  // namespace unbound
