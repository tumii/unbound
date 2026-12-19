/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>
#include <optional>

#include "src/unbound/audio/sound_types.hpp"
#include "src/unbound/audio/synth.hpp"
#include "src/unbound/audio/voice_budget.hpp"
#include "unbound/common/weapon/weapon_type.hpp"

namespace unbound {

/// \brief The longest any cue may be (cueDurationNs never exceeds it); the reverse playback
///   window reaches this far back.
inline constexpr std::int64_t k_max_cue_duration_ns = 2'000'000'000;

/// \brief How much deeper the heavy bullet's sounds are than the light bullet's: the revolver's
///   fire cue and a k_bullet_heavy round's fly-by take the light pistol's frequencies times this
///   factor (0 < factor < 1).
inline constexpr double k_heavy_bullet_pitch = 0.7;

/// \brief The recipe of `event`.
/// \detail By kind:
///   - k_fire: by weapon family. Families: pistol (k_pistol); heavy pistol (k_revolver);
///     shotgun; ball launcher; chaingun (s, m, l); disc launcher (s, m, l); shuriken launcher
///     (s, m, l); impaler (impaler XS, s, m, l); imploder (imploder XS, s, m, l); grenade
///     launcher (thumper, s, m, l); mortar; boom blaster (played once per shot whatever its
///     pellet count); railgun; grapple; marker; protector; arm throw (every k_grenade_*,
///     k_mine_*, k_ground_mine_*, k_flag_throw); other (k_none, k_sword, k_shock_baton,
///     k_speed_lance, k_buckler). Recipes of two families differ.
///     The scale: in the chaingun, disc, shuriken, impaler, imploder and grenade-launcher
///     families the medium size's nominal_hz is the small's divided by 2^(5/12) (a fourth), the
///     large's the small's divided by 2^(10/12); the impaler XS, imploder XS and thumper are
///     their family's small nominal_hz times 2^(5/12). The small sizes play 110 Hz (chaingun,
///     grenade launcher), 220 Hz (disc, shuriken) and 440 Hz (impaler, imploder); the mortar
///     plays 110 / 2^(5/12) Hz and the boom blaster half the mortar's. Within one of these
///     families every size's recipe has the same layer count, the same wave, filter, filter_q,
///     filter_hz, filter_end_hz, drive and pluck_damping per layer, the same k_noise start_hz
///     and end_hz, and the same recipe gain (the thumper's gain is its own); each non-noise
///     layer's start_hz and end_hz divided by nominal_hz are equal across the sizes; envelope
///     times (every layer's delay_ms, attack_ms, hold_ms, decay_ms, sweep_ms and
///     filter_sweep_ms) are equal across the sizes except in the chaingun family, whose layers'
///     decay_ms follow the size's cooldown.
///     The heavy pistol's recipe is the pistol's with every layer's start_hz, end_hz and
///     filter_hz, and nominal_hz, times k_heavy_bullet_pitch, plus at least one further layer:
///     its nominal_hz is strictly below the pistol's for either origin, and it differs from
///     every other weapon's recipe. A chaingun's recipeDurationNs <= 0.6 x
///     weapon::describe(w).cooldown. The chaingun family's first layer is a k_sine whose
///     end_hz < start_hz (a falling thump), and every chaingun's nominal_hz is below the
///     pistol's (local origin).
///     The railgun's k_fire recipe (local origin) has nominal_hz = 440 x 2^(7/12) (E5); its
///     first two layers are k_saw with nonzero vibrato_hz and vibrato_cents and start_hz ==
///     end_hz, followed by a k_noise layer; its recipeDurationNs is below 1.3 s, the railgun
///     beam's hold, so the beam hum carries the sustained part.
///   - k_explosion: blast families, each its gun's instrument an octave down with one shared
///     crack layer: the disc launcher (s, m, l), the grenade
///     launcher (s, m, l, thumper), the imploder (XS, s, m, l) and the mortar each have
///     nominal_hz = half the weapon's local k_fire nominal_hz. The mortar's blast is the
///     loudest: its loudest 50 ms RMS (measured as in the loudness clause below) is at least
///     3 dB above that of the local-origin k_explosion cue of every other weapon w with
///     blastCentreHitpoints(w) > 0. Thrown and placed explosives
///     (k_grenade_impact_explosive, k_grenade_bouncy_explosive, k_grenade_sticky_explosive,
///     k_mine_explosive, k_ground_mine_explosive) play k_disc_launcher_m's blast recipe; the five
///     impulse ones play k_grenade_launcher_m's; in both cases only the recipe gain may differ.
///     The five shock ones share one recipe (a cymbal) that differs from every gun's blast.
///     The families and the shock recipe each carry the crack layer: a k_noise layer with
///     filter k_bandpass, start_hz = end_hz = 1500 and filter_q 0.9.
///     Within each blast family every member has the same layer count, per-layer wave, filter,
///     filter_q, filter_hz, filter_end_hz, drive, pluck_damping and envelope, the same
///     recipeDurationNs, each non-noise layer's start_hz and end_hz divided by nominal_hz equal
///     across members, and each k_noise layer's start_hz and end_hz equal across members; recipe
///     gain is non-decreasing in blastCentreHitpoints(weapon) (unbound/game/damage.hpp, the blast
///     load), and equal for equal load, within a family and within each thrown/placed payload,
///     except that the thumper's recipe gain is its own (it shares the grenade launcher's
///     structure, not its gain). Every other weapon by weapon::payload(weapon): explosive, impulse,
///     shock (others as explosive); within one of these payloads among the weapons outside the
///     families and the thrown and placed rows above, a larger blast load gives nominal_hz not
///     higher, duration not shorter and gain not lower. Loudness: for every weapon w with
///     blastCentreHitpoints(w) > 0, the local-origin k_explosion cue of w, rendered by renderRecipe
///     at 48 kHz and high-passed at 100 Hz (2nd order), has a loudest 50 ms RMS at least 2 dB above
///     that of the local-origin k_fire cue of every weapon, and its rendered peak stays below 0.95.
///   - k_melee_swing: fixed.
///   - k_mine_armed, k_mine_alert: fixed; alert nominal_hz = 1.5 x armed; neither equals the
///     nominal_hz of any k_fire recipe (every weapon, either origin).
///   - k_bounce: by weapon::projectile(weapon): grenade (k_grenade and k_launcher_grenade, one
///     recipe), mine, ball, flag, other (all differ); gain non-decreasing in intensity.
///   - k_hit_local, k_hit_confirmed: differ; confirmed nominal_hz = 32 x local nominal_hz (five
///     octaves, consonant when superimposed at zero offset); every k_hit_local layer's start_hz and
///     end_hz <= 8 x its nominal_hz, every k_hit_confirmed layer's >= its nominal_hz.
///   - k_hit_midair: differs from k_hit_local and k_hit_confirmed; nominal_hz = 1.5 x the
///     k_hit_confirmed nominal_hz; at least one layer with delay_ms == 0 (the "ka") and at least
///     one with delay_ms > 0 (the "tching"); recipeDurationNs greater than k_hit_confirmed's.
///   - k_hurt, k_crash: differ at every intensity; gain and recipeDurationNs non-decreasing in
///     intensity.
///   - k_flag_grab, k_flag_drop, k_flag_capture: drop equals grab with every layer's start_hz and
///     end_hz swapped.
///   - k_kill: differs from k_hit_local, k_hit_confirmed and k_hit_midair; nominal_hz = 0.75 x the
///     k_hit_confirmed nominal_hz; at least one layer with delay_ms == 0 and at least one with
///     delay_ms > 0 whose start_hz is above every delay-0 layer's start_hz (a rising two-note);
///     recipeDurationNs <= 500 ms.
///   - k_buckler_block: fixed (weapon, intensity and origin ignored); differs from every other
///     kind's recipe; at least one layer with end_hz < start_hz (falling);
///     recipeDurationNs <= 400 ms.
///   - k_hit_blocked: differs from k_hit_local, k_hit_confirmed, k_hit_midair and k_kill;
///     nominal_hz = 0.5 x the k_hit_confirmed nominal_hz; recipeDurationNs below
///     k_hit_confirmed's.
///   - k_flag_alarm: fixed (weapon, intensity and origin ignored); differs from every other
///     kind's recipe; at least two layers rising (end_hz > start_hz) and at least two falling
///     (end_hz < start_hz); two rising layers whose delay_ms differ by at least 250 (the second
///     call); 500 ms < recipeDurationNs <= 1000 ms.
///   - k_death: differs from every other kind's recipe; every layer's end_hz <= its start_hz and
///     at least one layer's end_hz < its start_hz (falling).
///   origin k_remote on k_fire, k_explosion, k_melee_swing, k_bounce: the k_local recipe with
///   the same nominal_hz and the same start_hz and end_hz on every non-noise layer, recipe gain
///   0.7 x the local's, and darker: a filtered k_noise layer's start_hz and end_hz halved, an
///   unfiltered k_noise layer low-passed with start_hz = end_hz = 4000, a filtered non-noise
///   layer's filter_hz and filter_end_hz halved, an unfiltered non-noise layer low-passed at
///   filter_hz = 2 x max(start_hz, end_hz), filter_q 0.707; every other field unchanged.
///   Every class occurs among these cues: k_melee_swing has an unfiltered k_noise layer, the
///   chaingun's kick is an unfiltered k_sine, and the disc launcher's chord is filtered
///   k_pluck layers (filtered k_noise layers occur in the explosions and the chaingun's click).
///   Origin is ignored for every other kind. intensity is clamped to
///   [0, 1] (so -1 equals 0, 2 equals 1) and ignored where it has no meaning; weapon is ignored
///   for kinds that do not name one. Every result has 1..k_max_synth_layers layers and
///   0 < recipeDurationNs <= k_max_cue_duration_ns. Pure.
/// \pre event.kind != SoundKind::k_voice_line (a sample has no recipe).
[[nodiscard]] SynthRecipe cueRecipe(SoundEvent const& event);

/// \brief recipeDurationNs(cueRecipe(event)). Pure.
/// \pre event.kind != SoundKind::k_voice_line (a sample has no recipe).
[[nodiscard]] std::int64_t cueDurationNs(SoundEvent const& event);

/// \brief Whether `event` is placed in the world.
/// \detail false for k_hit_local, k_hit_confirmed, k_hit_midair, k_hit_blocked, k_hurt, k_crash,
///   k_flag_grab, k_flag_drop, k_flag_capture, k_flag_alarm and k_kill; false for k_fire,
///   k_melee_swing, k_buckler_block and k_death whose source_id is set and equals `listener_agent`;
///   false for k_death without a source_id; true otherwise (origin plays no part). k_voice_line:
///   true exactly when voice_placement is k_positional, source_id is set and source_id !=
///   listener_agent. Pure.
[[nodiscard]] bool isPositional(SoundEvent const& event,
                                std::optional<std::uint64_t> listener_agent);

/// \brief k_bounce, k_melee_swing, k_buckler_block -> k_impact; k_fire -> k_fire; k_explosion ->
///   k_explosion; mine cues, k_death -> k_alert; hit duo, k_hit_midair, k_hit_blocked, k_hurt,
///   k_crash, k_kill -> k_feedback; flag cues (k_flag_grab, k_flag_drop, k_flag_capture,
///   k_flag_alarm), k_voice_line -> k_announcer.
[[nodiscard]] VoiceClass voiceClass(SoundKind kind);

/// \brief Whether rounds of `weapon` have a fly-by loop: true when weapon::projectile(weapon) is
///   a bullet (`weapon::isBullet`), k_disc, k_bolt, k_grenade, k_launcher_grenade (as k_grenade),
///   k_mortar_shell or k_ball; false otherwise.
[[nodiscard]] bool hasFlyby(weapon::WeaponType weapon);

/// \brief Spin rotors: 1 for k_chaingun_s and k_chaingun_m, 2 for k_chaingun_l, 0 otherwise.
[[nodiscard]] int spinRotorCount(weapon::WeaponType weapon);

}  // namespace unbound
