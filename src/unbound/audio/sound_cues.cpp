/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/audio/sound_cues.hpp"

#include <algorithm>
#include <cmath>
#include <utility>
#include <vector>

#include "unbound/common/weapon/payload_type.hpp"
#include "unbound/common/weapon/projectile_type.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/damage.hpp"

namespace unbound {

namespace {

using weapon::WeaponType;

constexpr double k_size_sa = 1.19;
constexpr double k_size_m = 0.84;
constexpr double k_size_l = 0.71;
constexpr double k_remote_freq_scale = 0.8;
constexpr double k_remote_gain_scale = 0.7;
constexpr double k_chaingun_cue_share = 0.6;
constexpr double k_chaingun_cue_margin_ms = 0.01;
constexpr double k_explosion_reference_load = 500.0;
constexpr double k_explosion_base_gain_explosive = 1.3;
constexpr double k_explosion_base_gain_impulse = 0.45;
constexpr double k_explosion_base_gain_shock = 0.95;
constexpr double k_explosion_load_share = 0.05;
constexpr double k_explosion_crack_hz = 1500.0;
constexpr double k_mine_alert_scale = 1.5;
constexpr double k_mine_armed_hz = 740.0;
constexpr double k_kill_ratio = 0.75;
constexpr double k_duo_ratio = 32.0;
constexpr double k_midair_ratio = 48.0;
constexpr double k_blocked_ratio = 0.5;

/// \brief One sine/other layer with the most used fields set.
SynthLayer tone(Waveform wave, double start_hz, double end_hz, double sweep_ms, double decay_ms,
                double gain = 1.0, double attack_ms = 2.0) {
    SynthLayer layer;
    layer.wave = wave;
    layer.start_hz = start_hz;
    layer.end_hz = end_hz;
    layer.sweep_ms = sweep_ms;
    layer.attack_ms = attack_ms;
    layer.decay_ms = decay_ms;
    layer.gain = gain;
    return layer;
}

/// \brief A noise layer through `filter` whose cutoff glides `from_hz` -> `to_hz`.
SynthLayer noise(FilterKind filter, double from_hz, double to_hz, double sweep_ms, double decay_ms,
                 double gain = 1.0, double q = 0.707, double attack_ms = 1.0) {
    SynthLayer layer = tone(Waveform::k_noise, from_hz, to_hz, sweep_ms, decay_ms, gain, attack_ms);
    layer.filter = filter;
    layer.filter_q = q;
    return layer;
}

/// \brief `layer` through a fixed `filter` at `hz`.
SynthLayer filtered(SynthLayer layer, FilterKind filter, double hz, double q = 0.707) {
    layer.filter = filter;
    layer.filter_hz = hz;
    layer.filter_q = q;
    return layer;
}

/// \brief Every frequency of `recipe` (layer glides, fixed cutoffs, nominal) times `factor`.
void scaleFrequencies(SynthRecipe* recipe, double factor) {
    for (SynthLayer& layer : recipe->layers) {
        layer.start_hz *= factor;
        layer.end_hz *= factor;
        layer.filter_hz *= factor;
    }
    recipe->nominal_hz *= factor;
}

/// \brief The size factor of a sized family member (s 1, m 0.84, l 0.71).
double sizeOf(WeaponType small, WeaponType w) {
    auto const step = static_cast<int>(w) - static_cast<int>(small);
    if (step == 1) return k_size_m;
    if (step == 2) return k_size_l;
    return 1.0;
}

/// \brief Applies the size law of the sized family starting at `small` to `recipe`.
SynthRecipe sized(SynthRecipe recipe, WeaponType small, WeaponType w) {
    scaleFrequencies(&recipe, sizeOf(small, w));
    return recipe;
}

/// \brief Whether `w` is `small` or one of the two next sizes of its sized family.
bool inFamily(WeaponType small, WeaponType w) {
    auto const step = static_cast<int>(w) - static_cast<int>(small);
    return step >= 0 && step <= 2;
}

/// \brief The pistol fire cue (the protector reuses it pitched up).
SynthRecipe pistolFire() {
    return SynthRecipe{{noise(FilterKind::k_bandpass, 2200.0, 2200.0, 0.0, 70.0, 0.9, 1.5),
                        tone(Waveform::k_sine, 900.0, 300.0, 15.0, 15.0, 0.8, 1.0)},
                       0.25,
                       900.0};
}

/// \brief The revolver fire cue: the pistol's, every frequency times k_heavy_bullet_pitch, plus a
///   low thump layer.
SynthRecipe revolverFire() {
    SynthRecipe recipe = pistolFire();
    scaleFrequencies(&recipe, k_heavy_bullet_pitch);
    recipe.layers.push_back(tone(Waveform::k_sine, 160.0, 80.0, 60.0, 90.0, 0.5));
    recipe.gain = 0.27;
    return recipe;
}

/// \brief The chaingun fire cue of size `w`, 0.6 x its cooldown long at most.
SynthRecipe chaingunFire(WeaponType w) {
    double const cooldown_ms =
        static_cast<double>(weapon::describe(w).cooldown.numerical_value_in(ns)) / 1e6;
    double const total_ms = k_chaingun_cue_share * cooldown_ms - k_chaingun_cue_margin_ms;
    double const click_ms = std::min(4.0, total_ms);
    SynthRecipe recipe{
        {tone(Waveform::k_sine, 160.0, 55.0, total_ms, total_ms - 0.5, 1.0, 0.5),
         noise(FilterKind::k_lowpass, 2500.0, 800.0, click_ms, click_ms - 0.2, 0.35, 0.707, 0.3)},
        0.32,
        160.0};
    return sized(std::move(recipe), WeaponType::k_chaingun_s, w);
}

/// \brief The impaler family's fire cue at size s.
SynthRecipe impalerFire() {
    return SynthRecipe{{tone(Waveform::k_sine, 1100.0, 600.0, 35.0, 35.0, 0.8, 1.0),
                        filtered(tone(Waveform::k_saw, 1100.0, 1100.0, 0.0, 60.0, 0.3),
                                 FilterKind::k_lowpass, 2000.0)},
                       0.24,
                       1100.0};
}

/// \brief The imploder family's fire cue at size s: the impaler's plus a low thump.
SynthRecipe imploderFire() {
    SynthRecipe recipe = impalerFire();
    recipe.layers.push_back(tone(Waveform::k_sine, 220.0, 220.0, 0.0, 80.0, 0.5));
    return recipe;
}

/// \brief `recipe` at the side-arm size, one step above s.
SynthRecipe sideArmSized(SynthRecipe recipe) {
    scaleFrequencies(&recipe, k_size_sa);
    return recipe;
}

/// \brief The k_fire cue of `w` by weapon family (local timbre).
SynthRecipe fireRecipe(WeaponType w) {
    if (inFamily(WeaponType::k_chaingun_s, w)) return chaingunFire(w);
    if (inFamily(WeaponType::k_disc_launcher_s, w)) {
        return sized(
            SynthRecipe{{tone(Waveform::k_sine, 340.0, 220.0, 140.0, 140.0, 0.9),
                         noise(FilterKind::k_bandpass, 1000.0, 600.0, 140.0, 140.0, 0.5, 1.2)},
                        0.28,
                        340.0},
            WeaponType::k_disc_launcher_s, w);
    }
    if (inFamily(WeaponType::k_shuriken_launcher_s, w)) {
        SynthLayer metal = tone(Waveform::k_triangle, 680.0, 520.0, 90.0, 90.0, 0.9, 1.0);
        metal.fm_ratio = 3.5;
        metal.fm_index = 1.6;
        return sized(SynthRecipe{{metal}, 0.26, 680.0}, WeaponType::k_shuriken_launcher_s, w);
    }
    if (inFamily(WeaponType::k_impaler_s, w)) {
        return sized(impalerFire(), WeaponType::k_impaler_s, w);
    }
    if (inFamily(WeaponType::k_imploder_s, w)) {
        return sized(imploderFire(), WeaponType::k_imploder_s, w);
    }
    if (inFamily(WeaponType::k_grenade_launcher_s, w)) {
        return sized(SynthRecipe{{tone(Waveform::k_sine, 240.0, 140.0, 80.0, 80.0, 0.9, 3.0),
                                  noise(FilterKind::k_lowpass, 800.0, 800.0, 0.0, 80.0, 0.4)},
                                 0.26,
                                 240.0},
                     WeaponType::k_grenade_launcher_s, w);
    }
    if (weapon::isArmThrowable(w) || w == WeaponType::k_flag_throw) {
        return SynthRecipe{
            {noise(FilterKind::k_lowpass, 500.0, 500.0, 0.0, 80.0, 1.0, 0.707, 8.0)}, 0.3, 500.0};
    }
    switch (w) {
        case WeaponType::k_pistol:
            return pistolFire();
        case WeaponType::k_revolver:
            return revolverFire();
        case WeaponType::k_shotgun:
            return SynthRecipe{{noise(FilterKind::k_lowpass, 1500.0, 1500.0, 0.0, 160.0, 1.0),
                                tone(Waveform::k_sine, 90.0, 50.0, 120.0, 160.0, 0.7)},
                               0.3,
                               90.0};
        case WeaponType::k_thumper:
            return SynthRecipe{{tone(Waveform::k_sine, 180.0, 70.0, 120.0, 120.0, 0.9, 3.0),
                                noise(FilterKind::k_lowpass, 600.0, 600.0, 0.0, 100.0, 0.4)},
                               0.3,
                               180.0};
        case WeaponType::k_ball_launcher:
            return SynthRecipe{
                {tone(Waveform::k_sine, 520.0, 880.0, 90.0, 90.0, 0.9)}, 0.25, 520.0};
        case WeaponType::k_impaler_xs:
            return sideArmSized(impalerFire());
        case WeaponType::k_imploder_xs:
            return sideArmSized(imploderFire());
        case WeaponType::k_mortar:
            return SynthRecipe{{tone(Waveform::k_sine, 120.0, 60.0, 200.0, 200.0, 0.9, 4.0),
                                noise(FilterKind::k_lowpass, 400.0, 400.0, 0.0, 300.0, 0.5)},
                               0.32,
                               120.0};
        case WeaponType::k_boom_blaster:
            return SynthRecipe{{tone(Waveform::k_sine, 60.0, 60.0, 350.0, 350.0, 1.0, 4.0),
                                noise(FilterKind::k_lowpass, 300.0, 300.0, 0.0, 400.0, 0.6)},
                               0.55,
                               60.0};
        case WeaponType::k_railgun:
            return SynthRecipe{{filtered(tone(Waveform::k_saw, 1600.0, 1600.0, 0.0, 120.0, 0.4),
                                         FilterKind::k_bandpass, 1600.0, 2.0),
                                noise(FilterKind::k_highpass, 4000.0, 4000.0, 0.0, 20.0, 0.6),
                                tone(Waveform::k_sine, 3200.0, 800.0, 120.0, 120.0, 0.7, 1.0)},
                               0.3,
                               1600.0};
        case WeaponType::k_grapple:
            return SynthRecipe{
                {noise(FilterKind::k_bandpass, 1000.0, 3000.0, 60.0, 60.0, 1.0, 1.5)},
                0.25,
                2000.0};
        case WeaponType::k_marker:
            return SynthRecipe{{tone(Waveform::k_sine, 1500.0, 1500.0, 0.0, 40.0)}, 0.2, 1500.0};
        case WeaponType::k_protector: {
            SynthRecipe recipe = pistolFire();
            scaleFrequencies(&recipe, 1.2);
            return recipe;
        }
        default:
            return SynthRecipe{{tone(Waveform::k_sine, 880.0, 880.0, 0.0, 53.0, 1.0)}, 0.25, 880.0};
    }
}

/// \brief The k_explosion cue of `w` by payload, scaled by its blast load.
SynthRecipe explosionRecipe(WeaponType w) {
    double const scale =
        std::clamp(blastCentreHitpoints(w) / k_explosion_reference_load, 0.25, 2.5);
    double const pitch = 1.0 / std::sqrt(scale);
    double const length = 0.6 + 0.7 * scale;
    double const load_factor = (1.0 - k_explosion_load_share) + k_explosion_load_share * scale;
    SynthLayer const crack = noise(FilterKind::k_bandpass, k_explosion_crack_hz,
                                   k_explosion_crack_hz, 0.0, 100.0, 1.0, 0.9, 0.5);
    SynthRecipe recipe;
    switch (weapon::payload(w)) {
        case weapon::PayloadType::k_impulse:
            recipe =
                SynthRecipe{{tone(Waveform::k_sine, 90.0, 40.0, 200.0, 240.0, 1.0, 3.0),
                             noise(FilterKind::k_lowpass, 300.0, 300.0, 0.0, 200.0, 0.4), crack},
                            k_explosion_base_gain_impulse * load_factor,
                            90.0};
            break;
        case weapon::PayloadType::k_shock: {
            SynthLayer crackle = noise(FilterKind::k_highpass, 3000.0, 3000.0, 0.0, 200.0, 0.6);
            crackle.tremolo_hz = 40.0;
            crackle.tremolo_depth = 0.8;
            recipe = SynthRecipe{{crackle, tone(Waveform::k_saw, 220.0, 220.0, 0.0, 200.0, 0.4)},
                                 k_explosion_base_gain_shock * load_factor,
                                 220.0};
            break;
        }
        default:
            recipe =
                SynthRecipe{{noise(FilterKind::k_lowpass, 2000.0, 300.0, 220.0, 220.0, 0.8),
                             tone(Waveform::k_sine, 60.0, 35.0, 220.0, 220.0, 0.2, 3.0), crack},
                            k_explosion_base_gain_explosive * load_factor,
                            150.0};
            break;
    }
    for (SynthLayer& layer : recipe.layers) {
        layer.decay_ms *= length;
        layer.sweep_ms *= length;
    }
    scaleFrequencies(&recipe, pitch);
    return recipe;
}

/// \brief The k_bounce cue of `w`'s body, louder with `intensity` in [0, 1].
SynthRecipe bounceRecipe(WeaponType w, double intensity) {
    SynthRecipe recipe;
    switch (weapon::projectile(w)) {
        case weapon::ProjectileType::k_grenade:
        case weapon::ProjectileType::k_launcher_grenade:
            recipe =
                SynthRecipe{{tone(Waveform::k_sine, 420.0, 420.0, 0.0, 30.0, 0.8, 1.0),
                             noise(FilterKind::k_bandpass, 1200.0, 1200.0, 0.0, 50.0, 0.5, 1.5)},
                            0.25,
                            420.0};
            break;
        case weapon::ProjectileType::k_mine: {
            SynthLayer tink = tone(Waveform::k_sine, 1400.0, 1400.0, 0.0, 50.0, 0.8, 0.5);
            tink.fm_ratio = 1.41;
            tink.fm_index = 2.0;
            recipe = SynthRecipe{{tink}, 0.22, 1400.0};
            break;
        }
        case weapon::ProjectileType::k_ball:
            recipe = SynthRecipe{
                {tone(Waveform::k_sine, 600.0, 450.0, 120.0, 140.0, 0.9, 2.0)}, 0.25, 600.0};
            break;
        case weapon::ProjectileType::k_flag:
            recipe = SynthRecipe{
                {noise(FilterKind::k_lowpass, 250.0, 250.0, 0.0, 60.0, 1.0, 0.707, 3.0)},
                0.3,
                250.0};
            break;
        default:
            recipe = SynthRecipe{
                {tone(Waveform::k_sine, 900.0, 900.0, 0.0, 25.0, 0.8, 0.5)}, 0.2, 900.0};
            break;
    }
    recipe.gain *= 0.3 + 0.7 * intensity;
    return recipe;
}

/// \brief The thump: the local hit detection cue.
SynthRecipe hitLocalRecipe() {
    return SynthRecipe{{tone(Waveform::k_sine, 110.0, 55.0, 40.0, 140.0, 1.0, 1.0),
                        noise(FilterKind::k_lowpass, 200.0, 200.0, 0.0, 30.0, 0.5)},
                       0.45,
                       55.0};
}

/// \brief The pling: five octaves above the thump.
SynthRecipe hitConfirmedRecipe() {
    double const fundamental = hitLocalRecipe().nominal_hz * k_duo_ratio;
    return SynthRecipe{
        {tone(Waveform::k_sine, fundamental, fundamental, 0.0, 260.0, 1.0),
         tone(Waveform::k_sine, 2.0 * fundamental, 2.0 * fundamental, 0.0, 200.0, 0.3),
         tone(Waveform::k_sine, 3.0 * fundamental, 3.0 * fundamental, 0.0, 150.0, 0.1)},
        0.22,
        fundamental};
}

/// \brief The midair confirmation: a click (the "ka") and, 60 ms later, a bright ring (the
///   "tching") a fifth above the pling.
SynthRecipe hitMidairRecipe() {
    double const fundamental = hitLocalRecipe().nominal_hz * k_midair_ratio;
    SynthLayer ring = tone(Waveform::k_sine, fundamental, fundamental, 0.0, 420.0, 1.0, 1.0);
    ring.fm_ratio = 1.41;
    ring.fm_index = 0.5;
    ring.tremolo_hz = 11.0;
    ring.tremolo_depth = 0.2;
    SynthLayer partial =
        tone(Waveform::k_sine, 2.76 * fundamental, 2.76 * fundamental, 0.0, 260.0, 0.35);
    SynthLayer sheen = noise(FilterKind::k_highpass, 6000.0, 6000.0, 0.0, 90.0, 0.25);
    for (SynthLayer* layer : {&ring, &partial, &sheen}) layer->delay_ms = 60.0;
    return SynthRecipe{{noise(FilterKind::k_bandpass, 4000.0, 2500.0, 20.0, 30.0, 0.9, 1.5, 0.5),
                        filtered(tone(Waveform::k_square, 330.0, 220.0, 15.0, 25.0, 0.35),
                                 FilterKind::k_lowpass, 1500.0),
                        ring, partial, sheen},
                       0.26,
                       fundamental};
}

/// \brief The kill note: a rising two-note a fourth below the pling, then the pling's pitch.
SynthRecipe killRecipe() {
    double const fundamental = hitConfirmedRecipe().nominal_hz * k_kill_ratio;
    SynthLayer second =
        tone(Waveform::k_sine, fundamental * 4.0 / 3.0, fundamental * 4.0 / 3.0, 0.0, 160.0, 0.8);
    second.delay_ms = 80.0;
    return SynthRecipe{{tone(Waveform::k_sine, fundamental, fundamental, 0.0, 90.0, 1.0), second},
                       0.22,
                       fundamental};
}

/// \brief The blocked cue: a dull clack an octave below the pling.
SynthRecipe hitBlockedRecipe() {
    double const fundamental = hitConfirmedRecipe().nominal_hz * k_blocked_ratio;
    return SynthRecipe{{tone(Waveform::k_triangle, fundamental, fundamental, 0.0, 90.0, 1.0, 1.0),
                        noise(FilterKind::k_bandpass, 2500.0, 2500.0, 0.0, 25.0, 0.5, 1.5, 0.5)},
                       0.22,
                       fundamental};
}

/// \brief The buckler block cue: a falling energy ping over a short high-passed hiss.
SynthRecipe bucklerBlockRecipe() {
    SynthLayer ping = tone(Waveform::k_sine, 1800.0, 1200.0, 80.0, 220.0, 1.0, 1.0);
    ping.fm_ratio = 2.0;
    ping.fm_index = 0.8;
    return SynthRecipe{
        {ping, noise(FilterKind::k_highpass, 5000.0, 5000.0, 0.0, 40.0, 0.4)}, 0.3, 1800.0};
}

/// \brief The death cue: a heavy falling triangle over a low-passed thud.
SynthRecipe deathRecipe() {
    return SynthRecipe{{tone(Waveform::k_triangle, 300.0, 90.0, 450.0, 500.0, 1.0),
                        noise(FilterKind::k_lowpass, 400.0, 400.0, 0.0, 250.0, 0.3)},
                       0.35,
                       300.0};
}

/// \brief The hurt cue, louder, longer and brighter with `severity` in [0, 1].
SynthRecipe hurtRecipe(double severity) {
    double const length = 120.0 + 180.0 * severity;
    double const brightness = 600.0 + 1400.0 * severity;
    SynthRecipe recipe{{noise(FilterKind::k_lowpass, brightness, brightness, 0.0, length, 0.7),
                        tone(Waveform::k_sine, 160.0, 90.0, length, length, 0.8, 2.0)},
                       0.2 + 0.3 * severity,
                       160.0};
    if (severity > 0.5) {
        recipe.layers.push_back(
            tone(Waveform::k_sine, 880.0, 880.0, 0.0, length, (severity - 0.5) * 0.8, 3.0));
    }
    return recipe;
}

/// \brief The crash cue (environment or collision damage), same severity law as hurt.
SynthRecipe crashRecipe(double severity) {
    double const length = 120.0 + 180.0 * severity;
    double const brightness = 500.0 + 700.0 * severity;
    return SynthRecipe{
        {tone(Waveform::k_sine, 140.0, 60.0, length, length, 1.0, 3.0),
         noise(FilterKind::k_bandpass, brightness, brightness, 0.0, length * 0.7, 0.6, 1.0)},
        0.22 + 0.3 * severity,
        140.0};
}

/// \brief The rising flag-grab swoosh.
SynthRecipe flagGrabRecipe() {
    SynthLayer swoosh = noise(FilterKind::k_bandpass, 300.0, 3000.0, 350.0, 250.0, 1.0, 2.0, 40.0);
    swoosh.hold_ms = 60.0;
    return SynthRecipe{{swoosh}, 0.3, 300.0};
}

/// \brief The four-note flag-capture fanfare.
SynthRecipe flagCaptureRecipe() {
    constexpr double k_note_gap_ms = 110.0;
    std::vector<SynthLayer> layers;
    double const notes[] = {523.0, 659.0, 784.0, 1047.0};
    for (int i = 0; i < 4; ++i) {
        bool const last = i == 3;
        SynthLayer note = filtered(
            tone(Waveform::k_square, notes[i], notes[i], 0.0, last ? 400.0 : 100.0, 0.5, 3.0),
            FilterKind::k_lowpass, 3000.0);
        note.delay_ms = k_note_gap_ms * i;
        if (last) note.hold_ms = 200.0;
        layers.push_back(note);
    }
    SynthLayer body = tone(Waveform::k_triangle, 1047.0, 1047.0, 0.0, 400.0, 0.4, 3.0);
    body.delay_ms = k_note_gap_ms * 3.0;
    body.hold_ms = 200.0;
    layers.push_back(body);
    return SynthRecipe{std::move(layers), 0.22, 523.0};
}

/// \brief The own-flag alarm: two siren calls, each a square-wave rise then fall.
SynthRecipe flagAlarmRecipe() {
    constexpr double k_low_hz = 600.0;
    constexpr double k_high_hz = 1200.0;
    constexpr double k_glide_ms = 120.0;
    constexpr double k_call_gap_ms = 330.0;
    std::vector<SynthLayer> layers;
    for (int call = 0; call < 2; ++call) {
        double const start_ms = k_call_gap_ms * call;
        SynthLayer rise =
            filtered(tone(Waveform::k_square, k_low_hz, k_high_hz, k_glide_ms, 30.0, 1.0, 5.0),
                     FilterKind::k_lowpass, 3000.0);
        rise.hold_ms = 115.0;
        rise.delay_ms = start_ms;
        SynthLayer fall =
            filtered(tone(Waveform::k_square, k_high_hz, k_low_hz, k_glide_ms, 40.0, 1.0, 5.0),
                     FilterKind::k_lowpass, 3000.0);
        fall.hold_ms = 115.0;
        fall.delay_ms = start_ms + k_glide_ms;
        layers.push_back(rise);
        layers.push_back(fall);
    }
    return SynthRecipe{std::move(layers), 0.22, k_low_hz};
}

/// \brief `recipe` with every layer's start_hz and end_hz swapped.
SynthRecipe swapGlides(SynthRecipe recipe) {
    for (SynthLayer& layer : recipe.layers) std::swap(layer.start_hz, layer.end_hz);
    return recipe;
}

/// \brief Whether `kind` plays a duller variant for origin k_remote.
bool hasRemoteTimbre(SoundKind kind) {
    return kind == SoundKind::k_fire || kind == SoundKind::k_explosion ||
           kind == SoundKind::k_melee_swing || kind == SoundKind::k_bounce;
}

}  // namespace

SynthRecipe cueRecipe(SoundEvent const& event) {
    double const intensity = std::clamp(event.intensity, 0.0, 1.0);
    SynthRecipe recipe;
    switch (event.kind) {
        case SoundKind::k_fire:
            recipe = fireRecipe(event.weapon);
            break;
        case SoundKind::k_explosion:
            recipe = explosionRecipe(event.weapon);
            break;
        case SoundKind::k_melee_swing:
            recipe =
                SynthRecipe{{tone(Waveform::k_sine, 320.0, 320.0, 0.0, 58.0, 1.0),
                             tone(Waveform::k_sine, 160.0, 160.0, 0.0, 58.0, 0.05),
                             noise(FilterKind::k_none, 320.0, 320.0, 0.0, 58.0, 0.4, 0.707, 2.0)},
                            0.22,
                            320.0};
            break;
        case SoundKind::k_mine_armed:
            recipe =
                SynthRecipe{{tone(Waveform::k_sine, k_mine_armed_hz, k_mine_armed_hz, 0.0, 58.0)},
                            0.25,
                            k_mine_armed_hz};
            break;
        case SoundKind::k_mine_alert:
            recipe = SynthRecipe{{tone(Waveform::k_sine, k_mine_armed_hz * k_mine_alert_scale,
                                       k_mine_armed_hz * k_mine_alert_scale, 0.0, 58.0)},
                                 0.25,
                                 k_mine_armed_hz * k_mine_alert_scale};
            break;
        case SoundKind::k_bounce:
            recipe = bounceRecipe(event.weapon, intensity);
            break;
        case SoundKind::k_hit_local:
            recipe = hitLocalRecipe();
            break;
        case SoundKind::k_hit_confirmed:
            recipe = hitConfirmedRecipe();
            break;
        case SoundKind::k_hit_midair:
            recipe = hitMidairRecipe();
            break;
        case SoundKind::k_hurt:
            recipe = hurtRecipe(intensity);
            break;
        case SoundKind::k_crash:
            recipe = crashRecipe(intensity);
            break;
        case SoundKind::k_flag_grab:
            recipe = flagGrabRecipe();
            break;
        case SoundKind::k_flag_drop:
            recipe = swapGlides(flagGrabRecipe());
            break;
        case SoundKind::k_flag_capture:
            recipe = flagCaptureRecipe();
            break;
        case SoundKind::k_death:
            recipe = deathRecipe();
            break;
        case SoundKind::k_kill:
            recipe = killRecipe();
            break;
        case SoundKind::k_voice_line:
            break;
        case SoundKind::k_buckler_block:
            recipe = bucklerBlockRecipe();
            break;
        case SoundKind::k_hit_blocked:
            recipe = hitBlockedRecipe();
            break;
        case SoundKind::k_flag_alarm:
            recipe = flagAlarmRecipe();
            break;
    }
    if (event.origin == SoundOrigin::k_remote && hasRemoteTimbre(event.kind)) {
        scaleFrequencies(&recipe, k_remote_freq_scale);
        recipe.gain *= k_remote_gain_scale;
    }
    return recipe;
}

std::int64_t cueDurationNs(SoundEvent const& event) { return recipeDurationNs(cueRecipe(event)); }

bool isPositional(SoundEvent const& event, std::optional<std::uint64_t> listener_agent) {
    switch (event.kind) {
        case SoundKind::k_hit_local:
        case SoundKind::k_hit_confirmed:
        case SoundKind::k_hit_midair:
        case SoundKind::k_hit_blocked:
        case SoundKind::k_hurt:
        case SoundKind::k_crash:
        case SoundKind::k_flag_grab:
        case SoundKind::k_flag_drop:
        case SoundKind::k_flag_capture:
        case SoundKind::k_flag_alarm:
        case SoundKind::k_kill:
            return false;
        case SoundKind::k_death:
            return event.source_id.has_value() &&
                   !(listener_agent && *event.source_id == *listener_agent);
        case SoundKind::k_voice_line:
            return event.voice_placement == VoicePlacement::k_positional &&
                   event.source_id.has_value() &&
                   !(listener_agent && *event.source_id == *listener_agent);
        case SoundKind::k_fire:
        case SoundKind::k_melee_swing:
        case SoundKind::k_buckler_block:
            return !(event.source_id && listener_agent && *event.source_id == *listener_agent);
        default:
            return true;
    }
}

VoiceClass voiceClass(SoundKind kind) {
    switch (kind) {
        case SoundKind::k_bounce:
        case SoundKind::k_melee_swing:
        case SoundKind::k_buckler_block:
            return VoiceClass::k_impact;
        case SoundKind::k_fire:
            return VoiceClass::k_fire;
        case SoundKind::k_explosion:
            return VoiceClass::k_explosion;
        case SoundKind::k_mine_armed:
        case SoundKind::k_mine_alert:
        case SoundKind::k_death:
            return VoiceClass::k_alert;
        case SoundKind::k_hit_local:
        case SoundKind::k_hit_confirmed:
        case SoundKind::k_hit_midair:
        case SoundKind::k_hit_blocked:
        case SoundKind::k_hurt:
        case SoundKind::k_crash:
        case SoundKind::k_kill:
            return VoiceClass::k_feedback;
        case SoundKind::k_flag_grab:
        case SoundKind::k_flag_drop:
        case SoundKind::k_flag_capture:
        case SoundKind::k_flag_alarm:
        case SoundKind::k_voice_line:
            return VoiceClass::k_announcer;
    }
    return VoiceClass::k_impact;
}

bool hasFlyby(WeaponType weapon) {
    switch (weapon::projectile(weapon)) {
        case weapon::ProjectileType::k_bullet_light:
        case weapon::ProjectileType::k_bullet_heavy:
        case weapon::ProjectileType::k_disc:
        case weapon::ProjectileType::k_bolt:
        case weapon::ProjectileType::k_grenade:
        case weapon::ProjectileType::k_launcher_grenade:
        case weapon::ProjectileType::k_mortar_shell:
        case weapon::ProjectileType::k_ball:
            return true;
        default:
            return false;
    }
}

int spinRotorCount(WeaponType weapon) {
    switch (weapon) {
        case WeaponType::k_chaingun_s:
        case WeaponType::k_chaingun_m:
            return 1;
        case WeaponType::k_chaingun_l:
            return 2;
        default:
            return 0;
    }
}

}  // namespace unbound
