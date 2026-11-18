#pragma once

#include <cstddef>
#include <span>
#include <vector>

#include "src/unbound/render/tube_path.hpp"
#include "unbound/common/vec3.hpp"

// The trunk that takes a thruster orb's place on the CORE and DEEP suits: pure geometry from a root
// on the body and a pod pose. Its bell ends on the orb's outlet, so a flame starts where an orb's
// flame starts. World millimetres throughout.
namespace unbound::render {

/// \brief A stalk's radius (mm): 1.25 times the flame's base radius of 20 mm.
inline constexpr double k_thruster_stalk_radius_mm = 25.0;
/// \brief How far a trunk's cubic handles reach, as a share of its span: small enough that a bow
///   goes away from its root, large enough to leave the root along its tangent (engineering).
inline constexpr double k_thruster_stiffness = 0.35;
/// \brief How much of an exhaust pointing back at the root a trunk's arrival turns into going
///   forward along its chord, so it comes to the nozzle from the side and not over a hairpin
///   (engineering).
inline constexpr double k_thruster_arrival_lead = 0.5;
/// \brief A trunk's radius at its root as a share of its stalk radius (engineering).
/// \todo ISSUE 26-11-02-12 Decide: thruster trunks narrow toward the root
inline constexpr double k_thruster_root_share = 0.75;
/// \brief Pieces per span of a trunk's sampled path: a trunk with a knee has two spans, any other
///   one (engineering).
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
/// \brief How far (mm) a trunk's last ball stops short of touching the nozzle disc along the path,
///   so the whole disc shows on a trunk arriving within about 45 degrees of the axis (engineering).
inline constexpr double k_thruster_tentacle_end_clearance_mm = 12.0;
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
/// \pre `root_tangent` and `axis` unit; `outlet_depth_mm >= 0`; `radius_mm > 0`; every input
///   finite. A root on the bell's back gives a curve of four equal points.
/// \detail `nozzle_mm = center_mm + outlet_depth_mm axis`, `bell_mm = nozzle_mm -
///   k_thruster_nozzle_length_mm axis`, `L = |bell_mm - root_mm|`, `s = k_thruster_stiffness`, `u =
///   (bell_mm - root_mm) / L`, `c = axis · u`, the arrival `a = axis` when `c >= 0` or `L == 0`,
///   else `a = unit(axis - (1 + k_thruster_arrival_lead) c u)`; `curve = (root_mm, root_mm + s L
///   root_tangent, bell_mm - s L a, bell_mm)`, `axis` and `radius_mm` as given. Consequences: the
///   curve starts on the root along `root_tangent`; it ends on the bell's back moving along `axis`
///   when the exhaust does not point back at the root, so the bell, the straight piece from
///   `bell_mm` to `nozzle_mm`, continues it without a turn; otherwise it ends moving forward along
///   the chord (`a · u > 0`), so no hairpin forms, `a` varies continuously with `axis`, and the
///   trunk turns into the bell by the angle between `a` and `axis`. The nozzle lies on the orb's
///   outlet sphere exactly as an orb's does, so a flame starts where an orb's flame starts;
///   `bell_mm` and `nozzle_mm` move continuously with `axis`. For `root_tangent == axis` along the
///   chord the curve is straight. Pure, deterministic.
[[nodiscard]] ThrusterStalk thrusterStalk(Vec3<double> const& root_mm,
                                          Vec3<double> const& root_tangent,
                                          Vec3<double> const& center_mm, Vec3<double> const& axis,
                                          double outlet_depth_mm, double radius_mm);

/// \brief The first span of a trunk with a knee: from `root_mm`, leaving along `root_tangent`, to
///   `knee_mm`, arriving along `knee_tangent`.
/// \pre both tangents unit; every input finite.
/// \detail With `L = |knee_mm - root_mm|` and `s = k_thruster_stiffness`: `control_mm = (root_mm,
///   root_mm + s L root_tangent, knee_mm - s L knee_tangent, knee_mm)`. So the span starts on the
///   root along `root_tangent` and ends on the knee along `knee_tangent`, where
///   `thrusterStalk(knee_mm, knee_tangent, ...)` continues with the same direction (the joined
///   path has no kink). `L == 0` gives four equal points. Pure, deterministic.
[[nodiscard]] CubicSpan thrusterDropSpan(Vec3<double> const& root_mm,
                                         Vec3<double> const& root_tangent,
                                         Vec3<double> const& knee_mm,
                                         Vec3<double> const& knee_tangent);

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

/// \brief `path` of a trunk with a knee at arc length `knee_arc_mm` as a DEEP antenna: one plain
///   sleeve from the root to the knee, then `thrusterAntenna` of the path past the knee, so no ring
///   sits on the knee or above it, where the trunk lies sunk in the back beside its neighbours.
/// \pre `path` empty or as `sampleTube` makes it; `knee_arc_mm` finite.
/// \detail With `L` the last sample's `arc_mm`: an empty `path` gives an empty tube; `knee_arc_mm
///   <= 0` or `knee_arc_mm >= L` gives `thrusterAntenna(path)`. Otherwise, with `K =
///   tubeSampleAt(path, knee_arc_mm)` and `R` the path `K`, then every sample of `path` with
///   `arc_mm > knee_arc_mm`, each `arc_mm` less `knee_arc_mm`: the sleeves are `{path.front().
///   center_mm, K.center_mm, path.front().radius_mm, K.radius_mm}` followed by the sleeves of
///   `thrusterAntenna(R)`, the rings those of `thrusterAntenna(R)`. So the first sleeve ends on
///   the knee with the radius the next one starts with, every ring's centre lies past the knee by
///   `(L - knee_arc_mm) / k_thruster_antenna_sleeves` of arc or more, and the last sleeve ends on
///   the path's last centre. Pure, deterministic.
[[nodiscard]] TelescopeTube thrusterKneeAntenna(std::span<TubeSample const> path,
                                                double knee_arc_mm);

/// \brief `path` cut short for a trunk of either faction: a tube ending on the path's end would
///   cross the nozzle disc, and a striped tube ends in a ball of the path's radius on its last
///   sample.
/// \pre `path` non-empty, as `sampleTube` makes it.
/// \detail With `L` the last sample's `arc_mm`, `R` its `radius_mm` and `A = L - R -
///   k_thruster_tentacle_end_clearance_mm`: `A <= 0` gives an empty path; otherwise every sample
///   with `arc_mm < A`, in order, then `tubeSampleAt(path, A)`. So the last ball's centre is `R +
///   k_thruster_tentacle_end_clearance_mm` of arc before the path's end. Pure, deterministic.
[[nodiscard]] std::vector<TubeSample> thrusterTentaclePath(std::span<TubeSample const> path);

}  // namespace unbound::render
