/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>

#include "src/unbound/animation/body_motion.hpp"
#include "src/unbound/animation/gait_state.hpp"
#include "unbound/common/enum.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/kinematics/suit.hpp"

// The legs of a suit on foot: a cadence and a stance sweep that fit the ground speed, flight
// phases at speed, every travel direction, planted feet that stay put on the ground, and a foot
// plant on a sharp change of direction. Two lags (`k_gait_velocity_lag_ns`,
// `k_gait_speed_lag_ns`) keep the feet behind the input; above the legs only `drop` follows the
// gait's gate. Frames: `right` and `forward` are along the aim heading. Header-only and pure.
// ISSUE 26-10-30-05 Gait follow-ups
namespace unbound {

/// \brief The horizontal speed above which a grounded suit off its skis steps (0.3 m/s); below
///   it the legs rest. Engineering, a first value.
inline constexpr Speed k_walk_min_speed = 0.3 * m / s;

/// \brief The foot's reach from its rest place as a share of the suit's leg (hip to ankle at
///   rest). `walkDrop` is searched against it. Engineering.
inline constexpr double k_step_half_leg_share = 7.0 / 20.0;

/// \brief The walking swing lift as a share of the suit's leg. Engineering.
inline constexpr double k_step_lift_leg_share = 1.0 / 8.0;

/// \brief The cadence (cycles per second) at speed 0, before the leg factor: about 1 cycle/s at
///   1.5 m/s, a walk.
inline constexpr double k_gait_cadence_low_hz = 0.75;

/// \brief The cadence (cycles per second) at `k_run_top_speed`, before the leg factor: a
///   sprinter's 4.5 m cycle at 10 m/s.
inline constexpr double k_gait_cadence_top_hz = 2.2;

/// \brief The largest share of a cycle a foot is down: a walk's duty factor.
inline constexpr double k_gait_stance_share_max = 0.6;

/// \brief The swing lift at `k_run_top_speed` as a share of the suit's leg: the heel recovery of a
///   run. Bounded by promises D and E (body_motion_drive.hpp).
inline constexpr double k_gait_lift_run_leg_share = 0.40;

/// \brief The speed where the run's lift and toe-off start: the walk-run transition.
inline constexpr Speed k_gait_lift_walk_speed = 2.0 * m / s;

/// \brief The toe-off pitch at or below `k_gait_lift_walk_speed`, radians (20 degrees).
inline constexpr double k_gait_toe_off_walk = 20.0 * std::numbers::pi / 180.0;

/// \brief The toe-off pitch at `k_run_top_speed`, radians (55 degrees).
inline constexpr double k_gait_toe_off_run = 55.0 * std::numbers::pi / 180.0;

/// \brief Ankle to ball of the foot as a share of the suit's leg.
inline constexpr double k_gait_toe_leg_share = 0.2;

/// \brief The lag of the velocity that sets the landing target and the plant, ns (60 ms).
inline constexpr std::int64_t k_gait_velocity_lag_ns = 60'000'000;

/// \brief The lag of the speed that sets cadence and sweep, ns (150 ms): it carries the cadence
///   through a reversal's zero crossing.
inline constexpr std::int64_t k_gait_speed_lag_ns = 150'000'000;

/// \brief A plant fires when the true velocity along the lagged one falls under this share of the
///   lagged speed. At constant deceleration that is at most one velocity lag before the zero
///   crossing, less while the lag settles: about 48 ms from a settled run at `k_run_accel`, about
///   42 ms on a short strafe, with frames much shorter than the lag.
inline constexpr double k_gait_plant_ratio = 0.5;

/// \brief The lagged speed below which no plant fires (3 m/s): no sharp change to show.
inline constexpr Speed k_gait_plant_min_speed = 3.0 * m / s;

/// \brief The sweep position (1 at the landing, -1 at lift-off) from which a planted foot is held
///   as it is: the body travels on past the trigger, and the foot needs that room.
inline constexpr double k_gait_plant_hold_w = 0.5;

/// \brief The sweep position above which a planted foot is too far out to be held: it would reach
///   the edge of its reach soon after the turn. It is placed again, inward, like a swinging foot.
inline constexpr double k_gait_plant_hold_w_max = 0.75;

/// \brief The longest time a plant's landing takes, ns (40 ms): under the trigger's lead on the
///   zero crossing at `k_run_accel` with frames much shorter than it, so under those conditions the
///   foot is down by the turning point.
inline constexpr std::int64_t k_gait_plant_land_ns = 40'000'000;

/// \brief Where a plant's foot lands, as a share of its landing for the old travel: the rest of the
///   reach is left to push through.
inline constexpr double k_gait_plant_land_share = 0.45;

/// \brief The shortest swing after a forced lift, ns (100 ms): no teleporting foot.
inline constexpr std::int64_t k_gait_min_swing_ns = 100'000'000;

/// \brief The longest the other foot stays in the air once a plant's foot has left, ns (130 ms),
///   at that lift-off; a falling cadence can stretch what remains. The body pushed off and the next
///   foot comes down. A swing that lifts off shorter than this also lifts less, its peak scaled by
///   its time over this one, so a quick swing does not hop.
inline constexpr std::int64_t k_gait_plant_flight_ns = 130'000'000;

/// \brief The fastest a foot's pitch changes, radians per second: at most 0.2 radians (about 11
///   degrees) per `k_gait_step_ns`. Above what the steady swing asks for at any speed, so it acts
///   only where a plant, a forced lift or a held foot's push-off would otherwise pop.
inline constexpr double k_gait_pitch_rate = 20.0;

/// \brief The share of `k_gait_pitch_rate` a steady heel lead rises at: under the limit, so the
///   limit never clips the steady gait.
inline constexpr double k_gait_heel_rate_share = 0.95;

/// \brief The fastest a swinging foot's horizontal offset changes, mm per second (10 m/s): at most
///   100 mm per `k_gait_step_ns`. Above the fastest steady swing, so it acts only where a plant
///   changes the landing under a running swing.
inline constexpr double k_gait_swing_rate_mm_s = 10000.0;

/// \brief The longest sub-step of `advanceGait`, ns (10 ms): frame-rate independence.
inline constexpr std::int64_t k_gait_step_ns = 10'000'000;

/// \brief The travel `t` the feet step along, in the heading frame.
///   `right` and `forward` are the components; `|t| <= 1`, 1 in a steady run.
struct GaitTravel {
    double right = 0.0;
    double forward = 0.0;
};

/// \brief The foot's reach from its rest place: `restLegLength(suit) * k_step_half_leg_share`.
/// \pre `suit` valid. Pure.
[[nodiscard]] inline Length legSweepRadius(suit::SuitType suit) {
    return restLegLength(suit) * k_step_half_leg_share;
}

/// \brief The step cycles per second of `suit` at the horizontal speed `speed`.
/// \pre `suit` valid; `speed >= 0`.
/// \detail `(L + (T - L) * min(speed, k_run_top_speed) / k_run_top_speed) * sqrt(leg_m / leg)`
///   with `L = k_gait_cadence_low_hz`, `T = k_gait_cadence_top_hz`, `leg =
///   restLegLength(suit)`, `leg_m` the medium suit's. Positive; strictly increasing up to
///   `k_run_top_speed`, constant above it; at one speed light > medium > heavy, because
///   light's leg < medium's < heavy's. Direction plays no part. Pure.
[[nodiscard]] inline double gaitCadence(suit::SuitType suit, Speed speed) {
    double const share = std::min(
        speed.numerical_value_in(mm / s) / k_run_top_speed.numerical_value_in(mm / s), 1.0);
    double const leg_factor =
        std::sqrt(restLegLength(suit::SuitType::k_medium).numerical_value_in(mm) /
                  restLegLength(suit).numerical_value_in(mm));
    return (k_gait_cadence_low_hz + (k_gait_cadence_top_hz - k_gait_cadence_low_hz) * share) *
           leg_factor;
}

/// \brief The half stance sweep of `suit` at `speed` along the travel, before the side factor:
///   `min(legSweepRadius(suit), speed * k_gait_stance_share_max / (2 * gaitCadence(suit, speed)))`.
/// \pre as `gaitCadence`.
/// \detail Non-decreasing in `speed` and never above `legSweepRadius(suit)`; 0 at speed 0.
///   Pure.
[[nodiscard]] inline Length gaitHalfSweep(suit::SuitType suit, Speed speed) {
    return std::min(legSweepRadius(suit),
                    Length{speed.numerical_value_in(mm / s) * k_gait_stance_share_max /
                           (2.0 * gaitCadence(suit, speed)) * mm});
}

/// \brief The share of a cycle a foot is down: `min(k_gait_stance_share_max, 2 * A *
///   gaitCadence(suit, speed) / speed)` with `A = gaitHalfSweep(suit, speed) / sqrt(1 + 3 *
///   travel.right^2)`.
/// \pre as `gaitCadence`, `speed > 0`; `|travel| <= 1`.
/// \detail For a unit travel: above 0.5 just over `k_walk_min_speed` going straight ahead or
///   back (both feet down for part of the cycle: a walk), below 0.5 at `k_run_top_speed` in every
///   direction and on every suit (both feet up for part of the cycle: a run). Never above
///   `k_gait_stance_share_max`. Pure.
[[nodiscard]] inline double gaitStanceShare(suit::SuitType suit, Speed speed, GaitTravel travel) {
    double const half_sweep = gaitHalfSweep(suit, speed).numerical_value_in(mm) /
                              std::sqrt(1.0 + 3.0 * travel.right * travel.right);
    return std::min(k_gait_stance_share_max,
                    2.0 * half_sweep * gaitCadence(suit, speed) / speed.numerical_value_in(mm / s));
}

namespace detail {

/// \brief The share of a run's lift and swing pitch a view elevation (radians) leaves: 1 for
///   `|view_elevation| <= 45` degrees, falling linearly to 0 at 60 degrees and beyond.
[[nodiscard]] inline double gaitLookShare(double view_elevation) {
    double const degree = std::numbers::pi / 180.0;
    return std::clamp((60.0 * degree - std::abs(view_elevation)) / (15.0 * degree), 0.0, 1.0);
}

}  // namespace detail

/// \brief The peak height of a swing, at `speed`, along a travel with half sweep `half_sweep`,
///   viewed at elevation `view_elevation` (radians).
/// \pre as `gaitCadence`; `half_sweep >= 0`.
/// \detail `min(leg * k_step_lift_leg_share, half_sweep / 2) + leg * (k_gait_lift_run_leg_share -
///   k_step_lift_leg_share) * r * m`, with `r = clamp((speed - k_gait_lift_walk_speed) /
///   (k_run_top_speed - k_gait_lift_walk_speed), 0, 1)` and `m` 1 for `|view_elevation| <= 45`
///   degrees, falling linearly to 0 at 60 degrees and beyond. Non-decreasing in `speed`.
///   Continuous. Pure.
[[nodiscard]] inline Length gaitSwingLift(suit::SuitType suit, Speed speed, Length half_sweep,
                                          double view_elevation) {
    Length const leg = restLegLength(suit);
    double const walk = k_gait_lift_walk_speed.numerical_value_in(mm / s);
    double const run_share = std::clamp((speed.numerical_value_in(mm / s) - walk) /
                                            (k_run_top_speed.numerical_value_in(mm / s) - walk),
                                        0.0, 1.0);
    double const look_share = detail::gaitLookShare(view_elevation);
    return std::min(leg * k_step_lift_leg_share, half_sweep / 2.0) +
           leg * (k_gait_lift_run_leg_share - k_step_lift_leg_share) * run_share * look_share;
}

/// \brief The toe-off pitch at `speed`, radians: `k_gait_toe_off_walk` up to
///   `k_gait_lift_walk_speed`, rising linearly to `k_gait_toe_off_run` at `k_run_top_speed`,
///   constant beyond. Positive. Pure.
[[nodiscard]] inline double gaitToeOff(Speed speed) {
    double const walk = k_gait_lift_walk_speed.numerical_value_in(mm / s);
    double const run_share = std::clamp((speed.numerical_value_in(mm / s) - walk) /
                                            (k_run_top_speed.numerical_value_in(mm / s) - walk),
                                        0.0, 1.0);
    return k_gait_toe_off_walk + (k_gait_toe_off_run - k_gait_toe_off_walk) * run_share;
}

/// \brief The travel `state` steps along for the sample's heading.
/// \pre `sample`'s headings unit.
/// \detail With `v = state.velocity_mm_s`, `u = (dot(v, heading_right), dot(v, heading_forward))`
///   and `S = max(state.speed_mm_s, |v|)`: `u / S`, or zero when `S < 1` mm/s. `|t| <= 1`;
///   passes smoothly through 0 when the lagged velocity reverses. Pure.
[[nodiscard]] inline GaitTravel gaitTravel(GaitState const& state, GaitSample const& sample) {
    Vec3<double> const v{state.velocity_mm_s.x, state.velocity_mm_s.y, 0.0};
    double const scale = std::max(state.speed_mm_s, std::hypot(v.x, v.y));
    if (scale < 1.0) return GaitTravel{};
    return GaitTravel{.right = dot(v, sample.heading_right) / scale,
                      .forward = dot(v, sample.heading_forward) / scale};
}

/// \brief Where `foot` lands, in the heading frame, as `(right, forward)` in `FootStep`.
/// \pre as `gaitCadence`; `|travel| <= 1`.
/// \detail With `A = gaitHalfSweep(suit, speed) / sqrt(1 + 3 * travel.right^2)`, `sr = A *
///   travel.right`, `sf = A * travel.forward` and `side` +1 for the right foot, -1 for the left:
///   `(sr + side * |sr|, sf)`; `lift` and `pitch` zero. Inside the disc of `legSweepRadius(suit)`
///   and on the foot's own side (`side * right >= 0`) for every `speed` and `travel`. Pure.
[[nodiscard]] inline FootStep gaitLanding(GaitFoot foot, GaitTravel travel, suit::SuitType suit,
                                          Speed speed);

namespace detail {

/// \brief +1 for the right foot, -1 for the left.
[[nodiscard]] constexpr double gaitSide(GaitFoot foot) {
    return foot == GaitFoot::k_right ? 1.0 : -1.0;
}

/// \brief `value` wrapped into [0, 1).
[[nodiscard]] inline double gaitFrac(double value) {
    double const wrapped = value - std::floor(value);
    return wrapped < 1.0 ? wrapped : 0.0;
}

/// \brief `foot`'s cycle position at the right foot's cycle position `phase`.
[[nodiscard]] inline double gaitFootCycle(GaitFoot foot, double phase) {
    return foot == GaitFoot::k_right ? phase : gaitFrac(phase + 0.5);
}

/// \brief A sweep along a travel, mm: the half sweep `half` after the side factor, its components
///   `sr` and `sf`.
struct GaitSweep {
    double half = 0.0;
    double sr = 0.0;
    double sf = 0.0;
};

/// \brief The sweep of `suit` at `speed` along `travel`.
[[nodiscard]] inline GaitSweep gaitSweep(suit::SuitType suit, Speed speed, GaitTravel travel) {
    double const half = gaitHalfSweep(suit, speed).numerical_value_in(mm) /
                        std::sqrt(1.0 + 3.0 * travel.right * travel.right);
    return GaitSweep{.half = half, .sr = half * travel.right, .sf = half * travel.forward};
}

/// \brief The heel lead at the end of a stance along `travel`: `Q = min(P, k_gait_pitch_rate *
///   k_gait_heel_rate_share * T / 2) * m`, `T = gaitStanceShare(...) / gaitCadence(...)` the
///   stance's time, `P = gaitToeOff(speed)`, `m = gaitLookShare(view_elevation)`. A stance's last
///   half reaches it within the pitch rate.
/// \pre `speed > 0`.
[[nodiscard]] inline double gaitHeelLead(suit::SuitType suit, Speed speed, GaitTravel travel,
                                         double view_elevation) {
    double const stance_s = gaitStanceShare(suit, speed, travel) / gaitCadence(suit, speed);
    return std::min(gaitToeOff(speed),
                    k_gait_pitch_rate * k_gait_heel_rate_share * stance_s / 2.0) *
           gaitLookShare(view_elevation);
}

/// \brief The pitch a swing at share `p` asks for: `max(P * sin(pi p)^2 * m, lead * (1 - p)^2)`, `P
///   = gaitToeOff(speed)`, `m = gaitLookShare(view_elevation)`. Starts at `lead`, the stance's last
///   pitch, and ends at 0; never above `P` for `lead <= P`.
[[nodiscard]] inline double gaitSwingPitch(Speed speed, double p, double lead,
                                           double view_elevation) {
    double const bend = std::sin(std::numbers::pi * p);
    return std::max(gaitToeOff(speed) * bend * bend * gaitLookShare(view_elevation),
                    lead * (1.0 - p) * (1.0 - p));
}

/// \brief A swinging foot at share `p` with the pitch `pitch`, from `(from_right, from_forward)` to
///   `landing`, with a peak height `peak`.
[[nodiscard]] inline FootStep gaitSwingFoot(suit::SuitType suit, double p, double pitch,
                                            Length from_right, Length from_forward,
                                            FootStep const& landing, Length peak) {
    double const eased = p * p * (3.0 - 2.0 * p);
    return FootStep{.right = from_right + (landing.right - from_right) * eased,
                    .forward = from_forward + (landing.forward - from_forward) * eased,
                    .lift = peak * std::sin(std::numbers::pi * std::pow(p, 0.7)) +
                            restLegLength(suit) * k_gait_toe_leg_share * std::sin(pitch),
                    .pitch = pitch};
}

/// \brief `(right, forward)` (mm) kept in the disc of radius `radius` and on `side`'s side, with
///   whether the disc and the side acted.
struct GaitConfined {
    double right = 0.0;
    double forward = 0.0;
    bool at_edge = false;
    bool at_side = false;
};

/// \brief Projects `(right, forward)` into the disc of radius `radius`, then clamps `side * right
///   >= 0`.
[[nodiscard]] inline GaitConfined gaitConfine(double right, double forward, double radius,
                                              double side) {
    GaitConfined confined{.right = right, .forward = forward};
    double const reach = std::hypot(right, forward);
    if (reach > radius) {
        confined.right *= radius / reach;
        confined.forward *= radius / reach;
        confined.at_edge = true;
    }
    if (side * confined.right < 0.0) {
        confined.right = 0.0;
        confined.at_side = true;
    }
    return confined;
}

/// \brief Sets `state.phase` so `foot` is `advance` cycles past the start of its stance.
inline void gaitRebase(GaitState& state, GaitFoot foot, double advance) {
    state.phase = gaitFrac((foot == GaitFoot::k_right ? 0.0 : 0.5) + advance);
}

/// \brief A swing's peak height as a share of `gaitSwingLift`, for a swing of `total_ns`.
[[nodiscard]] inline double gaitPeakShare(double total_ns) {
    return std::min(total_ns / static_cast<double>(k_gait_plant_flight_ns), 1.0);
}

/// \brief Leaves the swinging foot `which` at most `k_gait_plant_flight_ns` of swing, its share
///   kept, and sets `state.phase` so that foot's cycle ends when the swing does.
inline void gaitEndFlight(GaitState& state, GaitFoot which, double cadence) {
    FootGait& foot = state.feet[toUnderlying(which)];
    double const flight_ns = static_cast<double>(k_gait_plant_flight_ns);
    double left_ns = foot.swing_total_ns - foot.swing_elapsed_ns;
    if (left_ns > flight_ns) {
        double const share = foot.swing_elapsed_ns / foot.swing_total_ns;
        foot.swing_total_ns = flight_ns / (1.0 - share);
        foot.swing_elapsed_ns = share * foot.swing_total_ns;
        left_ns = flight_ns;
    }
    gaitRebase(state, which, -cadence * left_ns * 1e-9);
}

/// \brief Lifts `which` from `(right, forward)` (mm) at the cadence `cadence`, already `rest_ns`
///   into its swing, and clears its `held`.
/// \detail A held foot leaving arms `plant_flight`. While that is set and the other foot swings,
///   this lift cuts that swing short and anchors the phase on it (`gaitEndFlight`) and clears it;
///   the lifting foot's own swing is read off the anchored phase, so it lands half a cycle after
///   the other foot.
inline void gaitLift(GaitState& state, GaitFoot which, double right, double forward, double cadence,
                     double rest_ns) {
    std::size_t const index = toUnderlying(which);
    FootGait& foot = state.feet[index];
    if (foot.held) state.plant_flight = true;
    if (state.plant_flight && !state.feet[1 - index].planted) {
        gaitEndFlight(state, which == GaitFoot::k_right ? GaitFoot::k_left : GaitFoot::k_right,
                      cadence);
        state.plant_flight = false;
    }
    double const u = gaitFrac(gaitFootCycle(which, state.phase) - cadence * rest_ns * 1e-9);
    foot.planted = false;
    foot.held = false;
    foot.right = right * mm;
    foot.forward = forward * mm;
    foot.lift_off_right = foot.right;
    foot.lift_off_forward = foot.forward;
    foot.swing_elapsed_ns = rest_ns;
    foot.swing_total_ns =
        std::max((1.0 - u) / cadence * 1e9, static_cast<double>(k_gait_min_swing_ns));
    foot.swing_cadence = cadence;
    foot.swing_peak_share = gaitPeakShare(foot.swing_total_ns);
}

/// \brief The plant's rules: chooses the outer foot of the lagged travel, and holds it or lands it.
/// \pre `|lagged| > 0`.
inline void gaitPlant(GaitState& state, suit::SuitType suit, GaitSample const& sample) {
    Speed const speed = state.speed_mm_s * mm / s;
    double const lagged = std::hypot(state.velocity_mm_s.x, state.velocity_mm_s.y);
    Vec3<double> const v{state.velocity_mm_s.x, state.velocity_mm_s.y, 0.0};
    GaitTravel const old_travel{.right = dot(v, sample.heading_right) / lagged,
                                .forward = dot(v, sample.heading_forward) / lagged};
    FootGait const& left = state.feet[0];
    FootGait const& right = state.feet[1];
    auto const along = [&](FootGait const& foot) {
        return foot.right.numerical_value_in(mm) * old_travel.right +
               foot.forward.numerical_value_in(mm) * old_travel.forward;
    };
    GaitFoot outer = old_travel.right > 0.0 ? GaitFoot::k_right : GaitFoot::k_left;
    if (std::abs(old_travel.right) < 0.5) {
        if (left.planted && right.planted) {
            outer = along(right) >= along(left) ? GaitFoot::k_right : GaitFoot::k_left;
        } else if (left.planted != right.planted) {
            outer = right.planted ? GaitFoot::k_right : GaitFoot::k_left;
        } else {
            outer = right.swing_total_ns - right.swing_elapsed_ns <=
                            left.swing_total_ns - left.swing_elapsed_ns
                        ? GaitFoot::k_right
                        : GaitFoot::k_left;
        }
    }
    std::size_t const index = toUnderlying(outer);
    FootGait& foot = state.feet[index];
    state.feet[1 - index].held = false;
    state.plant_active = false;
    state.plant_foot = outer;
    GaitSweep const sweep = gaitSweep(suit, speed, old_travel);
    double const mid = gaitSide(outer) * std::abs(sweep.sr);
    double const place = ((foot.right.numerical_value_in(mm) - mid) * old_travel.right +
                          foot.forward.numerical_value_in(mm) * old_travel.forward) /
                         sweep.half;
    if (foot.planted && place >= k_gait_plant_hold_w && place <= k_gait_plant_hold_w_max) {
        foot.held = true;
        gaitRebase(state, outer, 0.0);
        return;
    }
    FootStep const landing = gaitLanding(outer, old_travel, suit, speed);
    state.plant_active = true;
    state.plant_landing_right = landing.right * k_gait_plant_land_share;
    state.plant_landing_forward = landing.forward * k_gait_plant_land_share;
    double const land_ns = static_cast<double>(k_gait_plant_land_ns);
    if (foot.planted) {
        foot.planted = false;
        foot.lift_off_right = foot.right;
        foot.lift_off_forward = foot.forward;
        foot.swing_elapsed_ns = 0.0;
        foot.swing_total_ns = land_ns;
        foot.swing_peak_share = gaitPeakShare(land_ns);
    } else {
        double const left_ns = foot.swing_total_ns - foot.swing_elapsed_ns;
        if (left_ns > land_ns) {
            double const share = foot.swing_elapsed_ns / foot.swing_total_ns;
            foot.swing_total_ns = land_ns / (1.0 - share);
            foot.swing_elapsed_ns = share * foot.swing_total_ns;
        }
    }
}

/// \brief What one sub-step of the feet reads: the true velocity in the heading frame `(vr, vf)`
///   mm/s, the sub-step `dt_ns`, the lagged speed's cadence, the current travel and the reach.
struct GaitFootStepInput {
    suit::SuitType suit = suit::SuitType::k_medium;
    GaitTravel travel{};
    Speed speed{};
    double vr = 0.0;
    double vf = 0.0;
    double dt_ns = 0.0;
    double cadence = 0.0;
    double radius = 0.0;
    double view_elevation = 0.0;
};

/// \brief One sub-step of the planted foot `which`.
/// \detail A foot that passes the end of its sweep inside the sub-step lifts at the crossing, the
///   rest of the sub-step already in its swing, so neither lift-off nor swing depend on the
///   sub-step size.
inline void gaitStepPlanted(GaitState& state, GaitFoot which, GaitFootStepInput const& in) {
    FootGait& foot = state.feet[toUnderlying(which)];
    double const side = gaitSide(which);
    double const u = gaitFootCycle(which, state.phase);
    GaitSweep const sweep = gaitSweep(in.suit, in.speed, in.travel);
    double const old_right = foot.right.numerical_value_in(mm);
    double const old_forward = foot.forward.numerical_value_in(mm);
    double const dt_s = in.dt_ns * 1e-9;
    double const next_right = old_right - in.vr * dt_s;
    double const next_forward = old_forward - in.vf * dt_s;
    double const mid = side * std::abs(sweep.sr);
    double const span = sweep.sr * sweep.sr + sweep.sf * sweep.sf;
    if (!foot.held && span > 0.0) {
        double const before = (old_right - mid) * sweep.sr + old_forward * sweep.sf + span;
        double const after = (next_right - mid) * sweep.sr + next_forward * sweep.sf + span;
        if (after <= 0.0) {
            double const share = before > 0.0 ? before / (before - after) : 0.0;
            GaitConfined const at =
                gaitConfine(old_right + (next_right - old_right) * share,
                            old_forward + (next_forward - old_forward) * share, in.radius, side);
            double const rest_ns = (1.0 - share) * in.dt_ns;
            gaitLift(state, which, at.right, at.forward, in.cadence, rest_ns);
            return;
        }
    }
    GaitConfined const at = gaitConfine(next_right, next_forward, in.radius, side);
    bool const outward = at.at_edge && at.right * -in.vr + at.forward * -in.vf > 0.0;
    bool const crossing =
        at.at_side && std::abs(in.vr) >= k_walk_min_speed.numerical_value_in(mm / s);
    if (outward || crossing || (!foot.held && u >= k_gait_stance_share_max)) {
        gaitLift(state, which, at.right, at.forward, in.cadence, 0.0);
        return;
    }
    foot.right = at.right * mm;
    foot.forward = at.forward * mm;
}

/// \brief One sub-step of the swinging foot `which`.
/// \detail A normal swing's clock runs on the cycle: the current cadence rescales its time, the
///   swing's share kept, down to `k_gait_min_swing_ns`, so it ends at the end of the foot's cycle
///   whether the cadence rose or fell. The plant's foot runs on real time. The foot moves toward
///   the swing's point at no more than `k_gait_swing_rate_mm_s` and lands where that leaves it; a
///   landing inside the sub-step spends the rest of it planted, and sets the phase: the foot's
///   cycle starts there.
inline void gaitStepSwinging(GaitState& state, GaitFoot which, GaitFootStepInput const& in) {
    FootGait& foot = state.feet[toUnderlying(which)];
    bool const planting = state.plant_active && state.plant_foot == which;
    if (!planting && foot.swing_cadence != in.cadence) {
        double const share = foot.swing_elapsed_ns / foot.swing_total_ns;
        foot.swing_total_ns = std::max(foot.swing_total_ns * foot.swing_cadence / in.cadence,
                                       static_cast<double>(k_gait_min_swing_ns));
        foot.swing_elapsed_ns = share * foot.swing_total_ns;
        foot.swing_cadence = in.cadence;
    }
    foot.swing_elapsed_ns += in.dt_ns;
    FootStep const landing = gaitLanding(which, in.travel, in.suit, in.speed);
    double const land_right =
        (planting ? state.plant_landing_right : landing.right).numerical_value_in(mm);
    double const land_forward =
        (planting ? state.plant_landing_forward : landing.forward).numerical_value_in(mm);
    double const p = std::min(foot.swing_elapsed_ns / foot.swing_total_ns, 1.0);
    double const eased = p * p * (3.0 - 2.0 * p);
    double const from_right = foot.lift_off_right.numerical_value_in(mm);
    double const from_forward = foot.lift_off_forward.numerical_value_in(mm);
    double const now_right = foot.right.numerical_value_in(mm);
    double const now_forward = foot.forward.numerical_value_in(mm);
    double const to_right = from_right + (land_right - from_right) * eased - now_right;
    double const to_forward = from_forward + (land_forward - from_forward) * eased - now_forward;
    double const gap = std::hypot(to_right, to_forward);
    double const limit = k_gait_swing_rate_mm_s * in.dt_ns * 1e-9;
    double const move = gap > limit ? limit / gap : 1.0;
    double const side = gaitSide(which);
    double const rest_s = std::max(foot.swing_elapsed_ns - foot.swing_total_ns, 0.0) * 1e-9;
    bool const lands = foot.swing_elapsed_ns >= foot.swing_total_ns;
    GaitConfined const at =
        gaitConfine(now_right + to_right * move - in.vr * rest_s,
                    now_forward + to_forward * move - in.vf * rest_s, in.radius, side);
    foot.right = at.right * mm;
    foot.forward = at.forward * mm;
    if (!lands) return;
    foot.planted = true;
    foot.swing_elapsed_ns = 0.0;
    foot.swing_total_ns = 0.0;
    if (planting) {
        foot.held = true;
        state.plant_active = false;
    }
    gaitRebase(state, which, in.cadence * rest_s);
}

/// \brief The pitch `which` asks for now: for a planted foot, with `w = dot(offset - mid, t) / A`
///   clamped to [-1, 0], which passes through 0 with the travel `t`: `P * w^2 * m` when held (the
///   foot pushes off behind the body), else `gaitHeelLead(...) * -w`; for a swinging foot
///   `gaitSwingPitch`.
[[nodiscard]] inline double gaitTargetPitch(GaitState const& state, GaitFoot which,
                                            GaitFootStepInput const& in) {
    FootGait const& foot = state.feet[toUnderlying(which)];
    double const lead = gaitHeelLead(in.suit, in.speed, in.travel, in.view_elevation);
    if (!foot.planted) {
        return gaitSwingPitch(in.speed, foot.swing_elapsed_ns / foot.swing_total_ns, lead,
                              in.view_elevation);
    }
    GaitSweep const sweep = gaitSweep(in.suit, in.speed, in.travel);
    if (sweep.half <= 0.0) return 0.0;
    double const mid = gaitSide(which) * std::abs(sweep.sr);
    double const w = std::clamp(((foot.right.numerical_value_in(mm) - mid) * in.travel.right +
                                 foot.forward.numerical_value_in(mm) * in.travel.forward) /
                                    sweep.half,
                                -1.0, 0.0);
    if (!foot.held) return lead * -w;
    return gaitToeOff(in.speed) * w * w * gaitLookShare(in.view_elevation);
}

/// \brief One sub-step of `dt_ns` of `advanceGait`.
inline void gaitSubStep(GaitState& state, suit::SuitType suit, GaitSample const& sample,
                        double dt_ns) {
    Vec3<double> const v{sample.velocity_mm_s.x, sample.velocity_mm_s.y, 0.0};
    double const true_speed = std::hypot(v.x, v.y);
    double const velocity_share = -std::expm1(-dt_ns / static_cast<double>(k_gait_velocity_lag_ns));
    double const speed_share = -std::expm1(-dt_ns / static_cast<double>(k_gait_speed_lag_ns));
    state.velocity_mm_s = state.velocity_mm_s + (v - state.velocity_mm_s) * velocity_share;
    state.speed_mm_s += (true_speed - state.speed_mm_s) * speed_share;
    if (!sample.on_foot || state.speed_mm_s <= k_walk_min_speed.numerical_value_in(mm / s)) {
        state.plant_armed = true;
        return;
    }
    double const lagged_squared = dot(state.velocity_mm_s, state.velocity_mm_s);
    bool const slowed = dot(v, state.velocity_mm_s) < k_gait_plant_ratio * lagged_squared;
    double const plant_min = k_gait_plant_min_speed.numerical_value_in(mm / s);
    if (!slowed) {
        state.plant_armed = true;
    } else if (state.plant_armed && lagged_squared >= plant_min * plant_min) {
        state.plant_armed = false;
        gaitPlant(state, suit, sample);
    }
    Speed const speed = state.speed_mm_s * mm / s;
    double const cadence = gaitCadence(suit, speed);
    state.phase = gaitFrac(state.phase + cadence * dt_ns * 1e-9);
    GaitFootStepInput const in{.suit = suit,
                               .travel = gaitTravel(state, sample),
                               .speed = speed,
                               .vr = dot(v, sample.heading_right),
                               .vf = dot(v, sample.heading_forward),
                               .dt_ns = dt_ns,
                               .cadence = cadence,
                               .radius = legSweepRadius(suit).numerical_value_in(mm),
                               .view_elevation = sample.view_elevation};
    for (GaitFoot const foot : {GaitFoot::k_left, GaitFoot::k_right}) {
        if (state.feet[toUnderlying(foot)].planted) {
            gaitStepPlanted(state, foot, in);
        } else {
            gaitStepSwinging(state, foot, in);
        }
    }
    double const pitch_step = k_gait_pitch_rate * dt_ns * 1e-9;
    for (GaitFoot const which : {GaitFoot::k_left, GaitFoot::k_right}) {
        FootGait& foot = state.feet[toUnderlying(which)];
        foot.pitch +=
            std::clamp(gaitTargetPitch(state, which, in) - foot.pitch, -pitch_step, pitch_step);
    }
}

}  // namespace detail

inline FootStep gaitLanding(GaitFoot foot, GaitTravel travel, suit::SuitType suit, Speed speed) {
    detail::GaitSweep const sweep = detail::gaitSweep(suit, speed, travel);
    return FootStep{.right = (sweep.sr + detail::gaitSide(foot) * std::abs(sweep.sr)) * mm,
                    .forward = sweep.sf * mm};
}

/// \brief `foot`'s step in the steady gait at the right foot's cycle position `phase`.
/// \pre as `gaitLanding`; `speed > 0`; `0 <= phase < 1`.
/// \detail `u` the foot's cycle position (`phase` for the right, `frac(phase + 1/2)` for the
///   left), `b = gaitStanceShare(suit, speed, travel)`, `A`, `sr`, `sf`, `side` as `gaitLanding`.
///   Stance (`u < b`): `w = 1 - 2 u / b`, `right = sr * w + side * |sr|`, `forward = sf * w`,
///   `pitch = Q * max(0, -w)`, `Q = gaitHeelLead`, `lift = toe * sin(pitch)`. Swing (`u >= b`): `p
///   = (u - b) / (1 - b)`, `h = p^2 (3 - 2p)`,
///   `(right, forward)` from `(-sr + side |sr|, -sf)` to the landing by `h`, `pitch =
///   gaitSwingPitch(speed, p, Q, view_elevation)`, so stance and swing meet at `Q`, `lift =
///   gaitSwingLift(suit, speed, A, view_elevation) * sin(pi * p^0.7) + toe * sin(pitch)`. `P =
///   gaitToeOff(speed)`, `toe = restLegLength(suit) * k_gait_toe_leg_share`. Continuous in `phase`,
///   also across the wrap from just below 1 to 0. The pitch never changes faster than
///   `k_gait_pitch_rate`. During stance the foot moves back at `2 A / (b / gaitCadence(suit,
///   speed))`, which is `speed` for a unit travel below the stance cap: the steady foot does not
///   slide on the ground. The two feet are half a cycle apart. `lift >= 0`, and in stance it only
///   clears the raised heel. The right foot's `right` is never negative, the left's never positive:
///   the legs do not cross. Pure.
[[nodiscard]] inline FootStep steadyFootStep(suit::SuitType suit, GaitFoot foot, GaitTravel travel,
                                             Speed speed, double phase, double view_elevation) {
    double const u = detail::gaitFootCycle(foot, phase);
    double const stance = gaitStanceShare(suit, speed, travel);
    double const lead = detail::gaitHeelLead(suit, speed, travel, view_elevation);
    detail::GaitSweep const sweep = detail::gaitSweep(suit, speed, travel);
    double const offset = detail::gaitSide(foot) * std::abs(sweep.sr);
    if (u < stance) {
        double const w = 1.0 - 2.0 * u / stance;
        double const pitch = lead * std::max(0.0, -w);
        return FootStep{.right = (sweep.sr * w + offset) * mm,
                        .forward = (sweep.sf * w) * mm,
                        .lift = restLegLength(suit) * k_gait_toe_leg_share * std::sin(pitch),
                        .pitch = pitch};
    }
    double const p = (u - stance) / (1.0 - stance);
    return detail::gaitSwingFoot(suit, p, detail::gaitSwingPitch(speed, p, lead, view_elevation),
                                 (offset - sweep.sr) * mm, -sweep.sf * mm,
                                 gaitLanding(foot, travel, suit, speed),
                                 gaitSwingLift(suit, speed, sweep.half * mm, view_elevation));
}

/// \brief The gait memory of `suit` already running as `sample` calls for, at `phase`.
/// \pre as `advanceGait`; `0 <= phase < 1`.
/// \detail `velocity_mm_s` the sample's horizontal velocity, `speed_mm_s` its magnitude, the feet
///   planted or swinging as `steadyFootStep` has them at `phase`, so `gaitFootStep` of the result
///   equals `steadyFootStep` (1e-6 mm). With a zero velocity or `!sample.on_foot`: zero velocity
///   and speed, both feet planted at rest. `plant_armed` true, nothing held. Pure.
[[nodiscard]] inline GaitState settledGait(suit::SuitType suit, GaitSample const& sample,
                                           double phase) {
    GaitState state;
    state.phase = phase;
    double const speed_mm_s = std::hypot(sample.velocity_mm_s.x, sample.velocity_mm_s.y);
    if (!sample.on_foot || speed_mm_s <= 0.0) return state;
    state.velocity_mm_s = {sample.velocity_mm_s.x, sample.velocity_mm_s.y, 0.0};
    state.speed_mm_s = speed_mm_s;
    GaitTravel const travel = gaitTravel(state, sample);
    Speed const speed = speed_mm_s * mm / s;
    double const stance = gaitStanceShare(suit, speed, travel);
    double const cadence = gaitCadence(suit, speed);
    double const lead = detail::gaitHeelLead(suit, speed, travel, sample.view_elevation);
    detail::GaitSweep const sweep = detail::gaitSweep(suit, speed, travel);
    for (GaitFoot const which : {GaitFoot::k_left, GaitFoot::k_right}) {
        FootGait& foot = state.feet[toUnderlying(which)];
        double const u = detail::gaitFootCycle(which, phase);
        double const offset = detail::gaitSide(which) * std::abs(sweep.sr);
        if (u < stance) {
            double const w = 1.0 - 2.0 * u / stance;
            foot.right = (sweep.sr * w + offset) * mm;
            foot.forward = (sweep.sf * w) * mm;
            foot.pitch = lead * std::max(0.0, -w);
            continue;
        }
        double const p = (u - stance) / (1.0 - stance);
        double const eased = p * p * (3.0 - 2.0 * p);
        FootStep const landing = gaitLanding(which, travel, suit, speed);
        foot.planted = false;
        foot.lift_off_right = (offset - sweep.sr) * mm;
        foot.lift_off_forward = -sweep.sf * mm;
        foot.right = foot.lift_off_right + (landing.right - foot.lift_off_right) * eased;
        foot.forward = foot.lift_off_forward + (landing.forward - foot.lift_off_forward) * eased;
        foot.swing_total_ns = (1.0 - stance) / cadence * 1e9;
        foot.swing_elapsed_ns = (u - stance) / cadence * 1e9;
        foot.swing_cadence = cadence;
        foot.pitch = detail::gaitSwingPitch(speed, p, lead, sample.view_elevation);
    }
    return state;
}

/// \brief `state` advanced by `elapsed_ns` of presentation time under `sample`.
/// \pre `suit` valid; `sample`'s headings unit; every field finite.
/// \detail `elapsed_ns <= 0` returns `state`. Otherwise sub-steps of at most `k_gait_step_ns`, the
///   sample constant across them. In each: the two lags; then, unless the gate below holds, the
///   plant, the phase at `gaitCadence` of the lagged speed, and the feet.
///   Gate: with `!sample.on_foot` or the lagged speed at or below `k_walk_min_speed`, phase and
///   feet do not change.
///   Feet: a planted foot's offset moves against the true velocity in the heading frame; that is
///   exactly `-(dot(v, right), dot(v, forward)) * elapsed` while nothing below acts on it, so it
///   does not slide on the ground. It lifts past its sweep's end, at the edge of its reach moving
///   outward, when it would cross to the other side, or at `k_gait_stance_share_max` of its cycle;
///   a held foot only by reach or by crossing. A planted foot at its side's limit lifts only when
///   the sideways speed is at least `k_walk_min_speed`; slower, it stays down, clamped to the
///   limit. A swing's clock follows the cadence, not below `k_gait_min_swing_ns`; a plant's landing
///   runs on real time. A swing shorter than `k_gait_plant_flight_ns` has its peak scaled by that
///   ratio, set at lift-off. A swing cut short later, by a plant or by the flight rule, keeps the
///   peak it lifted with.
///   Timing: the feet own the timing: every landing sets phase so that foot's cycle position is 0,
///   plus the rest of the sub-step at the cadence.
///   Plant: when `|lagged| >= k_gait_plant_min_speed` and `dot(v, lagged) < k_gait_plant_ratio *
///   |lagged|^2`, once per such episode, the foot on the old travel side (for a mostly fore-aft
///   travel: the planted foot furthest along it, else the swinging foot closest to landing)
///   stays down if it is planted with its sweep position `w` from `k_gait_plant_hold_w` to
///   `k_gait_plant_hold_w_max` (1 at the landing, -1 at lift-off), and is otherwise on the ground
///   within `k_gait_plant_land_ns`, at `k_gait_plant_land_share` of its landing for the old travel.
///   It is then held. A hold sets phase as a landing does, with no rest.
///   After a plant, the first lift-off at or after the plant's foot leaving that finds the other
///   foot swinging leaves that foot at most `k_gait_plant_flight_ns` of swing at that lift-off, its
///   share kept, and phase follows it; a falling cadence can stretch what remains. From a settled
///   run reversing at `k_run_accel`, a foot is therefore down within `k_gait_plant_flight_ns` plus
///   two frames of the plant's foot leaving.
///   Invariants, every call, both feet, every suit and sample, of `gaitFootStep`:
///   `|(right, forward)| <= legSweepRadius(suit)`; `side * right >= 0`; `lift >= 0`; `0 <= pitch
///   <= gaitToeOff(speed)`; `0 <= phase < 1`.
///   Steady: from a `settledGait` state of that sample, landings alternate and are `1 / (2 *
///   gaitCadence)` apart within 10 %. From a `settledGait` state within 45 degrees of the sample's
///   direction and at 0.7 to 1 of its speed, at any phase, a steady sample tracks `steadyFootStep`
///   within 5 mm after three cycles. From a `settledGait` state of that sample the pitch stays
///   within 0.1 rad of `steadyFootStep`'s.
///   On a speed falling by at most `k_run_top_speed` per 1.5 s, consecutive landings are half a
///   cycle apart, within 10 %, at the mean of the cadences at the two landings.
///   From rest (`GaitState{}`) on a `k_run_accel` ramp to `k_run_top_speed`, in every travel
///   direction, the feet land in step, half a cycle apart, by 700 ms after the ramp starts.
///   Split independence: on a steady sample, the phase of a call and of many short calls over the
///   same time agree within 0.01 cycles.
///   Bounds: every sub-step of `dt` changes the pitch `gaitFootStep` reads by at most
///   `k_gait_pitch_rate * dt`, whatever happens to the foot (plant, lift-off, landing, the sign
///   flip of the travel), and so the part of `lift` it causes, `toe * sin(pitch)`, by at most `toe
///   * k_gait_pitch_rate * dt`; a swinging foot's `(right, forward)` moves by at most
///   `k_gait_swing_rate_mm_s * dt` (so a plant or a change of plant under a running swing does not
///   jump), and a landing leaves it there (plus the body's own travel for the rest of that
///   sub-step), so a plant's foot may land short of its point; a swing's own lift is 0 at both its
///   ends. A held foot's pitch rises from 0 as the body moves away from it, through the flip of the
///   travel.
///   Reversal: from a settled run reversing at `k_run_accel`, at 60 frames per second or more, the
///   plant's foot is planted at the zero crossing of the velocity and still 30 ms later, strictly
///   on its own side of its rest place, and through that reversal no swinging foot moves slower
///   than `k_walk_min_speed` for longer than `k_gait_plant_flight_ns`. On an unsettled strafe the
///   foot can land up to one frame after the crossing. Pure, deterministic.
[[nodiscard]] inline GaitState advanceGait(GaitState const& state, suit::SuitType suit,
                                           GaitSample const& sample, std::int64_t elapsed_ns) {
    if (elapsed_ns <= 0) return state;
    GaitState next = state;
    std::int64_t const steps = (elapsed_ns + k_gait_step_ns - 1) / k_gait_step_ns;
    double const dt_ns = static_cast<double>(elapsed_ns) / static_cast<double>(steps);
    for (std::int64_t step = 0; step < steps; ++step)
        detail::gaitSubStep(next, suit, sample, dt_ns);
    return next;
}

/// \brief `foot`'s step in `state` for `sample`.
/// \pre as `advanceGait`.
/// \detail `(right, forward)` the stored offset, `pitch` the stored pitch capped at `gaitToeOff` of
///   the lagged speed (the cap falls slower than `k_gait_pitch_rate`, so the read pitch keeps that
///   bound). Planted: `lift = toe * sin(pitch)`. Swinging: as `steadyFootStep`'s swing, `p` the
///   swing time share, its peak scaled by the ratio set at lift-off (`advanceGait`). Pure.
[[nodiscard]] inline FootStep gaitFootStep(GaitState const& state, GaitFoot foot,
                                           suit::SuitType suit, GaitSample const& sample) {
    FootGait const& gait = state.feet[toUnderlying(foot)];
    GaitTravel const travel = gaitTravel(state, sample);
    Speed const speed = state.speed_mm_s * mm / s;
    detail::GaitSweep const sweep = detail::gaitSweep(suit, speed, travel);
    double const pitch = std::min(gait.pitch, gaitToeOff(speed));
    if (gait.planted) {
        return FootStep{.right = gait.right,
                        .forward = gait.forward,
                        .lift = restLegLength(suit) * k_gait_toe_leg_share * std::sin(pitch),
                        .pitch = pitch};
    }
    double const p = std::clamp(gait.swing_elapsed_ns / gait.swing_total_ns, 0.0, 1.0);
    return detail::gaitSwingFoot(
        suit, p, pitch, gait.right, gait.forward,
        FootStep{.right = gait.right, .forward = gait.forward},
        gaitSwingLift(suit, speed, sweep.half * mm, sample.view_elevation) * gait.swing_peak_share);
}

/// \brief `step` with `right`, `forward`, `lift` and `pitch` each multiplied by `share`.
/// \pre `0 <= share <= 1`. Pure.
[[nodiscard]] constexpr FootStep scaledFootStep(FootStep const& step, double share) {
    return FootStep{.right = step.right * share,
                    .forward = step.forward * share,
                    .lift = step.lift * share,
                    .pitch = step.pitch * share};
}

}  // namespace unbound
