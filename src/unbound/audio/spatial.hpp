/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>

#include "src/unbound/audio/sound_types.hpp"

namespace unbound {

/// \brief A placed sound: distance attenuation `gain` in [0,1] and stereo `pan` in [-1 (hard
///   left), +1 (hard right)]. The pure output of spatialize().
struct Spatialization {
    double gain = 1.0;
    double pan = 0.0;
};

/// \brief Per-channel linear gains a voice is rendered with. Default {1,1} is centred and
///   unattenuated -- a "you" sound.
struct StereoGain {
    float left = 1.0F;
    float right = 1.0F;
};

/// \brief Full-gain radius of the default distance curve, mm.
inline constexpr double k_sound_near_mm = 3'000.0;
/// \brief Full-gain radius of an explosion's distance curve, mm.
inline constexpr double k_explosion_near_mm = 10'000.0;
/// \brief Distance, mm, from which a source pans by its full bearing; nearer sources pan by
///   distance / k_pan_full_mm of it.
inline constexpr double k_pan_full_mm = 3'000.0;
/// \brief The largest pan of the listener's own jet loop.
inline constexpr double k_own_jet_pan_max = 0.5;

/// \brief Distance attenuation + stereo pan of `source` heard from `listener` (reads its
///   position and facing_yaw only).
/// \detail Gain is an inverse-distance curve with a near-clamp (1 within `near_mm`, near_mm / d
///   beyond) times a linear taper to exactly 0 at 150 m over its last 40 m (nothing pops at the
///   cutoff); 0 at and beyond 150 m whatever `near_mm`. Pan is the horizontal bearing (the unit
///   vector of the source direction projected onto the listener's horizontal plane) dotted with
///   the listener's right vector (+1 right, -1 left, 0 straight ahead/behind/above), multiplied
///   by min(1, distance / k_pan_full_mm) with the 3D distance (a source 1 m right and 1 m up pans
///   1414 / 3000): a source at the listener pans 0, one
///   at k_pan_full_mm or farther by its full bearing; `near_mm` does not change the pan. Pure and
///   total (a source coincident with the listener gives gain 1, pan 0). Gain is non-decreasing in
///   `near_mm` at every distance.
/// \pre near_mm > 0.
/// \todo ISSUE 26-07-09-03 Sound design follow-ups: samples and occlusion
[[nodiscard]] Spatialization spatialize(ListenerPose const& listener, SoundVec3 const& source,
                                        double near_mm = k_sound_near_mm);

/// \brief The pan of the listener's own jet loop: the exhaust (-thrust_dir) projected onto the
///   listener's right vector (sin facing_yaw, -cos facing_yaw), times k_own_jet_pan_max,
///   clamped to [-k_own_jet_pan_max, k_own_jet_pan_max].
/// \detail Thrust to the listener's left (exhaust right) pans right (> 0); thrust straight up,
///   forward, back or zero pans 0; the horizontal part is not renormalised, so a thrust tilted
///   up pans by its horizontal share. Reads listener.facing_yaw only. Pure.
[[nodiscard]] double ownJetPan(ListenerPose const& listener, SoundVec3 const& thrust_dir);

/// \brief The full-gain radius a one-shot of `kind` is placed with: k_explosion_near_mm for
///   k_explosion, k_sound_near_mm for every other kind. Pure.
[[nodiscard]] double nearRadiusMm(SoundKind kind);

/// \brief Equal-power pan law: maps a Spatialization to per-channel gains so total power is
///   constant across the pan sweep (centre = 0.707 * gain each, hard sides = one channel silent).
///   Pure; `placement.pan` outside [-1, 1] is clamped.
[[nodiscard]] StereoGain stereoGainFrom(Spatialization placement);

/// \brief The speed of sound the Doppler factor uses, mm/s.
inline constexpr double k_speed_of_sound_mm_s = 343'000.0;
/// \brief How much the Doppler factor exaggerates both velocities (tuning).
inline constexpr double k_doppler_exaggeration = 1.5;
/// \brief The lowest Doppler factor (one octave down).
inline constexpr double k_doppler_min = 0.5;
/// \brief The highest Doppler factor (one octave up).
inline constexpr double k_doppler_max = 2.0;

/// \brief The Doppler pitch factor of a source heard by `listener`.
/// \detail u = unit vector from `source_position` to `listener.position`; s = source_velocity . u,
///   l = -listener.velocity . u, both multiplied by k_doppler_exaggeration; result
///   (c + l) / (c - s) with c = k_speed_of_sound_mm_s, clamped to [k_doppler_min, k_doppler_max];
///   a denominator <= 0 gives k_doppler_max; a source within 1 mm of the listener gives 1.
///   So: both at rest, or motion perpendicular to u, give 1; closing speed (either side) gives
///   > 1 and grows with it until the clamp; opening speed gives < 1. Pure and total.
[[nodiscard]] double dopplerFactor(ListenerPose const& listener, SoundVec3 const& source_position,
                                   SoundVec3 const& source_velocity);

/// \brief Fly-by full-gain radius, mm.
inline constexpr double k_flyby_near_mm = 2'000.0;
/// \brief Fly-by cutoff distance, mm.
inline constexpr double k_flyby_max_mm = 30'000.0;
/// \brief Length of the fly-by's linear taper before the cutoff, mm.
inline constexpr double k_flyby_taper_mm = 10'000.0;

/// \brief Fly-by gain at closest distance `distance_mm`: 1 up to k_flyby_near_mm,
///   k_flyby_near_mm / d beyond, times a linear taper reaching exactly 0 at k_flyby_max_mm over the
///   last k_flyby_taper_mm; 0 at and beyond k_flyby_max_mm. Non-increasing in d; a negative d
///   counts as 0. Pure.
[[nodiscard]] double flybyGain(double distance_mm);

/// \brief The longest a scene source is extrapolated, ns.
inline constexpr std::int64_t k_max_extrapolation_ns = 50'000'000;

/// \brief `position + velocity * rate * clamp(elapsed_ns, 0, k_max_extrapolation_ns) / 1e9`
///   (mm, mm/s). Pure.
[[nodiscard]] SoundVec3 extrapolatePosition(SoundVec3 const& position, SoundVec3 const& velocity,
                                            double rate, std::int64_t elapsed_ns);

/// \brief The distance (mm) from `point` to the segment [from, to]; the distance to `from` when
///   from == to. Pure.
[[nodiscard]] double closestApproachMm(SoundVec3 const& point, SoundVec3 const& from,
                                       SoundVec3 const& to);

/// \brief The point of the segment from `from` to `to` nearest `point` (`from` when the segment
///   has zero length). closestApproachMm(point, from, to) equals the distance from `point` to
///   this point. Pure.
[[nodiscard]] SoundVec3 closestPointOnSegment(SoundVec3 const& point, SoundVec3 const& from,
                                              SoundVec3 const& to);

/// \brief Beam hum full-gain distance from the beam, mm.
inline constexpr double k_beam_hum_full_mm = 5'000.0;
/// \brief Beam hum cutoff distance from the beam, mm.
inline constexpr double k_beam_hum_max_mm = 15'000.0;

/// \brief The beam hum's gain at distance `distance_mm` from the beam: 1 up to
///   k_beam_hum_full_mm, then linear down to exactly 0 at k_beam_hum_max_mm, 0 at and beyond.
///   Non-increasing in d; a negative d counts as 0. Pure.
[[nodiscard]] double beamHumGain(double distance_mm);

/// \brief The signed speed a voice reads at under tape `rate`: 0 for rate 0, otherwise
///   sign(rate) * clamp(|rate|, k_playback_rate_min, k_playback_rate_max). Pure.
[[nodiscard]] double tapeSpeed(double rate);

/// \brief How far past its event time (recording ns) a reversed one-shot of `duration_ns` (its
///   length at rate 1) must start so it ends at the event: round(duration_ns * |rate| /
///   |tapeSpeed(rate)|). Equals duration_ns for |rate| within the band, is shorter below it (and
///   longer above it).
/// \pre rate != 0; duration_ns >= 0.
[[nodiscard]] std::int64_t reverseLeadNs(std::int64_t duration_ns, double rate);

}  // namespace unbound
