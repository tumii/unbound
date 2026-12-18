/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/audio/spatial.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>

#include "unbound/game/voice_line.hpp"

namespace unbound {

namespace {

constexpr double k_pi = 3.14159265358979323846;

constexpr double k_sound_max_mm = 150'000.0;
constexpr double k_sound_taper_mm = 40'000.0;
static_assert(k_sound_max_mm == static_cast<double>(k_voice_hearing_radius_mm),
              "a nearby voice line reaches exactly those who can hear it");

constexpr double k_coincident_mm = 1.0;

double dot(SoundVec3 const& a, SoundVec3 const& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }

SoundVec3 minus(SoundVec3 const& a, SoundVec3 const& b) {
    return SoundVec3{a.x - b.x, a.y - b.y, a.z - b.z};
}

}  // namespace

Spatialization spatialize(ListenerPose const& listener, SoundVec3 const& source, double near_mm) {
    SoundVec3 const d = minus(source, listener.position);
    double const dist = std::sqrt(dot(d, d));
    if (dist >= k_sound_max_mm) return {0.0, 0.0};
    double const atten = dist <= near_mm ? 1.0 : near_mm / dist;
    double const taper = std::clamp((k_sound_max_mm - dist) / k_sound_taper_mm, 0.0, 1.0);
    double const horiz = std::sqrt(d.x * d.x + d.y * d.y);
    double pan = 0.0;
    if (horiz > 1e-6) {
        double const rx = std::sin(listener.facing_yaw);
        double const ry = -std::cos(listener.facing_yaw);
        pan = std::clamp((d.x * rx + d.y * ry) / horiz, -1.0, 1.0);
    }
    pan *= std::min(1.0, dist / k_pan_full_mm);
    return {atten * taper, pan};
}

double ownJetPan(ListenerPose const& listener, SoundVec3 const& thrust_dir) {
    double const rx = std::sin(listener.facing_yaw);
    double const ry = -std::cos(listener.facing_yaw);
    double const pan = -k_own_jet_pan_max * (thrust_dir.x * rx + thrust_dir.y * ry);
    return std::clamp(pan, -k_own_jet_pan_max, k_own_jet_pan_max);
}

double nearRadiusMm(SoundKind kind) {
    return kind == SoundKind::k_explosion ? k_explosion_near_mm : k_sound_near_mm;
}

StereoGain stereoGainFrom(Spatialization placement) {
    double const pan = std::clamp(placement.pan, -1.0, 1.0);
    double const angle = (pan + 1.0) * 0.25 * k_pi;
    return {static_cast<float>(placement.gain * std::cos(angle)),
            static_cast<float>(placement.gain * std::sin(angle))};
}

double dopplerFactor(ListenerPose const& listener, SoundVec3 const& source_position,
                     SoundVec3 const& source_velocity) {
    SoundVec3 const to_listener = minus(listener.position, source_position);
    double const dist = std::sqrt(dot(to_listener, to_listener));
    if (dist <= k_coincident_mm) return 1.0;
    SoundVec3 const u{to_listener.x / dist, to_listener.y / dist, to_listener.z / dist};
    double const source_speed = dot(source_velocity, u) * k_doppler_exaggeration;
    double const listener_speed = -dot(listener.velocity, u) * k_doppler_exaggeration;
    double const denominator = k_speed_of_sound_mm_s - source_speed;
    if (denominator <= 0.0) return k_doppler_max;
    double const factor = (k_speed_of_sound_mm_s + listener_speed) / denominator;
    return std::clamp(factor, k_doppler_min, k_doppler_max);
}

double flybyGain(double distance_mm) {
    double const d = std::max(0.0, distance_mm);
    if (d >= k_flyby_max_mm) return 0.0;
    double const atten = d <= k_flyby_near_mm ? 1.0 : k_flyby_near_mm / d;
    double const taper = std::clamp((k_flyby_max_mm - d) / k_flyby_taper_mm, 0.0, 1.0);
    return atten * taper;
}

SoundVec3 extrapolatePosition(SoundVec3 const& position, SoundVec3 const& velocity, double rate,
                              std::int64_t elapsed_ns) {
    double const seconds =
        static_cast<double>(std::clamp<std::int64_t>(elapsed_ns, 0, k_max_extrapolation_ns)) / 1e9 *
        rate;
    return SoundVec3{position.x + velocity.x * seconds, position.y + velocity.y * seconds,
                     position.z + velocity.z * seconds};
}

SoundVec3 closestPointOnSegment(SoundVec3 const& point, SoundVec3 const& from,
                                SoundVec3 const& to) {
    SoundVec3 const segment = minus(to, from);
    double const length_sq = dot(segment, segment);
    double t = 0.0;
    if (length_sq > 0.0) t = std::clamp(dot(minus(point, from), segment) / length_sq, 0.0, 1.0);
    return SoundVec3{from.x + segment.x * t, from.y + segment.y * t, from.z + segment.z * t};
}

double closestApproachMm(SoundVec3 const& point, SoundVec3 const& from, SoundVec3 const& to) {
    SoundVec3 const offset = minus(point, closestPointOnSegment(point, from, to));
    return std::sqrt(dot(offset, offset));
}

double beamHumGain(double distance_mm) {
    double const d = std::max(0.0, distance_mm);
    if (d >= k_beam_hum_max_mm) return 0.0;
    if (d <= k_beam_hum_full_mm) return 1.0;
    return (k_beam_hum_max_mm - d) / (k_beam_hum_max_mm - k_beam_hum_full_mm);
}

double tapeSpeed(double rate) {
    if (rate == 0.0) return 0.0;
    double const magnitude = std::clamp(std::abs(rate), k_playback_rate_min, k_playback_rate_max);
    return rate < 0.0 ? -magnitude : magnitude;
}

std::int64_t reverseLeadNs(std::int64_t duration_ns, double rate) {
    double const scale = std::abs(rate) / std::abs(tapeSpeed(rate));
    return std::llround(static_cast<double>(duration_ns) * scale);
}

}  // namespace unbound
