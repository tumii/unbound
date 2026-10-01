#include "src/unbound/audio/sound.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>

#include "src/unbound/physics/projectile.hpp"
#include "unbound/game/damage.hpp"

namespace unbound {

namespace {

constexpr double k_pi = 3.14159265358979323846;

// ---- Spatialization tuning (hand-editable) ----
// Full gain inside this radius; inverse-distance beyond it; a linear taper over
// the last k_sound_taper_mm reaches exactly 0 at k_sound_max_mm so nothing pops
// at the cutoff.
constexpr double k_sound_near_mm = 3'000.0;    // 3 m
constexpr double k_sound_max_mm = 150'000.0;   // 150 m: inaudible past here
constexpr double k_sound_taper_mm = 40'000.0;  // 40 m fade before the cutoff

// Server-confirmed (remote) sounds are a duller, lower, quieter variant.
constexpr double k_remote_freq_scale = 0.8;
constexpr double k_remote_amp_scale = 0.7;

// ---- Loop voice tuning ----
constexpr double k_jet_freq_hz = 65.0;
constexpr double k_attach_freq_hz = 110.0;
constexpr double k_loop_amplitude = 0.25;
constexpr double k_loop_attack_ms = 40.0;
constexpr double k_loop_release_ms = 120.0;
constexpr double k_gain_smooth_ms = 10.0;  // per-sample lerp time-constant
// A carve at full work lifts the hum by up to this fraction (~a perfect fourth
// is 0.335): a "bit up", not a siren.
constexpr double k_loop_pitch_range = 0.35;

// A deterministic sample of broadband noise in [-1, 1], advancing `state` (an
// LCG). Deterministic so renderTone / LoopVoice stay pure and testable.
double nextNoise(std::uint32_t* state) {
    *state = *state * 1664525u + 1013904223u;
    return static_cast<double>(*state >> 8) / static_cast<double>(0xFFFFFF) * 2.0 - 1.0;
}

// The per-weapon fire timbre (local flavor); the remote variant is derived in
// synthesize().
ToneSpec fireTone(weapon::WeaponType fired_by) {
    switch (weapon::projectile(fired_by)) {
        case weapon::ProjectileType::k_bullet_light:
            return {780.0, 45, 0.22, 2, 0.0, 0.05};  // rapid high crack
        case weapon::ProjectileType::k_disc:
            // shuriken (PLAN-shuriken-launcher, a kinetic disc): a short bright tone one octave
            // above the disc's own fire tone (340.0 Hz -> 680.0 Hz), same shape otherwise.
            if (weapon::payload(fired_by) == weapon::PayloadType::k_kinetic) {
                return {680.0, 70, 0.28, 2, 0.15, 0.0};
            }
            return {340.0, 70, 0.28, 2, 0.15, 0.0};  // punchy launch
        case weapon::ProjectileType::k_grenade:
        case weapon::ProjectileType::k_mine:
            return {240.0, 90, 0.26, 3, 0.10, 0.0};  // low thonk
        case weapon::ProjectileType::k_mortar_shell:
            return {160.0, 120, 0.30, 4, 0.25, 0.0};  // heavy artillery cough
        case weapon::ProjectileType::k_rail_slug:
            return {1600.0, 120, 0.32, 2, 0.05, 0.10};  // sharp high crack, short tail
        // bolt (PLAN-impaler): a short, high, snappy "thwip" -- distinct from every other kind
        // (higher and shorter than the shuriken's own launch tone, no sub-body).
        case weapon::ProjectileType::k_bolt:
            return {1100.0, 35, 0.22, 1, 0.0, 0.05};
        default:
            return {880.0, 55, 0.25, 2, 0.0, 0.0};  // neutral blip (the ball)
    }
}

// The explosion timbre, its oomph scaled from the projectile's OWN blast figure
// (the sim's single source of truth): a bigger splash-damage load lowers the
// fundamental, lengthens the decay, and raises amplitude/body/noise.
ToneSpec explosionTone(weapon::WeaponType fired_by) {
    constexpr double k_reference_load = 500.0;  // the disc's peak splash damage
    constexpr double k_boom_base_freq = 150.0;
    constexpr double k_boom_base_dur = 220.0;
    constexpr double k_boom_base_amp = 0.30;
    double const load = blastCentreHitpoints(fired_by);
    double const scale = std::clamp(load / k_reference_load, 0.25, 2.5);
    ToneSpec tone;
    tone.freq_hz = k_boom_base_freq / std::sqrt(scale);
    tone.duration_ms = static_cast<int>(k_boom_base_dur * (0.6 + 0.7 * scale));
    tone.amplitude = std::min(0.6, k_boom_base_amp * (0.5 + 0.5 * scale));
    tone.attack_ms = 2;
    tone.sub_amplitude = std::min(0.5, 0.2 + 0.25 * scale);
    tone.noise_amount = std::min(0.6, 0.15 + 0.20 * scale);
    return tone;
}

// The melee swing's own timbre: a short, low-pitched broadband whoosh, unrelated to any
// projectile kind (a swing never carries one).
ToneSpec meleeSwingTone() { return {320.0, 60, 0.22, 2, 0.05, 0.4}; }

// The mine's own single beep (PLAN-mine-behaviour): a plain, short blip -- engineering values.
// k_mine_alert's tone is the SAME shape a musical fifth (x1.5) higher; the double-beep itself is
// two of these events pushed 120ms apart by the producer, not encoded here.
constexpr double k_mine_beep_freq_hz = 880.0;
constexpr int k_mine_beep_duration_ms = 60;
constexpr double k_mine_beep_amplitude = 0.25;
constexpr double k_mine_alert_freq_scale = 1.5;
ToneSpec mineArmedTone() {
    return {k_mine_beep_freq_hz, k_mine_beep_duration_ms, k_mine_beep_amplitude, 2, 0.0, 0.0};
}
ToneSpec mineAlertTone() {
    return {k_mine_beep_freq_hz * k_mine_alert_freq_scale,
            k_mine_beep_duration_ms,
            k_mine_beep_amplitude,
            2,
            0.0,
            0.0};
}

}  // namespace

ToneSpec synthesize(SoundEvent event) {
    ToneSpec tone;
    switch (event.kind) {
        case SoundKind::k_fire:
            tone = fireTone(event.weapon);
            break;
        case SoundKind::k_melee_swing:
            tone = meleeSwingTone();
            break;
        case SoundKind::k_explosion:
            tone = explosionTone(event.weapon);
            break;
        case SoundKind::k_mine_armed:
            tone = mineArmedTone();
            break;
        case SoundKind::k_mine_alert:
            tone = mineAlertTone();
            break;
    }
    if (event.origin == SoundOrigin::k_remote) {
        tone.freq_hz *= k_remote_freq_scale;
        tone.amplitude *= k_remote_amp_scale;
        tone.sub_amplitude *= k_remote_amp_scale;
    }
    return tone;
}

std::vector<float> renderTone(ToneSpec const& tone, int sample_rate) {
    int const samples = std::max(1, sample_rate * tone.duration_ms / 1000);
    int const attack_samples = std::max(1, sample_rate * tone.attack_ms / 1000);
    std::vector<float> pcm(static_cast<std::size_t>(samples));
    std::uint32_t noise_state = 0x1234567u;
    for (int i = 0; i < samples; ++i) {
        double const t = static_cast<double>(i) / sample_rate;
        double const fundamental = std::sin(2.0 * k_pi * tone.freq_hz * t);
        double const sub = std::sin(2.0 * k_pi * tone.freq_hz * 0.5 * t) * tone.sub_amplitude;
        double const noise = nextNoise(&noise_state) * tone.noise_amount;
        double const progress = static_cast<double>(i) / samples;
        double const attack = std::min(1.0, static_cast<double>(i) / attack_samples);
        double const envelope = (1.0 - progress) * attack;
        pcm[static_cast<std::size_t>(i)] =
            static_cast<float>((fundamental + sub + noise) * envelope * tone.amplitude);
    }
    return pcm;
}

Spatialization spatialize(ListenerPose const& listener, SoundVec3 const& source) {
    double const dx = source.x - listener.position.x;
    double const dy = source.y - listener.position.y;
    double const dz = source.z - listener.position.z;
    double const dist = std::sqrt(dx * dx + dy * dy + dz * dz);
    if (dist >= k_sound_max_mm) return {0.0, 0.0};
    double const atten = dist <= k_sound_near_mm ? 1.0 : k_sound_near_mm / dist;
    double const taper = std::clamp((k_sound_max_mm - dist) / k_sound_taper_mm, 0.0, 1.0);
    double const gain = atten * taper;
    // Pan from the horizontal bearing projected onto the listener's right
    // vector: forward = (cos yaw, sin yaw), right = (sin yaw, -cos yaw), so a
    // source to the left yields -1 and to the right +1.
    double const horiz = std::sqrt(dx * dx + dy * dy);
    double pan = 0.0;
    if (horiz > 1e-6) {
        double const rx = std::sin(listener.facing_yaw);
        double const ry = -std::cos(listener.facing_yaw);
        pan = std::clamp((dx * rx + dy * ry) / horiz, -1.0, 1.0);
    }
    return {gain, pan};
}

StereoGain stereoGainFrom(Spatialization placement) {
    double const pan = std::clamp(placement.pan, -1.0, 1.0);
    double const angle = (pan + 1.0) * 0.25 * k_pi;  // -1 -> 0, +1 -> pi/2
    return {static_cast<float>(placement.gain * std::cos(angle)),
            static_cast<float>(placement.gain * std::sin(angle))};
}

double loopPitchScale(double carve_work) {
    return 1.0 + std::clamp(carve_work, 0.0, 1.0) * k_loop_pitch_range;
}

std::vector<float> retimeTone(std::vector<float> const& pcm, double rate) {
    if (pcm.empty()) return {};
    double const step = std::clamp(std::abs(rate), k_playback_rate_min, k_playback_rate_max);
    auto const count =
        static_cast<std::size_t>(std::llround(static_cast<double>(pcm.size()) / step));
    std::size_t const last = pcm.size() - 1;
    std::vector<float> out(count);
    for (std::size_t i = 0; i < count; ++i) {
        double const at = static_cast<double>(i) * step;
        auto const lower = static_cast<std::size_t>(at);
        if (lower >= last) {
            out[i] = pcm[last];
            continue;
        }
        double const fraction = at - static_cast<double>(lower);
        out[i] = static_cast<float>(pcm[lower] + (pcm[lower + 1] - pcm[lower]) * fraction);
    }
    if (rate < 0.0) std::reverse(out.begin(), out.end());
    return out;
}

LoopVoice::LoopVoice(LoopKind kind, int sample_rate) : m_kind(kind), m_sample_rate(sample_rate) {}

void LoopVoice::setRate(double rate) {
    m_rate_pitch = std::clamp(std::abs(rate), k_playback_rate_min, k_playback_rate_max);
}

void LoopVoice::render(std::vector<float>* out, int samples) {
    double const attack_step = 1.0 / (k_loop_attack_ms / 1000.0 * m_sample_rate);
    double const release_step = 1.0 / (k_loop_release_ms / 1000.0 * m_sample_rate);
    double const smooth = std::min(1.0, 1.0 / (k_gain_smooth_ms / 1000.0 * m_sample_rate));
    double const base_freq = m_kind == LoopKind::k_jet ? k_jet_freq_hz : k_attach_freq_hz;
    double const target_level = m_releasing ? 0.0 : 1.0;
    for (int i = 0; i < samples; ++i) {
        if (m_level < target_level) {
            m_level = std::min(target_level, m_level + attack_step);
        } else if (m_level > target_level) {
            m_level = std::max(target_level, m_level - release_step);
        }
        m_pitch += (m_carve_pitch * m_rate_pitch - m_pitch) * smooth;
        m_phase += 2.0 * k_pi * base_freq * m_pitch / m_sample_rate;
        if (m_phase > 2.0 * k_pi) m_phase -= 2.0 * k_pi;
        double sample = 0.0;
        if (m_kind == LoopKind::k_jet) {
            sample = std::sin(m_phase) * 0.6 + nextNoise(&m_noise_state) * 0.4;
        } else {
            sample = std::sin(m_phase) * 0.7 + std::sin(m_phase * 2.0) * 0.2;  // hum + partial
        }
        sample *= m_level * k_loop_amplitude;
        m_smoothed.left += static_cast<float>((m_target.left - m_smoothed.left) * smooth);
        m_smoothed.right += static_cast<float>((m_target.right - m_smoothed.right) * smooth);
        (*out)[static_cast<std::size_t>(2 * i)] += static_cast<float>(sample) * m_smoothed.left;
        (*out)[static_cast<std::size_t>(2 * i + 1)] +=
            static_cast<float>(sample) * m_smoothed.right;
    }
}

std::vector<float> SoundMixer::renderChunk(std::int64_t now_ns, int samples) {
    if (samples < 0) samples = 0;
    if (!m_started || m_cursor_ns < now_ns) {
        m_cursor_ns = now_ns;  // first chunk, or catch up after an underrun
        m_started = true;
    }
    // Anchor a late tone's start to the cursor EXACTLY ONCE, so it plays from
    // its first sample. Re-clamping to the advancing cursor every chunk would
    // restart the tone at sample 0 each chunk (an endless hum) and never let
    // it finish, growing m_pending without bound.
    for (Scheduled& s : m_pending) {
        if (!s.anchored) {
            if (s.play_at_ns < m_cursor_ns) s.play_at_ns = m_cursor_ns;
            s.anchored = true;
        }
    }
    std::vector<float> out(static_cast<std::size_t>(samples) * 2, 0.0F);
    for (Scheduled const& s : m_pending) {
        // Sample index of `s` at the cursor: negative => starts later in this
        // chunk; positive => began in an earlier chunk, resume mid-tone.
        std::int64_t const off = (m_cursor_ns - s.play_at_ns) * m_sample_rate / 1'000'000'000;
        for (int c = 0; c < samples; ++c) {
            std::int64_t const si = off + c;
            if (si < 0) continue;
            if (si >= static_cast<std::int64_t>(s.pcm.size())) break;
            float const v = s.pcm[static_cast<std::size_t>(si)];
            out[static_cast<std::size_t>(2 * c)] += v * s.gain.left;
            out[static_cast<std::size_t>(2 * c + 1)] += v * s.gain.right;
        }
    }
    for (float& v : out) v = std::clamp(v, -1.0F, 1.0F);
    m_cursor_ns += static_cast<std::int64_t>(samples) * 1'000'000'000 / m_sample_rate;
    // Drop tones that have fully played before the new cursor.
    std::erase_if(m_pending, [&](Scheduled const& s) {
        std::int64_t const dur_ns =
            static_cast<std::int64_t>(s.pcm.size()) * 1'000'000'000 / m_sample_rate;
        return s.play_at_ns + dur_ns <= m_cursor_ns;
    });
    return out;
}

}  // namespace unbound
