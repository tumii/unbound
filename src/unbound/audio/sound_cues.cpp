/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/audio/sound_cues.hpp"

#include <algorithm>
#include <cmath>
#include <optional>
#include <utility>
#include <vector>

#include "unbound/common/weapon/payload_type.hpp"
#include "unbound/common/weapon/projectile_type.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/damage.hpp"

namespace unbound {

namespace {

using weapon::WeaponType;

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

/// \brief Whether `w` is `small` or one of the two next sizes of its sized family.
bool inFamily(WeaponType small, WeaponType w) {
    auto const step = static_cast<int>(w) - static_cast<int>(small);
    return step >= 0 && step <= 2;
}

// The H-E-A-D scale: each family's small size plays A, medium E and large H (fourths down), the
// side-arm size D (a fourth up). Equal temperament: a fourth is 2^(5/12).
constexpr double k_fourth = 1.3348398541700344;
constexpr double k_note_a2 = 110.0;
constexpr double k_note_a3 = 220.0;
constexpr double k_note_a4 = 440.0;
constexpr double k_gain_kick = 0.315;
constexpr double k_gain_disc = 0.135;
constexpr double k_gain_shuriken = 0.328;
constexpr double k_gain_impaler = 0.074;
constexpr double k_gain_imploder = 0.046;
constexpr double k_gain_grenade_bass = 0.142;
constexpr double k_gain_thumper = 0.19;
constexpr double k_gain_big_tom = 0.212;
constexpr double k_gain_deep_bass = 0.419;

/// \brief The note of `w` in the sized family starting at `small`, whose small size plays
///   `small_hz`: a fourth lower per size step.
double familyNote(WeaponType small, WeaponType w, double small_hz) {
    auto const step = static_cast<int>(w) - static_cast<int>(small);
    if (step == 1) return small_hz / k_fourth;
    if (step == 2) return small_hz / (k_fourth * k_fourth);
    return small_hz;
}

SynthLayer pluckLayer(double hz, double damping, double decay_ms, double gain) {
    SynthLayer layer = tone(Waveform::k_pluck, hz, hz, 0.0, decay_ms, gain, 0.5);
    layer.pluck_damping = damping;
    return layer;
}

SynthLayer glidingLowpass(SynthLayer layer, double from_hz, double to_hz, double sweep_ms,
                          double q) {
    layer.filter = FilterKind::k_lowpass;
    layer.filter_hz = from_hz;
    layer.filter_end_hz = to_hz;
    layer.filter_sweep_ms = sweep_ms;
    layer.filter_q = q;
    return layer;
}

SynthLayer driven(SynthLayer layer, double drive) {
    layer.drive = drive;
    return layer;
}

/// \brief The chaingun's kick drum at `note`, 0.6 x its cooldown long at most.
SynthRecipe chaingunKick(WeaponType w, double note) {
    double const cooldown_ms =
        static_cast<double>(weapon::describe(w).cooldown.numerical_value_in(ns)) / 1e6;
    double const total_ms = k_chaingun_cue_share * cooldown_ms - k_chaingun_cue_margin_ms;
    return SynthRecipe{{tone(Waveform::k_sine, 3.0 * note, note, 25.0, total_ms - 0.5, 1.0, 0.5),
                        noise(FilterKind::k_lowpass, 3000.0, 3000.0, 0.0,
                              std::min(4.0, total_ms - 0.3), 0.35, 0.707, 0.3)},
                       k_gain_kick,
                       note};
}

/// \brief The disc launcher's distorted power chord on `note` (root, fifth, octave).
SynthRecipe discChord(double note) {
    auto string = [](double hz, double gain) {
        return glidingLowpass(driven(pluckLayer(hz, 0.6, 600.0, gain), 6.0), 3500.0, 1800.0, 300.0,
                              0.9);
    };
    return SynthRecipe{{string(note, 1.0), string(1.5 * note, 0.7), string(2.0 * note, 0.4),
                        noise(FilterKind::k_bandpass, 2500.0, 2500.0, 0.0, 15.0, 0.3, 1.2, 0.3)},
                       k_gain_disc,
                       note};
}

/// \brief The shuriken launcher's clean chorused guitar on `note`.
SynthRecipe shurikenChorus(double note) {
    auto string = [](double hz) {
        return filtered(pluckLayer(hz, 0.5, 500.0, 0.7), FilterKind::k_lowpass, 3500.0);
    };
    return SynthRecipe{{string(note * 1.004), string(note * 0.996)}, k_gain_shuriken, note};
}

/// \brief The impaler family's synth pluck on `note`: two detuned saws under a falling low-pass.
SynthRecipe impalerPluck(double note) {
    double const detune = std::pow(2.0, 8.0 / 1200.0);
    auto saw = [](double hz) {
        return glidingLowpass(tone(Waveform::k_saw, hz, hz, 0.0, 250.0, 0.6, 1.0), 5000.0, 600.0,
                              150.0, 2.0);
    };
    return SynthRecipe{{saw(note * detune), saw(note / detune)}, k_gain_impaler, note};
}

/// \brief The imploder family's brass stab on `note`: two driven saws under a rising low-pass.
SynthRecipe imploderBrass(double note) {
    auto saw = [](double hz) {
        SynthLayer layer = tone(Waveform::k_saw, hz, hz, 0.0, 200.0, 0.6, 8.0);
        layer.hold_ms = 50.0;
        return glidingLowpass(driven(layer, 2.0), 400.0, 3000.0, 60.0, 1.2);
    };
    return SynthRecipe{{saw(note), saw(note * 1.005)}, k_gain_imploder, note};
}

/// \brief The grenade launcher's (and the thumper's) gritty synth bass on `note`.
SynthRecipe grenadeBass(double note, double gain) {
    return SynthRecipe{
        {filtered(driven(tone(Waveform::k_square, note, note, 0.0, 250.0, 0.7, 1.0), 4.0),
                  FilterKind::k_lowpass, 700.0, 1.5),
         pluckLayer(note, 1.0, 120.0, 0.5),
         noise(FilterKind::k_bandpass, 2000.0, 2000.0, 0.0, 8.0, 0.25, 0.707, 0.3)},
        gain,
        note};
}

/// \brief The mortar's big tom on `note`.
SynthRecipe bigTom(double note) {
    return SynthRecipe{{tone(Waveform::k_sine, 1.6 * note, note, 120.0, 500.0, 1.0, 2.0),
                        noise(FilterKind::k_lowpass, 800.0, 800.0, 0.0, 60.0, 0.3, 0.707, 0.5)},
                       k_gain_big_tom,
                       note};
}

/// \brief The boom blaster's deep electronic bass on `note` (an 808).
SynthRecipe deepBass(double note) {
    return SynthRecipe{
        {driven(tone(Waveform::k_sine, 2.0 * note, note, 40.0, 700.0, 1.0, 2.0), 1.5)},
        k_gain_deep_bass,
        note};
}

/// \brief The remote variant of a local recipe: same notes, darker, quieter. Noise cutoffs
///   halve; a filtered tonal layer's cutoffs halve; an unfiltered tonal layer gets a low-pass at
///   twice its highest frequency; an unfiltered noise layer gets a low-pass at 4000 Hz.
void darken(SynthRecipe* recipe) {
    for (SynthLayer& layer : recipe->layers) {
        if (layer.wave == Waveform::k_noise) {
            if (layer.filter == FilterKind::k_none) {
                layer.filter = FilterKind::k_lowpass;
                layer.start_hz = 4000.0;
                layer.end_hz = 4000.0;
            } else {
                layer.start_hz *= 0.5;
                layer.end_hz *= 0.5;
            }
            continue;
        }
        if (layer.filter == FilterKind::k_none) {
            layer.filter = FilterKind::k_lowpass;
            layer.filter_hz = 2.0 * std::max(layer.start_hz, layer.end_hz);
            layer.filter_q = 0.707;
            continue;
        }
        layer.filter_hz *= 0.5;
        layer.filter_end_hz *= 0.5;
    }
    recipe->gain *= k_remote_gain_scale;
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

/// \brief The k_fire cue of `w` by weapon family (local timbre).
SynthRecipe fireRecipe(WeaponType w) {
    if (inFamily(WeaponType::k_chaingun_s, w)) {
        return chaingunKick(w, familyNote(WeaponType::k_chaingun_s, w, k_note_a2));
    }
    if (inFamily(WeaponType::k_disc_launcher_s, w)) {
        return discChord(familyNote(WeaponType::k_disc_launcher_s, w, k_note_a3));
    }
    if (inFamily(WeaponType::k_shuriken_launcher_s, w)) {
        return shurikenChorus(familyNote(WeaponType::k_shuriken_launcher_s, w, k_note_a3));
    }
    if (inFamily(WeaponType::k_impaler_s, w)) {
        return impalerPluck(familyNote(WeaponType::k_impaler_s, w, k_note_a4));
    }
    if (inFamily(WeaponType::k_imploder_s, w)) {
        return imploderBrass(familyNote(WeaponType::k_imploder_s, w, k_note_a4));
    }
    if (inFamily(WeaponType::k_grenade_launcher_s, w)) {
        return grenadeBass(familyNote(WeaponType::k_grenade_launcher_s, w, k_note_a2),
                           k_gain_grenade_bass);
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
            return grenadeBass(k_note_a2 * k_fourth, k_gain_thumper);
        case WeaponType::k_ball_launcher:
            return SynthRecipe{
                {tone(Waveform::k_sine, 520.0, 880.0, 90.0, 90.0, 0.9)}, 0.25, 520.0};
        case WeaponType::k_impaler_xs:
            return impalerPluck(k_note_a4 * k_fourth);
        case WeaponType::k_imploder_xs:
            return imploderBrass(k_note_a4 * k_fourth);
        case WeaponType::k_mortar:
            return bigTom(k_note_a2 / k_fourth);
        case WeaponType::k_boom_blaster:
            return deepBass(k_note_a2 / (2.0 * k_fourth));
        case WeaponType::k_railgun: {
            double const note = k_note_a4 * std::pow(2.0, 7.0 / 12.0);
            SynthLayer violin = tone(Waveform::k_saw, note, note, 0.0, 400.0, 1.0, 5.0);
            violin.hold_ms = 150.0;
            violin.vibrato_hz = 6.0;
            violin.vibrato_cents = 30.0;
            violin.filter = FilterKind::k_lowpass;
            violin.filter_hz = 6000.0;
            violin.filter_end_hz = 2500.0;
            violin.filter_sweep_ms = 150.0;
            violin.filter_q = 1.0;
            SynthLayer detuned = violin;
            detuned.start_hz = note * 0.997;
            detuned.end_hz = note * 0.997;
            detuned.gain = 0.6;
            return SynthRecipe{
                {violin, detuned,
                 noise(FilterKind::k_highpass, 4000.0, 4000.0, 0.0, 20.0, 0.4, 0.707, 0.3)},
                0.0936,
                note};
        }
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

constexpr double k_blast_gain_disc = 0.2694;
constexpr double k_blast_gain_grenade_bass = 0.6456;
constexpr double k_blast_gain_thumper = 0.4613;
constexpr double k_blast_gain_imploder = 0.1883;
constexpr double k_blast_gain_mortar = 0.4219;
constexpr double k_blast_gain_thrown_explosive = 0.2845;
constexpr double k_blast_gain_thrown_impulse = 0.6423;
constexpr double k_blast_gain_thrown_shock = 0.2869;
constexpr double k_blast_crash_hz = 1047.0;

/// \brief The crack on top of every musical blast: 1500 Hz band-passed noise, 100 ms.
SynthLayer blastCrack() {
    return noise(FilterKind::k_bandpass, k_explosion_crack_hz, k_explosion_crack_hz, 0.0, 100.0,
                 1.0, 0.9, 0.5);
}

/// \brief The disc launcher's blast for fire note `note`: the power chord an octave down, driven
///   plucks under a falling low-pass, a falling noise boom and the crack; nominal_hz `note / 2`.
SynthRecipe chordBlast(double note) {
    auto string = [](double hz, double gain) {
        return glidingLowpass(driven(pluckLayer(hz, 0.6, 1200.0, gain), 8.0), 2500.0, 600.0, 500.0,
                              0.9);
    };
    return SynthRecipe{
        {string(note * 0.5, 1.0), string(note * 0.75, 0.7), string(note, 0.4),
         noise(FilterKind::k_lowpass, 2000.0, 300.0, 300.0, 400.0, 0.6), blastCrack()},
        1.0,
        note * 0.5};
}

/// \brief The grenade launcher's (and thumper's) blast for fire note `note`: a driven pluck bass
///   an octave down, a falling sub sine and the crack; nominal_hz `note / 2`.
SynthRecipe bassBlast(double note) {
    return SynthRecipe{
        {glidingLowpass(driven(pluckLayer(note * 0.5, 1.0, 900.0, 1.0), 10.0), 800.0, 250.0, 500.0,
                        0.9),
         tone(Waveform::k_sine, note * 0.5, note * 0.25, 400.0, 800.0, 0.8, 2.0), blastCrack()},
        1.0,
        note * 0.5};
}

/// \brief The imploder's blast for fire note `note`: a driven brass stab an octave down held
///   150 ms, a falling noise boom and the crack; nominal_hz `note / 2`.
SynthRecipe brassBlast(double note) {
    auto saw = [](double hz) {
        SynthLayer layer = tone(Waveform::k_saw, hz, hz, 0.0, 600.0, 0.6, 8.0);
        layer.hold_ms = 150.0;
        return glidingLowpass(driven(layer, 3.0), 400.0, 2500.0, 80.0, 1.2);
    };
    return SynthRecipe{
        {saw(note * 0.5), saw(note * 0.5 * 1.005),
         noise(FilterKind::k_lowpass, 1500.0, 250.0, 300.0, 500.0, 0.6), blastCrack()},
        1.0,
        note * 0.5};
}

/// \brief The mortar's blast for fire note `note`: the big tom driven hard with its octave, a
///   held falling noise boom, a mid-band noise roar and the crack; nominal_hz `note / 2`.
SynthRecipe tomBlast(double note) {
    double const hz = note * 0.5;
    SynthLayer fundamental = tone(Waveform::k_sine, 1.6 * hz, hz, 150.0, 1100.0, 1.0, 2.0);
    fundamental.hold_ms = 120.0;
    SynthLayer octave = tone(Waveform::k_sine, 3.2 * hz, 2.0 * hz, 150.0, 700.0, 0.5, 2.0);
    octave.hold_ms = 80.0;
    return SynthRecipe{
        {driven(fundamental, 8.0), driven(octave, 4.0),
         noise(FilterKind::k_lowpass, 1500.0, 250.0, 500.0, 900.0, 0.8), blastCrack(),
         noise(FilterKind::k_bandpass, 500.0, 300.0, 600.0, 1000.0, 0.7, 0.8, 3.0)},
        1.0,
        hz};
}

/// \brief The shock payload's blast: a high-passed noise wash, an FM metal tone and the crack,
///   a crash cymbal; nominal_hz 1047.
SynthRecipe crashBlast() {
    SynthLayer metal =
        filtered(tone(Waveform::k_square, k_blast_crash_hz, k_blast_crash_hz, 0.0, 800.0, 0.3, 1.0),
                 FilterKind::k_highpass, 4000.0);
    metal.fm_ratio = 1.47;
    metal.fm_index = 4.0;
    return SynthRecipe{
        {noise(FilterKind::k_highpass, 3000.0, 3000.0, 0.0, 1200.0, 1.0), metal, blastCrack()},
        1.0,
        k_blast_crash_hz};
}

/// \brief The musical blast recipe of `w` with its family gain, or nullopt when `w` is not one of
///   the weapons that play their gun's instrument (disc, grenade launcher, thumper, imploder,
///   mortar, and the explosive, impulse and shock thrown and placed weapons).
std::optional<SynthRecipe> musicalBlast(WeaponType w) {
    auto with_gain = [](SynthRecipe recipe, double gain) {
        recipe.gain = gain;
        return recipe;
    };
    if (inFamily(WeaponType::k_disc_launcher_s, w)) {
        return with_gain(chordBlast(familyNote(WeaponType::k_disc_launcher_s, w, k_note_a3)),
                         k_blast_gain_disc);
    }
    if (inFamily(WeaponType::k_grenade_launcher_s, w)) {
        return with_gain(bassBlast(familyNote(WeaponType::k_grenade_launcher_s, w, k_note_a2)),
                         k_blast_gain_grenade_bass);
    }
    if (inFamily(WeaponType::k_imploder_s, w)) {
        return with_gain(brassBlast(familyNote(WeaponType::k_imploder_s, w, k_note_a4)),
                         k_blast_gain_imploder);
    }
    switch (w) {
        case WeaponType::k_thumper:
            return with_gain(bassBlast(k_note_a2 * k_fourth), k_blast_gain_thumper);
        case WeaponType::k_imploder_xs:
            return with_gain(brassBlast(k_note_a4 * k_fourth), k_blast_gain_imploder);
        case WeaponType::k_mortar:
            return with_gain(tomBlast(k_note_a2 / k_fourth), k_blast_gain_mortar);
        case WeaponType::k_grenade_impact_explosive:
        case WeaponType::k_grenade_bouncy_explosive:
        case WeaponType::k_grenade_sticky_explosive:
        case WeaponType::k_mine_explosive:
        case WeaponType::k_ground_mine_explosive:
            return with_gain(chordBlast(k_note_a3 / k_fourth), k_blast_gain_thrown_explosive);
        case WeaponType::k_grenade_impact_impulse:
        case WeaponType::k_grenade_bouncy_impulse:
        case WeaponType::k_grenade_sticky_impulse:
        case WeaponType::k_mine_impulse:
        case WeaponType::k_ground_mine_impulse:
            return with_gain(bassBlast(k_note_a2 / k_fourth), k_blast_gain_thrown_impulse);
        case WeaponType::k_grenade_impact_shock:
        case WeaponType::k_grenade_bouncy_shock:
        case WeaponType::k_grenade_sticky_shock:
        case WeaponType::k_mine_shock:
        case WeaponType::k_ground_mine_shock:
            return with_gain(crashBlast(), k_blast_gain_thrown_shock);
        default:
            return std::nullopt;
    }
}

/// \brief The k_explosion cue of `w`: its gun's instrument for the weapons of `musicalBlast`,
///   else a recipe by payload, scaled by its blast load.
SynthRecipe explosionRecipe(WeaponType w) {
    double const scale =
        std::clamp(blastCentreHitpoints(w) / k_explosion_reference_load, 0.25, 2.5);
    double const load_factor = (1.0 - k_explosion_load_share) + k_explosion_load_share * scale;
    if (std::optional<SynthRecipe> blast = musicalBlast(w)) {
        blast->gain *= load_factor;
        return *blast;
    }
    double const pitch = 1.0 / std::sqrt(scale);
    double const length = 0.6 + 0.7 * scale;
    SynthLayer const crack = blastCrack();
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
    if (event.origin == SoundOrigin::k_remote && hasRemoteTimbre(event.kind)) darken(&recipe);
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
