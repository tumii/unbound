#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

#include "src/unbound/render/plate_mesh.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/units.hpp"

// Where the mesh-mode armour of a suit lies: the solids it is cast on, the casts themselves, the
// keep-outs it steps around, the plate thicknesses the room left allows, and the envelope it must
// stay inside. Body frame at rest `(right, forward, up)`, mm, origin at the feet; parts are indices
// of `suitCoreBody(suit)`. Pure and deterministic; render/suit_mesh.hpp moves the pieces into the
// bones' frames.
namespace unbound::render3d {

/// \brief The bare undersuit ring (mm) a limb's mail leaves at a flex joint beyond the joint
///   ball's drawn radius (engineering: a ring a scale layer deep).
inline constexpr double k_flex_ring_mm = 12.0;
/// \brief How far from a mail axis (mm) every cast ray starts (engineering: past the heavy's widest
///   cast solid, about 300 mm from any axis).
inline constexpr double k_mail_cast_reach_mm = 500.0;

/// \brief The solid the armour of part `i` of `suitCoreBody(suit)` is laid on, at body-frame point
///   `p` (mm, negative inside): the part's undersuit `U_i = undersuitOutsideMm(suit, i, ·)` united
///   (`min`) with its lower neighbour's: `k_neck` with `k_yoke`; `k_yoke` with
///   `chestBaseOutsideMm`; `k_chest` with `k_abdomen`; `k_abdomen` with `k_pelvis`; `k_pelvis` with
///   both thighs; a limb segment (`k_upper_arm`, `k_forearm`, `k_thigh`, `k_shin`) its own `U_i`.
///   A lower bound of the Euclidean distance (every term is), never larger than any of its terms.
///   Pure.
/// \pre `suit` valid; `i < suitCoreBody(suit).size()`; `hasAnatomy(suitCoreBody(suit)[i].kind)`.
[[nodiscard]] double mailCastOutsideMm(suit::SuitType suit, std::size_t i,
                                       std::array<double, 3> const& p);

/// \brief A mailed part's axis line `x(s) = from + s * unit(to - from)` (body frame, mm), the
///   range `[s_begin, s_end]` (may extend past `to`), the part index `part`, and the unit
///   zero-angle direction `zero` (orthogonal to the axis).
struct MailSurface {
    std::array<double, 3> from{};
    std::array<double, 3> to{};
    double s_begin = 0.0;
    double s_end = 0.0;
    std::size_t part = 0;
    std::array<double, 3> zero{};
};

/// \brief Part `i`'s mail surface, or nullopt when `armorLayout(suit).scale_mail` is false or the
///   part's kind wears no mail (`scaleMailCovers`; the joints never do). With `e =
///   scale_length * scale_overlap_percent / 100` (mm, real) and the core parts and proportions of
///   the suit's row:
///   - torso kinds: the vertical line through the core part's centre `(0, a.forward, ·)`, `from`
///     at the top height and `to` at the bottom height below, `s_begin = 0`, `s_end = |to - from| +
///     e`: `k_yoke` from its top face (`a.up + half_extents.up`) to its bottom face; `k_chest` from
///     `shoulder_up` to `chest_joint_up`; `k_abdomen` from `chest_joint_up` to `abdomen_joint_up`;
///     `k_pelvis` from `abdomen_joint_up` to `crotch_up` (the skirt reaching `crotch_up - e`);
///   - `k_neck`: `from` the head joint, `to` the neck joint (`suitSkeleton`), `[0, |to - from| +
///     e]`;
///   - limb segments: `from = a`, `to = b` of the core capsule (`L = |b - a|`), `s_begin = f_a`
///     and `s_end = L - f_b` at a flex end, else `s_begin = 0` and `s_end = L`; `f_j =
///     k_joint_draw_share * r_j + k_flex_ring_mm` with `r_j` the core radius of the joint part at
///     that end. Flex ends: the upper arm's `a` (shoulder joint) and `b` (elbow joint), the
///     forearm's `a` (elbow joint), the thigh's `b` (knee joint), the shin's `a` (knee joint) and
///     `b` (ankle joint). The thigh's `s_begin` is instead the arc length at which `x(s).up ==
///     crotch_up`;
///   - `zero`: body `forward` made orthogonal to the axis and unit, or body `up` made so when
///     `|axis . forward| > cos 30°`.
///   A left part's surface is its right twin's with `from`, `to` and `zero` mirrored across `right
///   == 0` (`right` negated) and `part = i`. Pure.
/// \pre `suit` valid; `i < suitCoreBody(suit).size()`.
[[nodiscard]] std::optional<MailSurface> mailSurface(suit::SuitType suit, std::size_t i);

/// \brief A cast point and the cast solid's unit gradient there (both body frame).
struct SurfacePoint {
    std::array<double, 3> point{};
    std::array<double, 3> normal{};
};

/// \brief The outermost point of `mailCastOutsideMm(suit, surface.part, ·)` on the ray from `x(s)`
///   perpendicular to the axis in direction `cos(theta) zero + sin(theta) w`, `w` the unit vector
///   orthogonal to the axis and `zero` whose `right` component is positive on centre and right
///   parts and negative on left parts (`w = ±cross(axis, zero)`); nullopt when the ray reaches the
///   axis without entering the solid. `s` may lie anywhere (no range check).
/// \detail The ray is traced inward from `k_mail_cast_reach_mm`: step by `max(value, 0.25)` mm
///   until the value is `<= 0` (no inside sample before the axis: nullopt), then bisect between
///   the last outside and the first inside sample until the outside end's value is at most 0.01
///   (or the bracket is shorter than 1e-9 mm); the point is that outside end, so `0 <=
///   mailCastOutsideMm(point) <= 0.01` and it lies on the ray (1e-6 mm). Every sampled ray point
///   farther out is outside (a positive value is a lower bound of the distance to the solid, so
///   each step stays outside). `normal`: the unit central-difference gradient (0.05 mm steps) of
///   the cast solid at the point. Deterministic.
/// \pre `suit` valid; `surface` from `mailSurface(suit, ·)` or one with its `part` and axis
///   (render/armor_fit.hpp `shinPlates`); `|unit(to - from)| > 0`.
[[nodiscard]] std::optional<SurfacePoint> castSurface(suit::SuitType suit,
                                                      MailSurface const& surface, double s,
                                                      double theta);

/// \brief As `castSurface` on the horizontal line `{(right, f, up)}`, traced from `f = side *
///   k_mail_cast_reach_mm` toward `f = 0` on part `i`'s cast solid (`mailCastOutsideMm`); nullopt
///   when `f = 0` is reached without entering it. \pre `side` is +1 or -1; `suit` valid;
///   `hasAnatomy(suitCoreBody(suit)[i].kind)`.
[[nodiscard]] std::optional<SurfacePoint> castSheet(suit::SuitType suit, std::size_t i,
                                                    double right, double up, int side);

/// \brief The keep-out field at body-frame point `p` (mm, at rest, negative inside): the minimum
///   of `|p - c_q| - (r_q + 6 + plate_thickness)` over every orb `q` of `suitThrusters(suit)`
///   (centre `c_q`, ball radius `r_q`); of `|p - c| - (radius_mm + 1)` over the spheres sampled
///   along every stalk of `thrusterStalks(suit)` (centres `from + (to - from) k / n`, `k = 0 .. n`,
///   `n = max(1, ceil(|to - from| / 2))`: every 2 mm or closer); and of `armSocketOutsideMm` over
///   every socket of `armSockets(suit)`. So the armour steps around the orbs, the stalks and the
///   sockets. Pure. \pre `suit` valid.
[[nodiscard]] double armorKeepOutMm(suit::SuitType suit, std::array<double, 3> const& p);

/// \brief Every mail scale of part `i`, body frame, row by row (increasing `s`), column by column
///   (increasing angle), after the hidden and keep-out cuts; empty when `mailSurface(suit, i)` is
///   nullopt. A left part's scales are its right twin's mirrored across `right == 0` (`tip`,
///   `toward`, `normal` with `right` negated), in the same order.
/// \detail With the layout's `L = scale_length`, `ov = scale_overlap_percent / 100`, `ts =
///   scale_thickness`, `w0 = scale_width` and the surface's range length `S = s_end - s_begin`:
///   pitch `p = L (1 - ov)`, `m = round((S - L) / p)` (half up), `f = S / (L + m p)`, `L' = f L`,
///   `p' = f p`; `R = S >= L ? m + 1 : 0` rows, row `r`'s tips at `s_r = s_begin + L' + r p'`.
///   Row `r`'s perimeter `C_r` is the length of the closed polyline through `castSurface(s_r - L'
///   / 2, 2 pi k / 64)`, `k = 0 .. 63`, where only consecutive successful casts (cyclically) add
///   their distance; `rho_r = C_r / (2 pi)`; `n_r = max(3, round(C_r / w0), ceil(pi / acos(rho_r /
///   (rho_r + ts))))` columns (round half up). Scale `j` of row `r`: `theta = 2 pi (j + (r odd ?
///   1/2 : 0)) / n_r`; tip `T = castSurface(s_r, theta)`, trailing point `B = castSurface(s_r - L',
///   theta)` (the scale is left out when either is nullopt); `toward = unit(T - B)`, `length = |T -
///   B|`, `normal` the cast normal at `T` made orthogonal to `toward` and unit, `width = (C_r /
///   n_r) (1 + 2 k_surface_chevron_point_share)`, `thickness = ts`, `lift = 2 ts` (0 on row 0),
///   `tone = lip_tone = k_primary`, the default point share. Cuts, on the scale's
///   `buildSurfaceChevron` mesh: on the torso kinds (`k_yoke`, `k_chest`, `k_abdomen`,
///   `k_pelvis`) a scale every vertex of which has `chestBaseOutsideMm < 0` is left out (hidden
///   under the pack); on every part a scale any vertex of which has `armorKeepOutMm < 0` is left
///   out. Nothing else is cut (the frontal stack lies on uncut mail). Every tip satisfies `0 <=
///   mailCastOutsideMm <= 0.01`. Deterministic.
/// \pre `suit` valid; `i < suitCoreBody(suit).size()`.
[[nodiscard]] std::vector<SurfaceChevron> mailScales(suit::SuitType suit, std::size_t i);

/// \brief The required coverage samples of part `i` (body frame) that lie under no scale of
///   `scales`, in sample order; empty means gapless. Empty when `mailSurface(suit, i)` is nullopt.
/// \detail With the surface's `L'` and `d' = k_surface_chevron_point_share * L'` (`mailScales`),
///   samples are `castSurface(s, theta)` for `s = s_begin + d' + 5 k` up to `s_end - d'`
///   (`k = 0, 1, ...`; the first and the last row's V depth belongs to the neighbouring part, the
///   flex ring or the helmet) and `theta = 5 k / rho(s)` below `2 pi`, `rho(s)` the 64-angle
///   perimeter at `s` (as `mailScales`) over `2 pi`. A sample is required when all hold: its normal
///   is within 45° of horizontal (`|normal.up| <= sin 45°`); on a limb segment it lies at least
///   `f_j` from the centre of each of the part's flex joints (`mailSurface`); on a torso kind
///   `chestBaseOutsideMm >= -0.5` there; `armorKeepOutMm >= scale_length` there. A required
///   sample `q` (normal `n_q`) is covered by a scale when `dot(n_q, normal) > 0` and, with `a =
///   (q - tip) . cross(normal, toward)` and `y = (q - tip) . toward` (its projection along the
///   scale's normal onto the tip plane) and `d = point_share * length`, `|a| <= width / 2` and
///   `-(length - d) - d |2 a / width| <= y <= -d |2 a / width|` (inside the V outline of the
///   scale's inner face). Only mail counts as cover. Deterministic.
/// \pre `suit` valid; `i < suitCoreBody(suit).size()`.
[[nodiscard]] std::vector<std::array<double, 3>> mailGapsOf(suit::SuitType suit, std::size_t i,
                                                            std::span<SurfaceChevron const> scales);

/// \brief `mailGapsOf(suit, i, mailScales(suit, i))`. \pre as `mailGapsOf`.
[[nodiscard]] std::vector<std::array<double, 3>> mailGaps(suit::SuitType suit, std::size_t i);

/// \brief The plate pieces whose thickness the room left between the undersuit and the envelope
///   sets (`armorPieceThickness`).
enum class ArmorPiece : std::uint8_t {
    k_stack,
    k_pauldron,
    k_forearm_shell,
    k_shin_chevrons,
    k_shin_shell,
    k_harness
};

/// \brief `min(cap, floor((delta - seat) / laps))` (mm, integer, floor division) with `delta` the
///   suit's `body_proportions.inflation`, `U = drawnInflation(k_chest, delta)`, `M = scale_mail ?
///   4 scale_thickness : 0`, `t = plate_thickness` (`armorLayout(suit)`), and per piece (seat,
///   laps, cap): `k_stack` (U + M, 3, floor(t / 3)); `k_pauldron` (0, 4, t); `k_forearm_shell` (U
///   + M, 1, t); `k_shin_chevrons` (M, 4, t); `k_shin_shell` (U + M, 1, t); `k_harness` (U, 3, t).
///   Pure. \pre `suit` valid.
[[nodiscard]] MilliMeterI32 armorPieceThickness(suit::SuitType suit, ArmorPiece piece);

/// \brief The armour bound of part `i` at body-frame point `p` (mm, negative inside): the minimum
///   over the part's hosts `h` of `bodyPartOutsideMm(envelopePart(core h, inflation), p)` (the
///   full-inflation envelope), with the pack term `bodyPartOutsideMm(integratedPackPart(suit), p)
///   - M` (`M` as `armorPieceThickness`) for the yoke, chest, abdomen and pelvis. Hosts: `k_neck`
///   the neck and yoke; `k_yoke` the yoke and chest; `k_chest` the chest and abdomen; `k_abdomen`
///   the abdomen and pelvis; `k_pelvis` the pelvis and both thighs; `k_forearm` the forearm and
///   its side's elbow joint; `k_shin` the shin and its side's knee and ankle joints; every other
///   kind (the shoulder joint, the foot, ...) itself. `k_head`: `helmetEnvelopeOutsideMm` instead.
///   Inside (or on) every host's envelope the value is `<= 0`. Pure.
/// \pre `suit` valid; `i < suitCoreBody(suit).size()`.
[[nodiscard]] double armorBoundOutsideMm(suit::SuitType suit, std::size_t i,
                                         std::array<double, 3> const& p);

}  // namespace unbound::render3d
