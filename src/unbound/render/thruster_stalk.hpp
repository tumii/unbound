/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstddef>
#include <limits>
#include <span>
#include <vector>

#include "src/unbound/render/tube_path.hpp"
#include "unbound/common/vec3.hpp"

// The trunk that takes a thruster orb's place on the CORE and DEEP suits: pure geometry from a root
// on the body and a pod pose. Its bell ends on the orb's outlet, so a flame starts where an orb's
// flame starts. World millimetres throughout.
namespace unbound::render {

/// \brief A stalk's radius (mm), the same from its root to its nozzle: 1.25 times the flame's base
///   radius of 20 mm.
inline constexpr double k_thruster_stalk_radius_mm = 25.0;
/// \brief How far a trunk's cubic handles reach, as a share of its span: small enough that a bow
///   goes away from its root, large enough to leave the root along its tangent (engineering).
inline constexpr double k_thruster_stiffness = 0.35;
/// \brief How much of an exhaust pointing back at the root a trunk's arrival turns into going
///   forward along its chord, so it comes to the nozzle from the side and not over a hairpin
///   (engineering).
inline constexpr double k_thruster_arrival_lead = 0.5;
/// \brief Pieces of a trunk's sampled path (engineering).
inline constexpr std::size_t k_thruster_stalk_samples = 12;
/// \brief A MERC stilt's radius at the root (mm) (engineering).
inline constexpr double k_thruster_stilt_root_radius_mm = 16.0;
/// \brief A MERC stilt's radius at the orb (mm) (engineering).
inline constexpr double k_thruster_stilt_tip_radius_mm = 10.0;
/// \brief Sleeves of a DEEP antenna (engineering).
inline constexpr std::size_t k_thruster_antenna_sleeves = 2;
/// \brief The most of a DEEP antenna's arc spacing a ring's half width may take: every band stays
///   at least 65% of the spacing clear of both path ends, so sleeve shows beside it on a folded
///   stalk (engineering).
inline constexpr double k_thruster_ring_max_spacing_share = 0.35;
/// \brief The nozzle bell's length (mm): as long as the stalk radius, so the ball that ends a
///   trunk on the bell's back reaches the disc's plane and no further (engineering).
inline constexpr double k_thruster_nozzle_length_mm = 25.0;
/// \brief The nozzle disc's half thickness (mm), proud of the bell's mouth by this much
///   (engineering).
inline constexpr double k_thruster_disc_half_thickness_mm = 2.5;
/// \brief The nozzle bell's mouth radius as a share of the stalk radius (engineering).
inline constexpr double k_thruster_nozzle_mouth_share = 1.2;

/// \brief A thruster stalk: its curve from the root to the bell's back, the root, the bell's back
///   and the nozzle (world mm), its unit exhaust axis and the tip radius.
struct ThrusterStalk {
    CubicSpan curve;
    Vec3<double> root_mm{};
    Vec3<double> bell_mm{};
    Vec3<double> nozzle_mm{};
    Vec3<double> axis{};
    double radius_mm = 0.0;
};

/// \brief The trunk from `root_mm`, leaving along `root_tangent`, to the back of the nozzle bell
///   of the pod at `center_mm` with exhaust `axis`.
/// \pre `root_tangent` and `axis` unit; `outlet_depth_mm >= 0`; `radius_mm > 0`;
///   `arrival_reach_max_mm > 0`; every input finite but `arrival_reach_max_mm`, which may be
///   `+inf`. A root on the bell's back gives a curve of four equal points.
/// \detail `nozzle_mm = center_mm + outlet_depth_mm axis`, `bell_mm = nozzle_mm -
///   k_thruster_nozzle_length_mm axis`, `L = |bell_mm - root_mm|`, `s = k_thruster_stiffness`, `u =
///   (bell_mm - root_mm) / L`, `c = axis · u`, the arrival `a = axis` when `c >= 0` or `L == 0`,
///   else `a = unit(axis - (1 + k_thruster_arrival_lead) c u)`; `curve = (root_mm, root_mm + s L
///   root_tangent, bell_mm - min(s L, arrival_reach_max_mm) a, bell_mm)`, `axis` and `radius_mm`
///   as given. So with the default (or any `arrival_reach_max_mm >= s L`) the arrival handle is `s
///   L` long, as long as the root's; with a smaller one it is exactly `arrival_reach_max_mm` long
///   along the same `a`, and the root's handle is unchanged. Consequences: the
///   curve starts on the root along `root_tangent`; it ends on the bell's back moving along `axis`
///   when the exhaust does not point back at the root, so the bell, the straight piece from
///   `bell_mm` to `nozzle_mm`, continues it without a turn; otherwise it ends moving forward along
///   the chord (`a · u > 0`), so no hairpin forms, `a` varies continuously with `axis`, and the
///   trunk turns into the bell by the angle between `a` and `axis`. The nozzle lies on the orb's
///   outlet sphere exactly as an orb's does, so a flame starts where an orb's flame starts;
///   `bell_mm` and `nozzle_mm` move continuously with `axis`. For `root_tangent == axis` along the
///   chord the curve is straight. Pure, deterministic.
[[nodiscard]] ThrusterStalk thrusterStalk(
    Vec3<double> const& root_mm, Vec3<double> const& root_tangent, Vec3<double> const& center_mm,
    Vec3<double> const& axis, double outlet_depth_mm, double radius_mm,
    double arrival_reach_max_mm = std::numeric_limits<double>::infinity());

/// \brief `path` as a DEEP antenna: `telescopeTube(path, k_thruster_antenna_sleeves)` with every
///   ring's half width capped so bands never swallow the sleeves on a folded stalk.
/// \pre `path` as `sampleTube` makes it.
/// \detail With `L` the last sample's `arc_mm` and `N = k_thruster_antenna_sleeves`, each ring's
///   `half_width_mm` becomes `min(half_width_mm, k_thruster_ring_max_spacing_share L / N)`; every
///   other field is `telescopeTube`'s. So at any `L > 0` every band stays at least `(1 -
///   k_thruster_ring_max_spacing_share) L / N` of arc clear of both path ends. A path that
///   gives `telescopeTube` nothing gives an empty tube. The cap can undercut
///   `k_telescope_ring_min_half_width_mm`: it trades that legibility floor for sleeve visibility on
///   a strongly bent stalk. Pure, deterministic.
[[nodiscard]] TelescopeTube thrusterAntenna(std::span<TubeSample const> path);

/// \brief The least distance (mm) between the centre line where a DEEP antenna's ring sits and
///   any other trunk's centre line: two rings of `k_telescope_ring_radius_share` times the stalk
///   radius side by side, so a ring clears the neighbouring trunk and its ring (engineering).
inline constexpr double k_thruster_ring_clearance_mm =
    2.0 * k_telescope_ring_radius_share * k_thruster_stalk_radius_mm;

/// \brief Where on `path` a DEEP antenna's rings may start: the `arc_mm` of the first sample from
///   which on every sample of `path` lies at least `k_thruster_ring_clearance_mm` from every
///   sample of every path in `others`.
/// \pre `path` empty or as `sampleTube` makes it.
/// \detail With `L` the last sample's `arc_mm`: an empty `path` gives 0; `others` empty, or every
///   sample clear, gives `path.front().arc_mm` (0 on a `sampleTube` path); when the last sample
///   is not clear, `L`. Distances are between sample centres only. Pure, deterministic.
[[nodiscard]] double thrusterRingClearArcMm(std::span<TubeSample const> path,
                                            std::span<std::vector<TubeSample> const> others);

/// \brief `thrusterRingClearArcMm` with `others` as views: the same result for the same samples.
/// \pre as the overload above.
[[nodiscard]] double thrusterRingClearArcMm(std::span<TubeSample const> path,
                                            std::span<std::span<TubeSample const> const> others);

/// \brief `path` as a DEEP antenna whose rings all lie at or past arc `from_arc_mm`: one plain
///   sleeve from the root to there, then `thrusterAntenna` of the path past it.
/// \pre `path` empty or as `sampleTube` makes it; `from_arc_mm` finite.
/// \detail With `L` the last sample's `arc_mm`: an empty `path` gives an empty tube;
///   `from_arc_mm <= 0` gives `thrusterAntenna(path)`; `from_arc_mm >= L` gives the sleeves of
///   `thrusterAntenna(path)` and no ring. Otherwise, with `K = tubeSampleAt(path, from_arc_mm)`
///   and `R` the path `K`, then every sample of `path` with `arc_mm > from_arc_mm`, each `arc_mm`
///   less `from_arc_mm`: the sleeves are `{path.front().center_mm, K.center_mm,
///   path.front().radius_mm, K.radius_mm}` followed by the sleeves of `thrusterAntenna(R)`, the
///   rings those of `thrusterAntenna(R)`. So the first sleeve ends on `K` with the radius the next
///   one starts with, every ring's centre lies past `K` by `(L - from_arc_mm) /
///   k_thruster_antenna_sleeves` of arc or more, and the last sleeve ends on the path's last
///   centre. Pure, deterministic.
[[nodiscard]] TelescopeTube thrusterAntennaFrom(std::span<TubeSample const> path,
                                                double from_arc_mm);

/// \brief How far from its root (mm) a CORE trunk's drawn tube starts: one stalk radius
///   (engineering).
inline constexpr double k_thruster_lead_in_mm = k_thruster_stalk_radius_mm;

/// \brief The direction a CORE trunk's drawn tube is led in from: the part of `-root_tangent`
///   across `up`, so the lead-in neither rises nor falls along `up`.
/// \pre `root_tangent`, `up` and `forward` unit, `forward` orthogonal to `up`; every input
///   finite.
/// \detail `h = -root_tangent + (root_tangent · up) up`; `unit(h)` when `|h| >= 1e-6`, else
///   `forward`. So the result is unit and orthogonal to `up` (within rounding), and turns less
///   than 90 degrees from `-root_tangent` whenever `root_tangent` is not along `up`. Pure,
///   deterministic.
[[nodiscard]] Vec3<double> thrusterLeadDirection(Vec3<double> const& root_tangent,
                                                 Vec3<double> const& up,
                                                 Vec3<double> const& forward);

/// \brief The piece a CORE trunk's drawn tube starts with, from `k_thruster_lead_in_mm` beside
///   the root along `lead_direction` to the root.
/// \pre `root_tangent` and `lead_direction` unit; every input finite.
/// \detail With `l = k_thruster_lead_in_mm` and `s = root_mm + l lead_direction`: `control_mm =
///   (s, s - (l / 3) lead_direction, root_mm - (l / 3) root_tangent, root_mm)`. So the span
///   starts on `s` moving along `-lead_direction` and ends on the root moving along
///   `root_tangent` (its end derivative is `l root_tangent`), the direction `thrusterStalk`'s
///   curve leaves the root in, so the joined path has no kink. With `lead_direction =
///   thrusterLeadDirection(root_tangent, up, ·)`, `(s - root_mm) · up == 0` (within rounding).
///   Pure, deterministic.
[[nodiscard]] CubicSpan thrusterLeadIn(Vec3<double> const& root_mm,
                                       Vec3<double> const& root_tangent,
                                       Vec3<double> const& lead_direction);

}  // namespace unbound::render
