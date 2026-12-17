# PLAN-musical-fire-cues: the guns as instruments on the H-E-A-D scale

Status: ready
Pair: low
Backlog source: docs/backlog/improve-sound-effects.md (series `docs/plans/PLAN-RUNWAY-musical-sound-effects.md`, piece MS-2; branch `feature/musical-sound-effects`)
Concept sources: none (`guidance/` has no sound rows).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

Every main gun's shot becomes an instrument of one band, tuned so that a family's sizes play the notes H-E-A-D (large, medium, small, side arm), and the chaingun's whine becomes a low mechanical motor with a rattle.
A player tells the weapon by its instrument and its size by its note; the developer picked each instrument by ear (probes `musical-fire-1`, `-2`).

## Scope

- In: new `k_fire` recipes for the chaingun, disc, shuriken, impaler (with the wrist crossbow `k_impaler_xs`), imploder (with `k_imploder_xs`) and grenade-launcher families, the thumper, the mortar and the boom blaster; the remote rule "same note, darker, quieter" for `k_fire`, `k_explosion`, `k_melee_swing` and `k_bounce`; the `k_spin` loop's new voice; the `cueRecipe` and `LoopVoice` Doxygen.
- Out: pistol, revolver, shotgun, railgun, ball launcher, grapple, marker, protector, arm throws and melee keep today's `k_fire` recipes. Explosion recipes stay as they are (MS-3). The railgun beam hum is MS-5. No mixer, spatial, Doppler or volume change.

## Current state

- `src/unbound/audio/sound_cues.cpp` `fireRecipe`: families built from a small-size recipe and `sized()` (frequency factors s 1, m 0.84, l 0.71, side arm 1.19, applied to every frequency including filters); remote: `scaleFrequencies(×0.8)` and gain ×0.7 for `k_fire`, `k_explosion`, `k_melee_swing`, `k_bounce` (`hasRemoteTimbre`).
- `sound_cues.hpp` `cueRecipe` \detail states, among others: "within a sized family nominal_hz strictly falls s > m > l", the impaler XS clause ("the wrist crossbow is the family's s recipe with each layer's start_hz, end_hz and filter_hz, and nominal_hz, scaled by one common factor above 1"), the chaingun clauses (duration ≤ 0.6 × cooldown, first layer a falling `k_sine`, nominal below the pistol's), the boom blaster "the loudest fire cue, played once per shot", and "origin k_remote …: nominal_hz and gain strictly below the k_local recipe's".
- `src/unbound/audio/voice.{hpp,cpp}` `LoopVoice` `k_spin`: per rotor a saw at `spinBaseHz` (330 / 260 / 220 Hz for S / M / L) × (0.25 + 0.75 × level) through a 1500 Hz low-pass, gain 0.12 × level; L has a second rotor detuned ×1.03.
- The synth (`synth.hpp`) has `k_pluck`, `drive`, `filter_end_hz`/`filter_sweep_ms`, `vibrato_*`, eight layers (MS-1).
- Tests that encode the clauses this plan rewrites (probe `musical-fire-3`): `sound_cues_test.cc` `RemoteIsLowerAndQuieterForTheFourWorldKinds` and `ImpalerXssAreTheirFamilysSmallRecipeScaledByOneCommonFactor`. Every other test in `src/unbound/audio` and `//tools/cue_board` passes with this plan's code unchanged.
- Playtest P-AUD-03 (chaingun spin-up: "L two slightly beating rotors … a fast minigun rattle") and P-AUD-11 (chaingun "a deep, punchy brrrt of falling thumps … remote fire duller and quieter") describe today's chaingun.

## Design

One module (`src/unbound/audio`), four files: `sound_cues.hpp`, `sound_cues.cpp`, `voice.hpp`, `voice.cpp`. No BUILD change.

**The code is the probe's.** `probes/musical-fire-3/probe.patch` (BASE `0825a6a84`; in the main checkout at `/ai/unbound/probes/musical-fire-3/`) holds this plan's production change verbatim in its step-B hunks of `sound_cues.cpp`, `voice.hpp` and `voice.cpp`; its hunks in `sound_cues_test.cc` (the `MusicalProbe` print test) are not part of this plan. Apply those hunks, then write the Doxygen below. What the code does:

Scale: equal temperament, a fourth `k_fourth = 2^(5/12)`. A family's small size plays its small note; medium `/k_fourth`, large `/k_fourth²`; the side-arm size `×k_fourth` (`familyNote`).

| Weapons | Instrument (probe pick) | Small note | Layers | Recipe gain |
|---|---|---|---|---|
| chaingun S/M/L | kick: sine 3n→n over 25 ms, 0.5 ms attack, decay to fill 0.6 × cooldown − 0.01 ms; low-passed 3000 Hz click ≤ 4 ms | A2 110 | 2 | 0.315 |
| disc S/M/L | power chord: three plucks (n, 1.5n, 2n; gains 1, 0.7, 0.4), damping 0.6, decay 600, drive 6, low-pass 3500→1800 Hz over 300 ms q 0.9; band-passed 2500 Hz pick click 15 ms | A3 220 | 4 | 0.135 |
| shuriken S/M/L | chorus: plucks n×1.004 and n×0.996, damping 0.5, decay 500, gain 0.7, low-pass 3500 | A3 220 | 2 | 0.328 |
| impaler S/M/L, XS | synth pluck: saws n×2^(±8/1200), attack 1, decay 250, gain 0.6, low-pass 5000→600 over 150 q 2 | A4 440 (XS D5) | 2 | 0.074 |
| imploder S/M/L, XS | brass stab: saws n and n×1.005, attack 8, hold 50, decay 200, gain 0.6, drive 2, low-pass 400→3000 over 60 q 1.2 | A4 440 (XS D5) | 2 | 0.046 |
| grenade launcher S/M/L, thumper | grit bass: square n, decay 250, gain 0.7, drive 4, low-pass 700 q 1.5; pluck n damping 1 decay 120 gain 0.5; band-passed 2000 Hz click 8 ms | A2 110 (thumper D3) | 3 | 0.142 (thumper 0.19) |
| mortar | big tom: sine 1.6n→n over 120, decay 500; low-passed 800 Hz noise 60 ms | E2 (= 110/k_fourth) | 2 | 0.212 |
| boom blaster | 808: sine 2n→n over 40, decay 700, drive 1.5 | E1 (= E2/2) | 1 | 0.419 |

Gains are the probe's level match to today's cue of the same weapon (loudest 50 ms RMS), one value per family.

Remote (`darken`, replacing the ×0.8 pitch drop): for `k_fire`, `k_explosion`, `k_melee_swing`, `k_bounce` with origin `k_remote`, every layer of the local recipe is changed so: a `k_noise` layer with a filter halves `start_hz` and `end_hz` (its cutoff glide); a `k_noise` layer without a filter gets `k_lowpass` with `start_hz = end_hz = 4000`; any other layer with a filter halves `filter_hz` and `filter_end_hz`; any other layer without a filter gets `k_lowpass` at `filter_hz = 2 × max(start_hz, end_hz)`, q 0.707. Oscillator frequencies and `nominal_hz` stay; recipe gain × 0.7.

Spin loop (`k_spin`), per rotor: rate = (0.25 + 0.75 × level) × detune × pitch factor; a motor saw at `motor_hz × rate` through a 250 Hz low-pass (q 0.9), share 0.8; a rattle of clicks at `barrel_pass_hz × rate` (each click restarts a 4 ms exponential decay on per-rotor LCG noise through a 900 Hz low-pass), share 0.4; sum × 0.143 × level. Voicing (motor Hz, barrel passes per second at full spin): S 70 / 36 (3 barrels × 12 rev/s), M 55 / 40 (5 × 8), L 45 / 28 (4 × 7) with the second rotor detuned ×1.03 as today. Spin targets, smoothing, finishing and rotor counts are unchanged.

Measured on the change (probe `musical-fire-3`, BASE `0825a6a84`, test metric `loudestWindowDb`): the loudest shot is the boom blaster at −20.14 dB (today −20.26), the quietest blast −17.40 dB, so every blast stays 2.74 dB above every shot (today 2.86); the largest local fire peak is 0.415 (boom blaster); no failures besides the two rewritten clauses. Sanity: the baseline run reproduced today's margin and today's disc nominal 340 Hz.

### Public API sketch

No signature changes. Doxygen changes:

```cpp
// sound_cues.hpp, cueRecipe \detail, the k_fire item becomes:
///   - k_fire: by weapon family. Families: pistol (k_pistol); heavy pistol (k_revolver);
///     shotgun; ball launcher; chaingun (s, m, l); disc launcher (s, m, l); shuriken launcher
///     (s, m, l); impaler (impaler XS, s, m, l); imploder (imploder XS, s, m, l); grenade
///     launcher (thumper, s, m, l); mortar; boom blaster (played once per shot whatever its
///     pellet count); railgun; grapple; marker; protector; arm throw (every k_grenade_*,
///     k_mine_*, k_ground_mine_*, k_flag_throw); other (k_none, k_sword, k_shock_baton,
///     k_speed_lance, k_buckler). Recipes of two families differ.
///     The scale: in the chaingun, disc, shuriken, impaler, imploder and grenade-launcher
///     families the medium size's nominal_hz is the small's divided by 2^(5/12) (a fourth), the
///     large's the small's divided by 2^(10/12); the impaler XS, imploder XS and thumper are their
///     family's small nominal_hz times 2^(5/12). The small sizes play 110 Hz (chaingun, grenade
///     launcher), 220 Hz (disc, shuriken) and 440 Hz (impaler, imploder); the mortar plays
///     110 / 2^(5/12) Hz and the boom blaster half the mortar's. Within one of these families
///     every size's recipe has the same layer count, the same wave, filter, filter_q, filter_hz,
///     filter_end_hz, drive and pluck_damping per layer, the same k_noise start_hz and end_hz,
///     and the same recipe gain (the thumper's gain is its own); each non-noise layer's start_hz
///     and end_hz divided by nominal_hz are equal across the sizes; envelope times are equal
///     across the sizes except in the chaingun family.
///     The heavy pistol's recipe is the pistol's with every layer's start_hz, end_hz and
///     filter_hz, and nominal_hz, times k_heavy_bullet_pitch, plus at least one further layer:
///     its nominal_hz is strictly below the pistol's for either origin, and it differs from
///     every other weapon's recipe. A chaingun's recipeDurationNs <= 0.6 x
///     weapon::describe(w).cooldown. The chaingun family's first layer is a k_sine whose
///     end_hz < start_hz (a falling thump), and every chaingun's nominal_hz is below the
///     pistol's.
// ... and the remote sentence becomes:
///   origin k_remote on k_fire, k_explosion, k_melee_swing, k_bounce: the k_local recipe with
///   the same nominal_hz and the same start_hz and end_hz on every non-noise layer, recipe gain
///   0.7 x the local's, and darker: a filtered k_noise layer's start_hz and end_hz halved, an
///   unfiltered k_noise layer low-passed with start_hz = end_hz = 4000, a filtered non-noise
///   layer's filter_hz and filter_end_hz halved, an unfiltered non-noise layer low-passed at
///   filter_hz = 2 x max(start_hz, end_hz), filter_q 0.707; every other field unchanged.
///   Origin is ignored for every other kind.

// voice.hpp, LoopVoice \detail, the k_spin sentence gains:
///   A k_spin rotor sounds as a low-passed motor tone and a rattle of short clicks at the
///   barrel-pass rate; both rates and the rotor's gain rise with spinLevel(i); a rotor at
///   level 0 is silent.
```

### Blast radius

`sound_cues.hpp` and `voice.hpp` are in `//src/unbound/audio:sound` (83 dependents; Doxygen and private members only, so they recompile but no API moves). Four files, one module, about 25 coder turns.

### Derived data

None in code (no table, wire, record or kernel change). The cue board's fire files change with the recipes, as intended. Replays play the new sounds.

## Acceptance criteria

- `sound_cues.cpp`, `voice.hpp` and `voice.cpp` match the step-B hunks of `probes/musical-fire-3/probe.patch` for those files (whitespace and comments aside); `sound_cues_test.cc` carries no `MusicalProbe` test.
- `sound_cues.hpp` and `voice.hpp` carry the Doxygen of the sketch; the old impaler XS "common factor" clause and the "nominal_hz and gain strictly below" remote clause are gone.
- `bazel test //src/unbound/audio:all //tools/cue_board:all` passes after the tester's rewrite of the two clauses' tests.

## Test contract

`cueRecipe`, k_fire (rewrite `ImpalerXssAreTheirFamilysSmallRecipeScaledByOneCommonFactor` into the family-scale relations):
- For each of the six families: nominal_hz ratios m/s = 2^(−5/12) and l/s = 2^(−10/12) within 1e−9 relative; XS/s (impaler, imploder) and thumper/grenade_launcher_s = 2^(5/12).
- Small notes: chaingun_s and grenade_launcher_s 110, disc_s and shuriken_s 220, impaler_s and imploder_s 440 (within 1e−9); mortar = 110 / 2^(5/12); boom blaster = mortar / 2.
- Within each family (including XS and thumper): equal layer count and per-layer wave, filter, filter_q, filter_hz, filter_end_hz, drive, pluck_damping; equal k_noise start/end; equal recipe gain except the thumper; non-noise start_hz/nominal and end_hz/nominal equal across sizes; envelope fields equal except the chaingun family.
- Unchanged clauses keep their tests: families differ, chaingun duration, falling first sine, below the pistol, heavy pistol, mine tones miss every fire nominal, every cue well formed.
`cueRecipe`, remote (rewrite `RemoteIsLowerAndQuieterForTheFourWorldKinds`): for every weapon and each of the four kinds: nominal_hz equal, gain = 0.7 × local (1e−12), every layer per the sketch's darkening rules (classes: filtered noise, unfiltered noise, filtered tonal, unfiltered tonal; `k_melee_swing` has an unfiltered noise layer, the chaingun kick an unfiltered sine, the disc chord filtered plucks); every other kind identical for both origins.
Loudness (existing tests, unchanged): every blasting explosion ≥ 2 dB above every shot, every explosion peak < 0.95.
`LoopVoice` k_spin: existing spin tests unchanged; add: a k_spin voice of each chaingun at target level 1 renders non-silent output after 50 ms; at level 0 it renders exactly zero.
Do not test: the table's gains, filter frequencies, click rates or exact samples.
Smoke: `buildCueBoard` (cue board) still produces every file, and `fire_disc_launcher_m_local.wav` equals the new recipe's render (the board test does this today).

## Playtest steps

Held for the merge into `main` (PLAYTEST.md is over its cap), with P-AUD-22. Supersede P-AUD-03 and P-AUD-11.

- P-AUD-23 Chaingun as a drum: headphones, default volumes, `./play --host`, testbed, a heavy with chaingun L, then a medium with M, then a light with S. Hold fire at a wall for 3 s, release, repeat; then let a bot fire a chaingun at you from 20 m. Correct: the spin-up is a low motor hum with a mechanical "krrr" rattle that speeds up with the barrels (~0.75 s L, ~0.5 s M, ~0.25 s S), never a whine; the first shot comes where it reaches full; each shot is a short kick-drum punch, L deepest, S tightest; the bot's chaingun has the same notes, darker and quieter. Wrong: a whine or a high saw tone during the spin, or shots that sound like clicks. Over-corrected: the rattle or kick masks disc shots and explosions at 20 m.
- P-AUD-24 The band: same settings, `bots = 6`, `game_mode = tdm`. Fire each of disc S/M/L, shuriken S/M/L, impaler S/M/L and the wrist crossbow, imploder S/M/L/XS, grenade launcher S/M/L and the thumper, mortar, boom blaster at a wall, then listen to bots using them from 20–40 m. Correct: disc a distorted guitar power chord, shuriken a clean chorused guitar, impaler a synth pluck, imploder a short brass stab, grenade launcher a gritty synth bass, mortar a big tom, boom blaster a deep 808; within a family the large plays lowest and each smaller size a fourth higher; bots' shots keep their notes, darker and quieter, from their side. Wrong: two families that sound alike, or a size out of order. Over-corrected: any shot louder than an explosion at the same distance.

## Sequencing

1. `sound_cues.cpp` (recipes, `familyNote`, `darken`; remove `sizeOf`, `sized`, `chaingunFire`, `impalerFire`, `imploderFire`, `sideArmSized`, `k_size_*`, `k_remote_freq_scale`) and `sound_cues.hpp` Doxygen. `bazel build //src/unbound/audio:sound`.
2. `voice.hpp` members and Doxygen, `voice.cpp` spin voice. `bazel build //src/unbound/audio:sound`.
Not beside MS-3 (both edit `sound_cues.cpp`).

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real (no new functions; Doxygen changes given).
- [x] Every number has a source (probe picks, probe level match, equal temperament), and every criterion was recomputed from them.
- [x] Every "Current state" claim is cited from code or the probe run on BASE `0825a6a84`.
- [x] The loudness premise carries a probe result (`musical-fire-3`, margin 2.74 dB, sanity baseline 2.86 dB and disc 340 Hz reproduced).
- [x] Playtest steps hold only what a human must hear, in absolute terms, and name the steps they supersede.
- [x] Playtest IDs P-AUD-23, P-AUD-24 free (P-AUD-22 held on the runway); no "with tests" in coder steps.
- [x] No new dependency edge; no include cycle.
- [x] Blast radius filled in; fits the size limit.
- [x] Simulation invariants hold (audio only).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
