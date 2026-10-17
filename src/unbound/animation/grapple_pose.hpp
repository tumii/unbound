#pragma once

#include <algorithm>
#include <cstdint>
#include <vector>

#include "src/unbound/core/units.hpp"
#include "src/unbound/core/vec3.hpp"
#include "unbound/common/weapon/grapple.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/agent_presentation.hpp"

// The grapple cord's own render-facing geometry: pure, header-only, untyped
// Vec3<double> (mm magnitudes) like the rest of the render-facing pose layer (flag_pose.hpp,
// weapon_pose.hpp), so neither renderer needs the typed mp-units state to draw a cord.
namespace unbound {

/// \brief One polyline both renderers draw a grapple cord from, plus its own opacity. An empty
///   `points_mm` means draw nothing.
struct GrappleRope {
    std::vector<Vec3<double>> points_mm;
    double alpha = 1.0;
};

/// \brief The polyline both renderers draw for `s`'s cord with the arm hand at `hand_mm`, with
///   `presentation` the agent's (kinematics/presentation_fold.hpp).
/// \detail Attached (`s.live.grapple.target != k_none`): `[hand_mm,
///   s.live.grapple.bends[0..count-1] as raw mm, s.live.grapple.anchor as raw mm]`, alpha 1. Else
///   while `presentation.grapple_miss == k_retracting`: `t = clamp(1 - s.live.grapple.remaining_ns
///   / Grapple::retract, 0, 1)`, `hook = lerp(anchor, hand_mm, t)`, `[hand_mm, hook]`, alpha 1.
///   Else while `presentation.grapple_miss == k_flying_off`: `t = clamp(1 -
///   s.live.grapple.remaining_ns / the grapple row's lifetime, 0, 1)`, `dir = normalize(anchor -
///   presentation.grapple_cast_origin)` (zero vector when degenerate), `shift = dir *
///   Grapple::flyoff_speed * t * (that lifetime in seconds)`, `[cast_origin + shift, anchor +
///   shift]`, alpha `1 - t`. Otherwise (`k_none` and not attached): empty `points_mm`. Pure.
/// \todo ISSUE 26-09-26-03 State grapple/turret invariants and tidy constants
[[nodiscard]] inline GrappleRope grappleRopeGeometry(PlayerState const& s,
                                                     AgentPresentation const& presentation,
                                                     Vec3<double> const& hand_mm) {
    Vec3<double> const anchor_mm{
        static_cast<double>(s.live.grapple.anchor.x.numerical_value_in(mm)),
        static_cast<double>(s.live.grapple.anchor.y.numerical_value_in(mm)),
        static_cast<double>(s.live.grapple.anchor.z.numerical_value_in(mm))};

    if (s.live.grapple.target != GrappleTargetKind::k_none) {
        std::vector<Vec3<double>> points;
        points.push_back(hand_mm);
        for (std::uint8_t i = 0; i < s.live.grapple.bend_count; ++i) {
            Vec3Point<ExactLength> const& bend = s.live.grapple.bends[i];
            points.push_back(Vec3<double>{static_cast<double>(bend.x.numerical_value_in(mm)),
                                          static_cast<double>(bend.y.numerical_value_in(mm)),
                                          static_cast<double>(bend.z.numerical_value_in(mm))});
        }
        points.push_back(anchor_mm);
        return GrappleRope{points, 1.0};
    }

    if (presentation.grapple_miss == GrappleMissKind::k_retracting) {
        double const remaining_ns = static_cast<double>(toNanos(s.live.grapple.remaining_ns));
        double const duration_ns = static_cast<double>(
            toNanos(extension<weapon::Grapple>(weapon::WeaponType::k_grapple)->retract));
        double const t = std::clamp(1.0 - remaining_ns / duration_ns, 0.0, 1.0);
        Vec3<double> const hook = anchor_mm + (hand_mm - anchor_mm) * t;
        return GrappleRope{{hand_mm, hook}, 1.0};
    }

    if (presentation.grapple_miss == GrappleMissKind::k_flying_off) {
        double const remaining_ns = static_cast<double>(toNanos(s.live.grapple.remaining_ns));
        double const duration_ns =
            static_cast<double>(toNanos(weapon::describe(weapon::WeaponType::k_grapple).lifetime));
        double const t = std::clamp(1.0 - remaining_ns / duration_ns, 0.0, 1.0);
        Vec3<double> const origin_mm{
            static_cast<double>(presentation.grapple_cast_origin.x.numerical_value_in(mm)),
            static_cast<double>(presentation.grapple_cast_origin.y.numerical_value_in(mm)),
            static_cast<double>(presentation.grapple_cast_origin.z.numerical_value_in(mm))};
        Vec3<double> const dir = normalized(anchor_mm - origin_mm);
        double const duration_s = duration_ns * 1e-9;
        double const flyoff_mm_s =
            static_cast<double>(extension<weapon::Grapple>(weapon::WeaponType::k_grapple)
                                    ->flyoff_speed.numerical_value_in(mm / mp_units::si::second));
        Vec3<double> const shift = dir * (flyoff_mm_s * t * duration_s);
        return GrappleRope{{origin_mm + shift, anchor_mm + shift}, 1.0 - t};
    }

    return GrappleRope{};
}

}  // namespace unbound
