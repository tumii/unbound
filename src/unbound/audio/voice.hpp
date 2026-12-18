/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <vector>

#include "src/unbound/audio/sound_types.hpp"
#include "src/unbound/audio/spatial.hpp"
#include "src/unbound/audio/synth.hpp"
#include "unbound/common/weapon/weapon_type.hpp"

namespace unbound {

/// \brief A playing one-shot: reads its mono PCM at a fractional position, forward or (when
///   `reversed`) from its last sample backward, into interleaved stereo.
/// \detail Per output sample the read position advances by |tape_speed| x pitch (linear
///   interpolation between samples); placement and pitch move toward their targets with a 10 ms
///   one-pole, starting at the first target set (no fade-in of transients; before any set the
///   placement is {1, 1} and the pitch 1). |tape_speed| 0 holds the position and ramps the output
///   to silence over 5 ms, resuming from the held position (ramping back over 5 ms) when the speed
///   returns. finished() once the position leaves the PCM (past the last sample forward, before
///   the first reversed) or a stop() fade has ended; a finished voice renders nothing.
/// \pre pcm is non-null; sample_rate > 0.
class OneShotVoice {
   public:
    OneShotVoice(std::shared_ptr<std::vector<float> const> pcm, int sample_rate, bool reversed);
    /// \brief The target per-channel gain.
    void setPlacement(StereoGain gain);
    /// \brief The target pitch factor (read-speed multiplier on top of the tape speed).
    void setPitch(double factor);
    /// \brief Fades out linearly over `fade_ms` (>= 0; 0 finishes at once), then finished().
    ///   Idempotent: a second call never lengthens a running fade.
    void stop(double fade_ms);
    /// \brief Whether stop() was called.
    [[nodiscard]] bool stopping() const;
    /// \brief Adds the next `samples` frames into `out` (interleaved L/R from index 0).
    /// \pre out->size() >= 2 * samples.
    void render(std::vector<float>* out, int samples, double tape_speed);
    [[nodiscard]] bool finished() const;

   private:
    std::shared_ptr<std::vector<float> const> m_pcm;
    int m_sample_rate;
    bool m_reversed;
    double m_position;
    bool m_finished = false;
    bool m_placed = false;
    bool m_pitched = false;
    StereoGain m_target{};
    StereoGain m_smoothed{};
    double m_pitch_target = 1.0;
    double m_pitch = 1.0;
    double m_pause_gain = 1.0;
    bool m_stopping = false;
    double m_stop_gain = 1.0;
    double m_stop_step = 0.0;
};

/// \brief A continuous voice: an oscillator per LoopKind under a 40 ms attack / 120 ms release
///   envelope, so it fades in on start and out on stop with no click.
/// \detail Its {left,right} gain follows setPlacement per sample with a 10 ms one-pole starting
///   from silence. setPitchFactor sets the target pitch multiplier (tape speed magnitude x
///   Doppler; values <= 0 count as k_playback_rate_min), followed with the same one-pole; the
///   attach hum additionally rises with loopPitchScale(carve_work). The attach hum is a
///   low-passed tone whose peak level is below the ski loop's and below the jet's. k_spin:
///   setSpinLevels sets the target level of rotor 0 and rotor 1 (each clamped to [0, 1]);
///   spinLevel(i) follows its target with the 10 ms one-pole and has no ramp of its own (the sim's
///   state is the ramp); rotor i's pitch and gain follow spinLevel(i); only spinRotorCount(weapon)
///   rotors sound (rotor 1 is ignored for s and m); a k_spin rotor sounds as a low-passed
///   motor tone and a rattle of short clicks at the barrel-pass rate, both rates and the rotor's
///   gain rising with spinLevel(i), a rotor at level 0 is silent, and a rotor at level 1 is
///   non-silent once the voice has run 50 ms; k_spin has no attack/release
///   envelope of its own (its gain is its rotor levels). finished(): for k_spin, releasing() and
///   every sounding rotor's level below 1e-4; for every other kind, releasing() and the envelope at
///   0. spinLevel(i) is 0 for every other kind and for i >= spinRotorCount(weapon). `weapon` names
///   the chaingun (k_spin) or the round (k_flyby, its timbre by weapon::projectile;
///   k_launcher_grenade has k_grenade's timbre; k_bullet_heavy has k_bullet_light's timbre with its
///   band centre times k_heavy_bullet_pitch, so at equal placement and pitch factor its output
///   changes sign less often than the light bullet's) and is ignored otherwise. k_beam_hum: a
///   sustained, darkened bowed tone two octaves below the railgun's k_fire nominal_hz; after
///   the attack, at setPlacement(stereoGainFrom(Spatialization{1.0, 0.0})) and pitch factor 1,
///   its left channel at 48 kHz, high-passed at 100 Hz (2nd order), has a loudest 50 ms RMS
///   6 dB (+-0.5) below that of the local-origin railgun k_fire cue rendered by renderRecipe at
///   48 kHz and high-passed the same way. attack() revives a releasing voice without resetting
///   its phase.
/// \todo ISSUE 26-09-30-24 Replay playback and recording API/doc nits
class LoopVoice {
   public:
    LoopVoice(LoopKind kind, int sample_rate,
              weapon::WeaponType weapon = weapon::WeaponType::k_none);
    /// \brief The target per-channel gain.
    void setPlacement(StereoGain gain);
    /// \brief The attach hum's carve-work [0,1] (loopPitchScale); ignored by other kinds.
    void setCarveWork(double carve_work);
    /// \brief The target pitch multiplier (see the class \detail).
    void setPitchFactor(double factor);
    /// \brief The target spin levels of rotor 0 and 1 (k_spin only; each clamped to [0, 1]).
    void setSpinLevels(std::array<double, 2> levels);
    /// \brief (Re)sustains the voice at full level.
    void attack();
    /// \brief Begins the fade-out. Idempotent.
    void release();
    [[nodiscard]] bool releasing() const;
    [[nodiscard]] bool finished() const;
    /// \brief The smoothed spin level of `rotor` (see the class \detail).
    /// \pre rotor < 2.
    [[nodiscard]] double spinLevel(std::size_t rotor) const;
    /// \brief Adds the next `samples` interleaved L/R frames into `out`.
    /// \pre out->size() >= 2 * samples.
    void render(std::vector<float>* out, int samples);

   private:
    [[nodiscard]] double nextSample(double smooth);

    LoopKind m_kind;
    int m_sample_rate;
    weapon::WeaponType m_weapon;
    int m_rotors = 0;
    double m_phase = 0.0;
    double m_mod_phase = 0.0;
    std::array<double, 2> m_rotor_phase{0.0, 0.0};
    double m_time_s = 0.0;
    double m_level = 0.0;
    bool m_releasing = false;
    double m_carve_pitch = 1.0;
    double m_pitch_target = 1.0;
    double m_pitch = 1.0;
    std::array<double, 2> m_spin_target{0.0, 0.0};
    std::array<double, 2> m_spin{0.0, 0.0};
    StereoGain m_target{};
    StereoGain m_smoothed{0.0F, 0.0F};
    std::uint32_t m_noise_state = 0x9E3779B9u;
    SvfFilter m_filter;
    std::array<SvfFilter, 2> m_rotor_filter{};
    std::array<SvfFilter, 2> m_click_filter{};
    std::array<double, 2> m_click_phase{0.0, 0.0};
    std::array<double, 2> m_click_env{0.0, 0.0};
    std::array<std::uint32_t, 2> m_click_noise{12345u, 13322u};
};

/// \brief Maps a normalized carve-work rate to a loop pitch multiplier: 1.0 at rest (base hum)
///   rising to 1 + a small musical range (below 1.5) at full work, clamped. Pure and total (any
///   input, including outside [0,1], is clamped).
[[nodiscard]] double loopPitchScale(double carve_work);

}  // namespace unbound
