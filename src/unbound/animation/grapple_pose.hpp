/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <algorithm>
#include <span>
#include <vector>

#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/grapple.hpp"
#include "unbound/state/agent.hpp"

// The grapple rope's own render-facing geometry: pure, header-only, untyped
// Vec3<double> (mm magnitudes) like the rest of the render-facing pose layer (flag_pose.hpp,
// weapon_pose.hpp), so neither renderer needs the typed mp-units state to draw a rope.
namespace unbound {

/// \brief One polyline both renderers draw a grapple rope from. An empty `points_mm` means draw
///   nothing.
struct GrappleRope {
    std::vector<Vec3<double>> points_mm;
};

/// \brief The polyline both renderers draw for `s`'s rope with the launcher muzzle at `hand_mm`.
/// \detail `k_flying`/`k_attached`: `hand_mm` followed by `rope_path_mm[1..]` (the caller passes
///   `ropePath(...).points_mm`, whose first point is the sim's owner end). `k_retracting`: t =
///   clamp(1 - remaining_ns / Grapple::retract, 0, 1), `[hand_mm, lerp(anchor, hand_mm, t)]`
///   (`rope_path_mm` is not read). `k_idle`: empty. `k_flying`/`k_attached` with a
///   `rope_path_mm` of fewer than two points: empty. Pure.
/// \todo ISSUE 26-09-26-03 State grapple/turret invariants and tidy constants
[[nodiscard]] inline GrappleRope grappleRopeGeometry(PlayerState const& s,
                                                     std::span<Vec3<double> const> rope_path_mm,
                                                     Vec3<double> const& hand_mm) {
    switch (s.live.grapple.phase) {
        case GrapplePhase::k_flying:
        case GrapplePhase::k_attached: {
            if (rope_path_mm.size() < 2) return GrappleRope{};
            std::vector<Vec3<double>> points;
            points.reserve(rope_path_mm.size());
            points.push_back(hand_mm);
            points.insert(points.end(), rope_path_mm.begin() + 1, rope_path_mm.end());
            return GrappleRope{points};
        }
        case GrapplePhase::k_retracting: {
            Vec3<double> const anchor_mm{
                static_cast<double>(s.live.grapple.anchor.x.numerical_value_in(mm)),
                static_cast<double>(s.live.grapple.anchor.y.numerical_value_in(mm)),
                static_cast<double>(s.live.grapple.anchor.z.numerical_value_in(mm))};
            double const remaining_ns = static_cast<double>(toNanos(s.live.grapple.remaining_ns));
            double const duration_ns = static_cast<double>(
                toNanos(extension<weapon::Grapple>(weapon::WeaponType::k_grapple)->retract));
            double const t = std::clamp(1.0 - remaining_ns / duration_ns, 0.0, 1.0);
            return GrappleRope{{hand_mm, anchor_mm + (hand_mm - anchor_mm) * t}};
        }
        case GrapplePhase::k_idle:
            break;
    }
    return GrappleRope{};
}

}  // namespace unbound
