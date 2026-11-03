#pragma once

#include <array>
#include <cstddef>
#include <optional>

#include "src/unbound/animation/weapon_progress.hpp"
#include "unbound/common/angle.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/game/speed_lance.hpp"
#include "unbound/kinematics/speed_lance.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/modelling/weapon/speed_lance.hpp"
#include "unbound/state/agent.hpp"

// The drawn speed lance on the sim's own axis (kinematics/speed_lance.hpp): a shaft, a taper to the
// tip and three rings that light at the closing speeds that one-shot a standing light, medium or
// heavy suit. Presentation only.
namespace unbound {

/// \brief Radius of the drawn lance's shaft.
inline constexpr MilliMeterI32 k_speed_lance_shaft_radius = 20 * mm;
/// \brief Length of the taper: the lance's last stretch narrows from the shaft radius to a point.
inline constexpr MilliMeterI32 k_speed_lance_taper_length = 1000 * mm;
/// \brief Radius of each ring.
inline constexpr MilliMeterI32 k_speed_lance_ring_radius = 28 * mm;
/// \brief Half a ring's width along the lance.
inline constexpr MilliMeterI32 k_speed_lance_ring_half_width = 15 * mm;
/// \brief Distance from the tip back to ring 0's centre.
inline constexpr MilliMeterI32 k_speed_lance_ring_offset = 1080 * mm;
/// \brief Distance between consecutive ring centres.
inline constexpr MilliMeterI32 k_speed_lance_ring_spacing = 80 * mm;
/// \brief Number of rings.
inline constexpr std::size_t k_speed_lance_ring_count = 3;
/// \brief The suit whose one-shot speed lights ring `i`: ring 0 (nearest the tip) the light,
///   ring 1 the medium, ring 2 (nearest the wielder) the heavy.
inline constexpr std::array<suit::SuitType, k_speed_lance_ring_count> k_speed_lance_ring_suits{
    suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy};

static_assert(k_speed_lance_taper_length + k_speed_lance_ring_half_width <
                  k_speed_lance_ring_offset,
              "every ring lies behind the taper");
static_assert(k_speed_lance_ring_offset + 2 * k_speed_lance_ring_spacing +
                      k_speed_lance_ring_half_width <
                  k_speed_lance_length,
              "every ring lies on the shaft");
static_assert(k_speed_lance_ring_radius > k_speed_lance_shaft_radius,
              "a ring stands proud of the shaft");
static_assert(k_speed_lance_ring_spacing > 2 * k_speed_lance_ring_half_width, "rings do not touch");
static_assert(k_speed_lance_taper_length < k_speed_lance_length, "the taper is part of the lance");

/// \brief One ring of the drawn lance: its centre on the axis and whether it glows.
struct SpeedLanceRing {
    Vec3<Length> center;
    bool lit = false;
};

/// \brief The drawn lance: the sim's axis, where the taper starts, and the rings in ring order.
struct SpeedLancePose {
    SpeedLanceAxis axis;
    Vec3<Length> taper_start;
    std::array<SpeedLanceRing, k_speed_lance_ring_count> rings;
};

/// \brief `state`'s drawn speed lance: `nullopt` unless `speedLanceOut(state)`; else, with
///   `A = speedLanceAxis(state)` and `v = speedLanceClosingSpeed(state.live.body.velocity, zero,
///   A.direction)` (the wielder's own speed along the lance against a standing target):
///   `axis = A`; `taper_start = A.tip - A.direction * k_speed_lance_taper_length`; ring `i` has
///   `center = A.tip - A.direction * (k_speed_lance_ring_offset + i * k_speed_lance_ring_spacing)`
///   and `lit = v >= speedLanceOneShotSpeed(k_speed_lance_ring_suits[i])`.
/// \pre `state.spawn.suit_type` valid.
/// \detail `axis` equals `speedLanceAxis(state)` exactly, so the drawn tip is the hit zone's tip.
///   `taper_start` and every ring centre lie on the segment butt -> tip, every ring between the
///   butt and `taper_start`, ring centres strictly farther from the tip with growing `i` and
///   equally spaced. The lit rings are always a prefix: none, ring 0, rings 0-1, or all three,
///   since the one-shot speeds strictly increase over light, medium, heavy. At rest, moving away
///   from the tip (velocity against `A.direction`) or moving perpendicular to the lance: none lit.
///   The lit flags read only the velocity and the direction, so translating the body changes no
///   flag. Pure.
[[nodiscard]] inline std::optional<SpeedLancePose> speedLancePose(PlayerState const& state) {
    if (!speedLanceOut(state)) return std::nullopt;
    SpeedLanceAxis const axis = speedLanceAxis(state);
    Speed const closing =
        speedLanceClosingSpeed(state.live.body.velocity, Vec3<ExactSpeed>{}, axis.direction);
    SpeedLancePose pose{
        axis, axis.tip - axis.direction * MilliMeterF64{k_speed_lance_taper_length}, {}};
    for (std::size_t i = 0; i < k_speed_lance_ring_count; ++i) {
        MilliMeterF64 const back =
            MilliMeterF64{k_speed_lance_ring_offset} +
            static_cast<double>(i) * MilliMeterF64{k_speed_lance_ring_spacing};
        pose.rings[i] =
            SpeedLanceRing{axis.tip - axis.direction * back,
                           closing >= speedLanceOneShotSpeed(k_speed_lance_ring_suits[i])};
    }
    return pose;
}

/// \brief The shaft as one box, for the 2D slice view: `center` the midpoint of `pose.axis.butt`
///   and `pose.axis.tip`, `forward = pose.axis.direction`, `(right, forward, up) =
///   detail::aimBasis(pose.axis.direction)` (kinematics/weapon_pose.hpp), `half_extents = (r, r,
///   |tip - butt| / 2)` with `r = k_speed_lance_shaft_radius` (x along `right`, y along `up`,
///   z along `forward`, as every `WeaponBoxPose`). Pure.
[[nodiscard]] inline WeaponBoxPose speedLanceShaftBox(SpeedLancePose const& pose) {
    detail::AimBasis const basis = detail::aimBasis(pose.axis.direction);
    Vec3<Length> const along = pose.axis.tip - pose.axis.butt;
    Length const radius = MilliMeterF64{k_speed_lance_shaft_radius};
    return WeaponBoxPose{pose.axis.butt + along * 0.5, basis.forward, basis.right, basis.up,
                         Vec3<Length>{radius, radius, magnitude(along) * 0.5}};
}

/// \brief `state` with its committed look replaced: `live.look.view_yaw =
///   yawToQuantum(heading_yaw)` and `live.look.view_pitch = pitchToQuantum(view_pitch)`
///   (common/angle.hpp), every other field unchanged. For drawing the ego's lance on the frame's
///   own look, so its tip is the first-person camera's centre.
/// \pre `heading_yaw` and `view_pitch` finite (radians); `view_pitch` within the look's clamp of
///   +-pi/2.
/// \detail So `speedLanceAxis(stateWithLook(s, y, p)).tip` is `eyePointForLook(s, y', p') +
///   aimDirFromYawPitch(y', p') * k_speed_lance_tip_distance` with `y'`, `p'` the angles after the
///   quantum round trip (within 1 mm of the unquantized ray's point at that distance). Pure.
[[nodiscard]] inline PlayerState stateWithLook(PlayerState state, double heading_yaw,
                                               double view_pitch) {
    state.live.look.view_yaw = yawToQuantum(heading_yaw);
    state.live.look.view_pitch = pitchToQuantum(view_pitch);
    return state;
}

}  // namespace unbound
