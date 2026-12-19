/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/audio/voice.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <utility>
#include <vector>

#include "src/unbound/audio/sound_cues.hpp"
#include "unbound/common/weapon/projectile_type.hpp"
#include "unbound/common/weapon/weapons.hpp"

namespace unbound {

namespace {

constexpr double k_pi = 3.14159265358979323846;
constexpr double k_two_pi = 2.0 * k_pi;
constexpr double k_smooth_ms = 10.0;
constexpr double k_pause_ramp_ms = 5.0;

constexpr double k_jet_freq_hz = 65.0;
constexpr double k_attach_freq_hz = 98.0;
constexpr double k_attach_cutoff_hz = 350.0;
constexpr double k_attach_gain = 0.10;
constexpr double k_loop_amplitude = 0.25;
constexpr double k_loop_attack_ms = 40.0;
constexpr double k_loop_release_ms = 120.0;
constexpr double k_loop_pitch_range = 0.35;
constexpr double k_ski_freq_hz = 82.0;
constexpr double k_ski_cutoff_hz = 400.0;
constexpr double k_ski_gain = 0.14;
constexpr double k_overcharge_freq_hz = 100.0;
constexpr double k_overcharge_cutoff_hz = 1200.0;
constexpr double k_overcharge_flutter_hz = 7.0;
constexpr double k_overcharge_gain = 0.12;
constexpr double k_spin_motor_cutoff_hz = 250.0;
constexpr double k_spin_motor_q = 0.9;
constexpr double k_spin_click_cutoff_hz = 900.0;
constexpr double k_spin_click_decay_s = 0.004;
constexpr double k_spin_motor_share = 0.8;
constexpr double k_spin_click_share = 0.4;
constexpr double k_spin_gain = 0.143;
constexpr double k_spin_detune = 1.03;
constexpr double k_spin_silent = 1e-4;
constexpr double k_flyby_gain = 0.2;
constexpr double k_beam_hum_freq_hz = 164.81377845643496;
constexpr double k_beam_hum_detune = 0.997;
constexpr double k_beam_hum_second_share = 0.6;
constexpr double k_beam_hum_vibrato_hz = 6.0;
constexpr double k_beam_hum_vibrato_cents = 30.0;
constexpr double k_beam_hum_cutoff_hz = 625.0;
constexpr double k_beam_hum_q = 1.0;
constexpr double k_beam_hum_gain = 0.0644;

/// \brief The next sample of a deterministic LCG noise source in [-1, 1].
double nextNoise(std::uint32_t* state) {
    *state = *state * 1664525u + 1013904223u;
    return static_cast<double>(*state >> 8) / static_cast<double>(0xFFFFFF) * 2.0 - 1.0;
}

/// \brief The one-pole coefficient of the 10 ms smoothing at `sample_rate`.
double smoothingAt(int sample_rate) {
    return std::min(1.0, 1.0 / (k_smooth_ms / 1000.0 * sample_rate));
}

/// \brief Advances `phase` by one sample of `hz` and wraps it to [0, 2 pi).
double advance(double phase, double hz, int sample_rate) {
    return std::fmod(phase + k_two_pi * hz / sample_rate, k_two_pi);
}

/// \brief A chaingun size's spin voicing at full spin: the motor's frequency and the barrel-pass
///   rate (revolutions per second x barrels) of the rattle.
struct SpinVoicing {
    double motor_hz;
    double barrel_pass_hz;
};
SpinVoicing spinVoicing(weapon::WeaponType weapon) {
    switch (weapon) {
        case weapon::WeaponType::k_chaingun_s:
            return {70.0, 36.0};
        case weapon::WeaponType::k_chaingun_m:
            return {55.0, 40.0};
        default:
            return {45.0, 28.0};
    }
}

}  // namespace

OneShotVoice::OneShotVoice(std::shared_ptr<std::vector<float> const> pcm, int sample_rate,
                           bool reversed)
    : m_pcm(std::move(pcm)),
      m_sample_rate(sample_rate),
      m_reversed(reversed),
      m_position(reversed ? static_cast<double>(m_pcm->size()) - 1.0 : 0.0) {
    m_finished = m_pcm->empty();
}

void OneShotVoice::setPlacement(StereoGain gain) {
    m_target = gain;
    if (!m_placed) m_smoothed = gain;
    m_placed = true;
}

void OneShotVoice::setPitch(double factor) {
    m_pitch_target = factor;
    if (!m_pitched) m_pitch = factor;
    m_pitched = true;
}

void OneShotVoice::stop(double fade_ms) {
    double const fade_samples = std::max(0.0, fade_ms) / 1000.0 * m_sample_rate;
    if (fade_samples < 1.0) {
        m_finished = true;
        m_stopping = true;
        return;
    }
    double const step = m_stop_gain / fade_samples;
    if (!m_stopping || step > m_stop_step) m_stop_step = step;
    m_stopping = true;
}

bool OneShotVoice::stopping() const { return m_stopping; }

bool OneShotVoice::finished() const { return m_finished; }

void OneShotVoice::render(std::vector<float>* out, int samples, double tape_speed) {
    double const smooth = smoothingAt(m_sample_rate);
    double const pause_step = 1.0 / (k_pause_ramp_ms / 1000.0 * m_sample_rate);
    double const speed = std::abs(tape_speed);
    std::vector<float> const& pcm = *m_pcm;
    double const last = static_cast<double>(pcm.size()) - 1.0;
    for (int i = 0; i < samples && !m_finished; ++i) {
        if (m_stopping) {
            m_stop_gain -= m_stop_step;
            if (m_stop_gain <= 0.0) {
                m_finished = true;
                break;
            }
        }
        m_pause_gain = speed > 0.0 ? std::min(1.0, m_pause_gain + pause_step)
                                   : std::max(0.0, m_pause_gain - pause_step);
        m_pitch += (m_pitch_target - m_pitch) * smooth;
        m_smoothed.left += static_cast<float>((m_target.left - m_smoothed.left) * smooth);
        m_smoothed.right += static_cast<float>((m_target.right - m_smoothed.right) * smooth);
        auto const lower = static_cast<std::size_t>(std::floor(m_position));
        double const fraction = m_position - static_cast<double>(lower);
        double value = pcm[lower];
        if (fraction > 0.0 && lower + 1 < pcm.size()) {
            value += (pcm[lower + 1] - pcm[lower]) * fraction;
        }
        double const gain = value * m_pause_gain * (m_stopping ? m_stop_gain : 1.0);
        (*out)[static_cast<std::size_t>(2 * i)] += static_cast<float>(gain) * m_smoothed.left;
        (*out)[static_cast<std::size_t>(2 * i + 1)] += static_cast<float>(gain) * m_smoothed.right;
        double const step = speed * m_pitch;
        m_position += m_reversed ? -step : step;
        if (m_position > last || m_position < 0.0) m_finished = true;
    }
}

LoopVoice::LoopVoice(LoopKind kind, int sample_rate, weapon::WeaponType weapon)
    : m_kind(kind),
      m_sample_rate(sample_rate),
      m_weapon(weapon),
      m_rotors(kind == LoopKind::k_spin ? spinRotorCount(weapon) : 0) {}

void LoopVoice::setPlacement(StereoGain gain) { m_target = gain; }

void LoopVoice::setCarveWork(double carve_work) { m_carve_pitch = loopPitchScale(carve_work); }

void LoopVoice::setPitchFactor(double factor) {
    m_pitch_target = factor > 0.0 ? factor : k_playback_rate_min;
}

void LoopVoice::setSpinLevels(std::array<double, 2> levels) {
    for (std::size_t i = 0; i < 2; ++i) m_spin_target[i] = std::clamp(levels[i], 0.0, 1.0);
}

void LoopVoice::attack() { m_releasing = false; }

void LoopVoice::release() { m_releasing = true; }

bool LoopVoice::releasing() const { return m_releasing; }

bool LoopVoice::finished() const {
    if (!m_releasing) return false;
    if (m_kind == LoopKind::k_spin) {
        for (int i = 0; i < m_rotors; ++i) {
            if (m_spin[static_cast<std::size_t>(i)] >= k_spin_silent) return false;
        }
        return true;
    }
    return m_level <= 0.0;
}

double LoopVoice::spinLevel(std::size_t rotor) const {
    if (m_kind != LoopKind::k_spin || static_cast<int>(rotor) >= m_rotors) return 0.0;
    return m_spin[rotor];
}

double LoopVoice::nextSample(double smooth) {
    double const dt = 1.0 / m_sample_rate;
    m_time_s += dt;
    switch (m_kind) {
        case LoopKind::k_jet: {
            m_phase = advance(m_phase, k_jet_freq_hz * m_pitch, m_sample_rate);
            return (std::sin(m_phase) * 0.6 + nextNoise(&m_noise_state) * 0.4) * k_loop_amplitude;
        }
        case LoopKind::k_attach: {
            m_phase = advance(m_phase, k_attach_freq_hz * m_pitch, m_sample_rate);
            double const raw =
                std::sin(m_phase) + 0.35 * std::sin(2.0 * m_phase) + 0.12 * std::sin(3.0 * m_phase);
            return m_filter.process(FilterKind::k_lowpass, raw, k_attach_cutoff_hz, 0.707,
                                    m_sample_rate) *
                   k_attach_gain;
        }
        case LoopKind::k_ski: {
            m_phase = advance(m_phase, k_ski_freq_hz * m_pitch, m_sample_rate);
            double const raw = std::sin(m_phase) + 0.3 * std::sin(2.0 * m_phase);
            return m_filter.process(FilterKind::k_lowpass, raw, k_ski_cutoff_hz, 0.707,
                                    m_sample_rate) *
                   k_ski_gain;
        }
        case LoopKind::k_overcharge: {
            m_phase = advance(m_phase, k_overcharge_freq_hz * m_pitch, m_sample_rate);
            double const square = m_phase < k_pi ? 1.0 : -1.0;
            double const raw = square + 0.1 * nextNoise(&m_noise_state);
            double const flutter =
                1.0 - 0.5 * (0.5 - 0.5 * std::cos(k_two_pi * k_overcharge_flutter_hz * m_time_s));
            return m_filter.process(FilterKind::k_lowpass, raw, k_overcharge_cutoff_hz, 0.707,
                                    m_sample_rate) *
                   flutter * k_overcharge_gain;
        }
        case LoopKind::k_spin: {
            SpinVoicing const voicing = spinVoicing(m_weapon);
            double const click_decay = std::exp(-1.0 / (k_spin_click_decay_s * m_sample_rate));
            double sum = 0.0;
            for (int r = 0; r < m_rotors; ++r) {
                auto const i = static_cast<std::size_t>(r);
                m_spin[i] += (m_spin_target[i] - m_spin[i]) * smooth;
                double const detune = r == 1 ? k_spin_detune : 1.0;
                double const rate = (0.25 + 0.75 * m_spin[i]) * detune * m_pitch;
                m_rotor_phase[i] =
                    advance(m_rotor_phase[i], voicing.motor_hz * rate, m_sample_rate);
                m_click_phase[i] += voicing.barrel_pass_hz * rate / m_sample_rate;
                if (m_click_phase[i] >= 1.0) {
                    m_click_phase[i] -= 1.0;
                    m_click_env[i] = 1.0;
                }
                m_click_env[i] *= click_decay;
                double const saw = m_rotor_phase[i] / k_pi - 1.0;
                double const motor =
                    m_rotor_filter[i].process(FilterKind::k_lowpass, saw, k_spin_motor_cutoff_hz,
                                              k_spin_motor_q, m_sample_rate);
                double const click = m_click_filter[i].process(
                    FilterKind::k_lowpass, nextNoise(&m_click_noise[i]) * m_click_env[i],
                    k_spin_click_cutoff_hz, 0.707, m_sample_rate);
                sum += (motor * k_spin_motor_share + click * k_spin_click_share) * k_spin_gain *
                       m_spin[i];
            }
            return sum;
        }
        case LoopKind::k_beam_hum: {
            double const vibrato = std::exp2(k_beam_hum_vibrato_cents / 1200.0 *
                                             std::sin(k_two_pi * k_beam_hum_vibrato_hz * m_time_s));
            double const hz = k_beam_hum_freq_hz * vibrato * m_pitch;
            m_phase = advance(m_phase, hz, m_sample_rate);
            m_mod_phase = advance(m_mod_phase, hz * k_beam_hum_detune, m_sample_rate);
            double const raw =
                (m_phase / k_pi - 1.0) + k_beam_hum_second_share * (m_mod_phase / k_pi - 1.0);
            return m_filter.process(FilterKind::k_lowpass, raw, k_beam_hum_cutoff_hz, k_beam_hum_q,
                                    m_sample_rate) *
                   k_beam_hum_gain;
        }
        case LoopKind::k_flyby:
            break;
    }
    double raw = 0.0;
    switch (weapon::projectile(m_weapon)) {
        case weapon::ProjectileType::k_bullet_light:
            raw = m_filter.process(FilterKind::k_bandpass, nextNoise(&m_noise_state),
                                   3500.0 * m_pitch, 3.0, m_sample_rate) *
                  2.0;
            break;
        case weapon::ProjectileType::k_bullet_heavy:
            raw = m_filter.process(FilterKind::k_bandpass, nextNoise(&m_noise_state),
                                   3500.0 * k_heavy_bullet_pitch * m_pitch, 3.0, m_sample_rate) *
                  2.0;
            break;
        case weapon::ProjectileType::k_disc: {
            m_phase = advance(m_phase, 420.0 * m_pitch, m_sample_rate);
            m_mod_phase = advance(m_mod_phase, 840.0 * m_pitch, m_sample_rate);
            double const tremolo = 1.0 - 0.6 * (0.5 - 0.5 * std::cos(k_two_pi * 14.0 * m_time_s));
            raw = std::sin(m_phase + 1.5 * std::sin(m_mod_phase)) * tremolo;
            break;
        }
        case weapon::ProjectileType::k_bolt:
            m_phase = advance(m_phase, 2400.0 * m_pitch, m_sample_rate);
            raw = std::sin(m_phase) * 0.6;
            break;
        case weapon::ProjectileType::k_grenade:
        case weapon::ProjectileType::k_launcher_grenade: {
            m_phase = advance(m_phase, 180.0 * m_pitch, m_sample_rate);
            double const tri = 1.0 - 2.0 * std::abs(m_phase / k_pi - 1.0);
            double const tremolo = 1.0 - 0.6 * (0.5 - 0.5 * std::cos(k_two_pi * 6.0 * m_time_s));
            raw = tri * tremolo;
            break;
        }
        case weapon::ProjectileType::k_mortar_shell:
            m_phase = advance(m_phase, 700.0 * m_pitch, m_sample_rate);
            raw = std::sin(m_phase);
            break;
        case weapon::ProjectileType::k_ball:
            m_phase = advance(m_phase, 500.0 * m_pitch, m_sample_rate);
            raw = std::sin(m_phase);
            break;
        default:
            raw = 0.0;
            break;
    }
    return raw * k_flyby_gain;
}

void LoopVoice::render(std::vector<float>* out, int samples) {
    double const attack_step = 1.0 / (k_loop_attack_ms / 1000.0 * m_sample_rate);
    double const release_step = 1.0 / (k_loop_release_ms / 1000.0 * m_sample_rate);
    double const smooth = smoothingAt(m_sample_rate);
    double const target_level = m_releasing ? 0.0 : 1.0;
    bool const enveloped = m_kind != LoopKind::k_spin;
    for (int i = 0; i < samples; ++i) {
        if (m_level < target_level) {
            m_level = std::min(target_level, m_level + attack_step);
        } else if (m_level > target_level) {
            m_level = std::max(target_level, m_level - release_step);
        }
        double const carve = m_kind == LoopKind::k_attach ? m_carve_pitch : 1.0;
        m_pitch += (m_pitch_target * carve - m_pitch) * smooth;
        double sample = nextSample(smooth);
        if (enveloped) sample *= m_level;
        m_smoothed.left += static_cast<float>((m_target.left - m_smoothed.left) * smooth);
        m_smoothed.right += static_cast<float>((m_target.right - m_smoothed.right) * smooth);
        (*out)[static_cast<std::size_t>(2 * i)] += static_cast<float>(sample) * m_smoothed.left;
        (*out)[static_cast<std::size_t>(2 * i + 1)] +=
            static_cast<float>(sample) * m_smoothed.right;
    }
}

double loopPitchScale(double carve_work) {
    return 1.0 + std::clamp(carve_work, 0.0, 1.0) * k_loop_pitch_range;
}

}  // namespace unbound
