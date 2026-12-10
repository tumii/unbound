/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <array>
#include <cstddef>
#include <span>
#include <vector>

#include "src/unbound/animation/skeleton_frame.hpp"
#include "src/unbound/render/glow_tuning.hpp"
#include "src/unbound/render/tube_path.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/vec3.hpp"

// The beard of mouth tentacles under the chin of a `k_twin_domes` helmet, at rest: its roots per
// suit, the torso it drapes over, its strands as a function of suit and head pitch, and their tube
// paths on a posed skeleton. Presentation only; render thread.
/// \todo ISSUE 26-11-15-02 CORE beard leftovers
namespace unbound::render {

/// \brief Knots per beard strand.
inline constexpr std::size_t k_core_beard_knots = 9;
/// \brief A strand's tip radius as a share of its root radius (engineering).
inline constexpr double k_core_beard_tip_share = 0.4;
/// \brief The emissive peak of a beard strand's stripes: dimmer than a tentacle arm's.
inline constexpr float k_core_beard_stripe_glow = 0.38f;
static_assert(k_core_beard_stripe_glow < k_glow_peak_tentacle_stripe);
/// \brief The beard is drawn when a root's radius covers at least this many pixels (engineering).
inline constexpr double k_core_beard_min_radius_px = 0.5;
/// \brief The table's pitch entries: `down = k_core_beard_first_down_deg + k_core_beard_step_deg
///   i` degrees for `i = 0 .. k_core_beard_entries - 1`: from `k_look_neck_up_limit_deg` up to
///   `k_look_neck_down_limit_deg` down, the head's range.
inline constexpr int k_core_beard_first_down_deg = -63;
inline constexpr int k_core_beard_step_deg = 2;
inline constexpr int k_core_beard_entries = 70;
/// \brief Tube samples per knot span of a strand (engineering).
inline constexpr std::size_t k_core_beard_samples_per_span = 3;

/// \brief One strand's root on the right half of the lower face, on the chin or along the jaw:
///   `right_share` of `helmet_half.right`, `forward_share` of `helmet_half.forward` before
///   `head_center.forward`, and its length as a share of `coreBeardLengthMm`.
struct CoreBeardRoot {
    double right_share = 0.0;
    double forward_share = 0.0;
    double length_share = 0.0;
};

/// \brief The right-side roots of `suit`'s beard, innermost first: 2 on the light, 4 on the
///   medium, 7 on the heavy; every `right_share` in (0, 1), strictly increasing; every
///   `length_share` in (0, 1], the first 1. Pure.
/// \pre `suit` valid.
[[nodiscard]] std::span<CoreBeardRoot const> coreBeardRoots(suit::SuitType suit);

/// \brief The longest strand's length (mm): strictly increasing from the light to the heavy.
/// \pre `suit` valid.
[[nodiscard]] double coreBeardLengthMm(suit::SuitType suit);

/// \brief A strand's root radius (mm); positive, not decreasing from the light to the heavy.
/// \pre `suit` valid.
[[nodiscard]] double coreBeardRootRadiusMm(suit::SuitType suit);

/// \brief How far body-frame point `(right, forward, up)` (mm, rest pose) lies outside the torso
///   the beard drapes over: the smallest of the drawn skins of `suit`'s `k_neck`, `k_yoke` and
///   `k_chest` parts (`render3d::coreSkinOutsideMm` for a part with anatomy, else
///   `bodyPartOutsideMm` of the `suitBody` part). Negative inside. Pure.
/// \pre `suit` valid.
[[nodiscard]] double coreBeardTorsoOutsideMm(suit::SuitType suit, double right, double forward,
                                             double up);

/// \brief One strand: its knots root first (rest body frame `(right, forward, up)` as `(x, y,
///   z)`, mm, with the head pitched about the head joint and neck, yoke and chest at rest) and its
///   radii. A neck pitch does not enter: `coreBeardTubes` places the strands at the posed head's
///   origin, wherever the neck carries it.
struct CoreBeardStrand {
    std::array<Vec3<double>, k_core_beard_knots> knots_mm{};
    double root_radius_mm = 0.0;
    double tip_radius_mm = 0.0;
};

/// \brief `suit`'s beard at `head_pitch_rad` (positive looking up, as `BodyMotion::head_pitch`),
///   clamped to the head's range `[-k_look_neck_down_limit_deg, k_look_neck_up_limit_deg]` degrees:
///   the right-side strands in `coreBeardRoots` order, then their mirror images in `right` in the
///   same order. Deterministic; the per-suit table is built on the first call for that suit (about
///   0.1 s for the heavy in an optimised build) and kept.
/// \pre `suit` valid; `head_pitch_rad` finite.
/// \detail Built by the drape rule: a table entry per pitch of `k_core_beard_*`, each strand
///   integrated from its root through a direction field that turns tangent to
///   `coreBeardTorsoOutsideMm` within 18 mm of it, frozen (carried rigidly with the head from the
///   previous entry) from the first entry, walking from looking up to looking down, where it
///   would move a knot more than 15 mm, bend more than 60 degrees or fold; between entries the
///   knots are linear in the pitch, then the strand is shifted as a whole (by under 0.05 mm) so
///   its root lies exactly on the pitched chin point. Held for every suit, strand and pitch in
///   range:
///   - Root: `knots_mm[0]` is the strand's chin point (`surfaceHit` of
///     `render3d::helmetStyleOutsideMm(suit, k_twin_domes, ·)` from below at the root's shares)
///     turned about the head joint's right axis by the pitch; so it moves rigidly with the head.
///     Turned back by the pitch it lies on the helmet's surface to the cast's precision:
///     `helmetStyleOutsideMm` there is within 0.02 mm of 0.
///   - Radii: `root_radius_mm == coreBeardRootRadiusMm(suit)`, `tip_radius_mm ==
///     k_core_beard_tip_share * root_radius_mm`.
///   - Length: the sum of the knot chords lies in `[0.9 L - 1, L + 1e-6]`, `L = length_share *
///     coreBeardLengthMm(suit)`.
///   - Mirror: strand `n + k` is strand `k` with every `right` negated (`n` the root count).
///   - Smooth: at a table pitch, consecutive knot chords turn at most 60 degrees.
///   - Continuous: between two pitches 1 degree apart no knot moves more than 8 mm.
///   - Clear: at a pitch where `coreBeardTorsoOutsideMm` at `knots_mm[0]` is at least
///     `root_radius_mm`, every sample of `coreBeardTube` from the third on lies outside the torso
///     by its radius (`coreBeardTorsoOutsideMm(center) >= radius_mm`). This holds at `head_pitch
///     >= 0` (level and looking up) on every suit. At deeper down pitches the root is inside the
///     chest and nothing is promised about clearance.
///   - Hanging: at `head_pitch >= 0` every sample of `coreBeardTube` from the third on lies below
///     the strand's root (its `up` smaller than `knots_mm[0]`'s). Not promised looking down.
///   The first table entry (the up limit) has no entry before it and is never frozen: its bend
///   and its chord sum keep the bounds above by the shipped roots, lengths and radii, not by the
///   rule.
[[nodiscard]] std::vector<CoreBeardStrand> coreBeardStrands(suit::SuitType suit,
                                                            double head_pitch_rad);

/// \brief `strand` as a tube path: `sampleTube(knotSpline(knots_mm), k_core_beard_samples_per_span,
///   root_radius_mm, tip_radius_mm)`, 25 samples, in the frame of the knots. Pure.
[[nodiscard]] std::vector<TubeSample> coreBeardTube(CoreBeardStrand const& strand);

/// \brief `suit`'s beard on `pose`, world mm: with `C = pose.bones[k_chest]`, `H =
///   pose.bones[k_head]`, the head pitch `p = atan2(H.forward · C.up, H.forward · C.forward)` and
///   `j` the head joint of `suitSkeleton(suit)`: each strand of `coreBeardStrands(suit, p)` with
///   every knot `k` mapped to `H.origin + C.right (k.right - j.right) + C.forward (k.forward -
///   j.forward) + C.up (k.up - j.up)`, then `coreBeardTube` of it. One path per strand, in strand
///   order. For a pose whose chest axes are the world axes (`right = +x`, `forward = +y`, `up =
///   +z`), whose head axes equal them and whose head origin is `j`, the paths equal
///   `coreBeardTube(coreBeardStrands(suit, 0)[i])`. A rigid motion of `pose` moves every sample's
///   centre by that motion.
/// \pre `suit` valid; `pose`'s chest and head frames orthonormal.
[[nodiscard]] std::vector<std::vector<TubeSample>> coreBeardTubes(SkeletonPose const& pose,
                                                                  suit::SuitType suit);

/// \brief The centre of the first sample of `coreBeardTubes(pose, suit)`'s first path (world mm),
///   computed without sampling any path: knot 0 of strand 0 mapped onto `pose` as `coreBeardTubes`
///   maps it. That sample's radius is `coreBeardRootRadiusMm(suit)`. Pure.
/// \pre as `coreBeardTubes`.
[[nodiscard]] Vec3<double> coreBeardRootMm(SkeletonPose const& pose, suit::SuitType suit);

/// \brief Whether the beard is drawn at a projected root radius of `root_radius_px`:
///   `root_radius_px >= k_core_beard_min_radius_px`; true for infinity (an unset detail scale).
[[nodiscard]] constexpr bool coreBeardDrawn(double root_radius_px) {
    return !(root_radius_px < k_core_beard_min_radius_px);
}

}  // namespace unbound::render
