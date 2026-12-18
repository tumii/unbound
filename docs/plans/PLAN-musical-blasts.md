# PLAN-musical-blasts: explosions played by their guns' instruments

Status: ready
Pair: low
Backlog source: docs/backlog/improve-sound-effects.md (series `docs/plans/PLAN-RUNWAY-musical-sound-effects.md`, piece MS-3; branch `feature/musical-sound-effects`)
Concept sources: none (`guidance/` has no sound rows).
Depends on: `PLAN-musical-fire-cues.md` (MS-2) merged; the loudness numbers below were measured on top of its fire cues.

## Goal

The draft: "explosions derived from their guns, keeping the clap band; shock = cymbal, explosive = like disc, impulse = like grenade launcher".
Each gun's blast becomes its fire instrument one octave lower, with today's 1500 Hz crack on top. The developer picked the disc and grenade styles by ear (probe `musical-fire-2`, styles 12 and 16) and the cymbal for shock (`musical-fire-1`, `c_crash`).

## Scope

- In: `k_explosion` recipes for the disc launcher S/M/L, grenade launcher S/M/L, thumper, imploder XS/S/M/L and mortar, and for the thrown and placed explosive, impulse and shock payloads (impact, bouncy and sticky grenades, mines, ground mines); the `cueRecipe` k_explosion Doxygen.
- Out: rubber payloads, the shock baton and every other weapon keep today's `explosionRecipe`. No change to the remote rule (MS-2's `darken` applies), mixer, spatial or voice classes. Railgun beam hum is MS-5.

## Current state

- `src/unbound/audio/sound_cues.cpp` `explosionRecipe(w)`: one recipe per `weapon::payload(w)` (impulse; shock; every other payload the explosive one), scaled by the blast load `blastCentreHitpoints(w)` (`unbound/game/damage.hpp`): scale = clamp(load / 500, 0.25, 2.5), pitch × 1/√scale, decays × (0.6 + 0.7 scale), recipe gain = payload base gain × load factor (0.95 + 0.05 scale). The explosive and impulse recipes carry a crack layer: `k_bandpass` noise at 1500 Hz, q 0.9, attack 0.5 ms, decay 100 ms, gain 1.
- Payloads (`unbound/common/weapon/weapons.hpp`): disc launchers, imploders and the mortar are `k_explosive`; the grenade launchers and the thumper are `k_impulse`; thrown and placed rows come in explosive, impulse, shock and rubber variants; the boom blaster is `k_shockwave`.
- `sound_cues.hpp` `cueRecipe` \detail k_explosion: "the three differ. Within one payload a larger blastCentreHitpoints(weapon) gives nominal_hz not higher, duration not shorter and gain not lower," plus the loudness clause (every blasting explosion's loudest high-passed 50 ms window ≥ 2 dB above every shot's, peak < 0.95).
- Tests: `sound_cues_test.cc` `ExplosionPayloadsDiffer`, `LargerBlastLoadIsLowerLongerLouderWithinAPayload` (all weapons of a payload), `EveryBlastingExplosionIsAtLeast2DbLouderThanEveryShot`, `EveryBlastingExplosionPeaksBelowPoint95`; `tools/cue_board/board_test.cc` renders each explosion row.

## Design

One file of code, `src/unbound/audio/sound_cues.cpp`, and the Doxygen in `sound_cues.hpp`. No BUILD change.

**The recipes are the probe's.** `probes/musical-blast-1/probe.patch` (BASE `0825a6a84`, cumulative on `musical-fire-3`; in the main checkout at `/ai/unbound/probes/musical-blast-1/`) holds `tools/cue_board/blasts.cpp`. Port its `chordBlast`, `bassBlast`, `brassBlast`, `crashBlast` and `crack` layer for layer into `sound_cues.cpp`, with every field value as written there (the probe's `lay`, `filt`, `noise`, `drv` and `pluck` helpers only set fields; use the file's own helpers or set the fields directly). Do not port the probe's measuring code. The mortar's recipe is `candB` (with the `candA` it extends) of `tools/cue_board/mortar.cpp` in `/ai/unbound/probes/musical-blast-3/probe.patch` (BASE `4aa4536fd`, docs-only after `0825a6a84`): the big tom driven hard with its octave, a held noise boom, a mid-band noise roar and the crack; port it the same way, not `tomBlast`.

`explosionRecipe(w)` becomes: for a weapon in the table, the family's recipe at its note, with recipe gain = family gain × load factor (today's load-factor formula, kept); for every other weapon, today's code unchanged.

| Weapons | Recipe (probe function) | Note n passed in (nominal_hz = n/2, except shock) | Family gain |
|---|---|---|---|
| disc launcher S/M/L | `chordBlast(n)`: disc chord an octave down, driven plucks, falling low-pass; noise boom; crack | the gun's k_fire nominal_hz (220, 220/k_fourth, 220/k_fourth²) | 0.2694 |
| grenade launcher S/M/L | `bassBlast(n)`: driven pluck bass an octave down; falling sub sine; crack | the gun's k_fire nominal_hz (110, 110/k_fourth, 110/k_fourth²) | 0.6456 |
| thumper | `bassBlast(n)` | the thumper's k_fire nominal_hz (110·k_fourth) | 0.4613 |
| imploder XS/S/M/L | `brassBlast(n)`: brass stab an octave down, longer hold; noise boom; crack | the gun's k_fire nominal_hz (440 family, XS 440·k_fourth) | 0.1883 |
| mortar | `candB(n)` (musical-blast-3): driven tom and octave, noise boom, mid roar, crack | the mortar's k_fire nominal_hz (110/k_fourth) | 0.4219 |
| thrown/placed explosive (impact, bouncy, sticky grenade; mine; ground mine) | `chordBlast(220/k_fourth)` (the disc M's instrument) | 220/k_fourth | 0.2845 |
| thrown/placed impulse (same five) | `bassBlast(110/k_fourth)` (the grenade launcher M's instrument) | 110/k_fourth | 0.6423 |
| thrown/placed shock (same five) | `crashBlast()`: high-passed noise wash, FM metal, crack | (fixed, nominal 1047) | 0.2869 |

The mortar is by far the biggest blast in the game, so it is the loudest (developer, 26-12-19: "the mortar should be louder than any normal explosion, it is BY FAR the biggest explosion in game"): its loudest window is at least 3 dB above every other explosion's. Gains: disc, grenade launcher and the thrown/placed rows are probe `musical-blast-1`'s (the smallest family gain that keeps each member at today's loudness, the grenade launcher capped at peak 0.93); the mortar's is probe `musical-blast-3`'s (fitted to peak 0.90: recipe gain 0.4514 = 0.4219 × its load factor 1.07). To leave the mortar 3 dB of room, the thumper gets its own gain at today's thumper loudness (0.6456 × 10^(−2.92/20)) and the imploder family drops 0.5 dB (0.1994 × 10^(−0.5/20)); recipe gain scales the rendered output linearly below the clamp at 1, so those two follow from the probe's figures exactly. Write the notes from the gun's own fire note (a shared `familyNote` call or the k_fire recipe's note constant), not as new literals.

Measured and derived (probes `musical-blast-1` on BASE `0825a6a84` + MS-2, `musical-blast-3`; the loudness test's metric):
- Mortar −11.29 dB, peak 0.900. The loudest other blasts: imploder XS −14.41, imploder S −14.75, grenade launcher S −15.46, disc L −15.58, thumper −16.28; so the mortar leads every other blast by 3.12 dB.
- Quietest blasting explosion −17.17 dB (shock thrown; today −17.40); loudest shot −20.14 dB (boom blaster); margin 2.97 dB, so `EveryBlastingExplosionIsAtLeast2DbLouderThanEveryShot` holds.
- Largest peak 0.900 (mortar; grenade launcher S/M/L ≤ 0.822, thumper 0.665), so `EveryBlastingExplosionPeaksBelowPoint95` holds.
- Against today: the mortar 4.9 dB louder; every imploder still above today's −16.55; the grenade launcher L 0.09 dB below today (peak cap); the thumper equal to today.
- Layers 3 to 5; longest recipe 1222 ms (mortar).
Sanity: `musical-blast-1` reproduced MS-2's loudest shot (−20.14 dB) and today's quietest blast (−17.40 dB); `musical-blast-3` reproduced `musical-blast-1`'s mortar line (−16.60 dB, peak 0.930) and fitted each peak to 0.900.

### Public API sketch

No signature change. `sound_cues.hpp`, `cueRecipe` \detail, the k_explosion item becomes:

```cpp
///   - k_explosion: blast families, each its gun's instrument an octave down with one shared
///     crack layer (k_bandpass noise at 1500 Hz): the disc launcher (s, m, l), the grenade
///     launcher (s, m, l, thumper), the imploder (XS, s, m, l) and the mortar each have
///     nominal_hz = half the weapon's local k_fire nominal_hz. The mortar's blast is the
///     loudest: its loudest 50 ms RMS (measured as in the loudness clause below) is at least
///     3 dB above that of the local-origin k_explosion cue of every other weapon w with
///     blastCentreHitpoints(w) > 0. Thrown and placed explosives
///     (k_grenade_impact_explosive, k_grenade_bouncy_explosive, k_grenade_sticky_explosive,
///     k_mine_explosive, k_ground_mine_explosive) play k_disc_launcher_m's blast recipe; the five
///     impulse ones play k_grenade_launcher_m's; in both cases only the recipe gain may differ.
///     The five shock ones share one recipe (a cymbal) that differs from every gun's blast.
///     Within each blast family every member has the same layer count, per-layer wave, filter,
///     filter_q, filter_hz, filter_end_hz, drive, pluck_damping and envelope, the same
///     recipeDurationNs, each non-noise layer's start_hz and end_hz divided by nominal_hz equal
///     across members, and each k_noise layer's start_hz and end_hz equal across members; recipe gain
///     is non-decreasing in blastCentreHitpoints(weapon) (unbound/game/damage.hpp, the blast
///     load) within a family and within each thrown/placed payload, except that the thumper's
///     recipe gain is its own (it shares the grenade launcher's structure, not its gain). Every other weapon by
///     weapon::payload(weapon): explosive, impulse, shock (others as explosive); within one of
///     these payloads among the weapons outside the families above, a larger blast load gives
///     nominal_hz not higher, duration not shorter and gain not lower. Loudness: for every
///     weapon w with blastCentreHitpoints(w) > 0, the local-origin k_explosion cue of w,
///     rendered by renderRecipe at 48 kHz and high-passed at 100 Hz (2nd order), has a loudest
///     50 ms RMS at least 2 dB above that of the local-origin k_fire cue of every weapon, and
///     its rendered peak stays below 0.95.
```

### Blast radius

`sound_cues.hpp` (Doxygen only) is in `//src/unbound/audio:sound` (83 dependents, recompile only). Two files, one module, about 20 coder turns.

### Derived data

None (no table, wire, record or kernel change). The cue board's explosion files change with the recipes, as intended.

## Acceptance criteria

- `explosionRecipe` in `sound_cues.cpp` uses the probe's five recipes and the table's gains and notes for exactly the table's weapons; today's code serves every other weapon.
- `sound_cues.hpp` carries the sketch's k_explosion Doxygen.
- `bazel test //src/unbound/audio:all //tools/cue_board:all` passes after the tester's rewrite.

## Test contract

`cueRecipe` k_explosion, local origin:
- Family notes: for each of disc s/m/l, grenade launcher s/m/l, thumper, imploder XS/s/m/l and mortar, explosion nominal_hz = 0.5 × that weapon's k_fire nominal_hz (1e−9 relative).
- Thrown and placed: each of the five explosive rows' recipe equals k_disc_launcher_m's explosion recipe in every field but `gain`; each impulse row's equals k_grenade_launcher_m's likewise; the five shock rows' recipes are equal to each other and differ from every family member's recipe.
- Within each family (disc; grenade launcher with thumper; imploder): the structural equalities of the sketch (layer count, per-layer wave, filter, filter_q, filter_hz, filter_end_hz, drive, pluck_damping, attack/hold/decay, recipeDurationNs; non-noise start_hz and end_hz over nominal_hz equal; k_noise start/end equal); gain non-decreasing in blast load and members with equal load have equal gain, the thumper excluded from both gain checks.
- Mortar loudest: the mortar's local k_explosion loudest window (the 2 dB test's metric, reuse its helper) is ≥ 3 dB above every other weapon's with blastCentreHitpoints > 0. Boundary: name the runner-up and the margin in the failure message.
- Rewrite `LargerBlastLoadIsLowerLongerLouderWithinAPayload` to compare only weapons outside the families and outside the thrown/placed explosive, impulse and shock rows (it may then compare no pair; do not require a count).
- Every explosion recipe has a crack layer: a k_noise k_bandpass layer at 1500 Hz on the family recipes and the shock recipe.
- Unchanged and must still pass: `ExplosionPayloadsDiffer`, the 2 dB loudness test, the peak test, the remote test from MS-2, every cue well formed (≤ `k_max_synth_layers` layers, duration ≤ `k_max_cue_duration_ns`).
Do not test: the family gains, filter values, the cymbal's frequencies, the probe's dB figures.
Smoke: the cue board test that renders each explosion row (`ExplosionFileIsTheRenderedRecipeOnBothChannels`) passes on the new recipes.

## Playtest steps

Held for the merge into `main` with P-AUD-22..24. Supersede nothing; P-AUD-20 (blast loudness) stays valid as written.

- P-AUD-25 Blasts as instruments: headphones, default volumes, `./play --host`, testbed, bots off. Fire at a wall 15 m away, one shot each: disc S, M, L; grenade launcher S, M, L; thumper; imploder S, M, L and XS; mortar; then throw an explosive, an impulse and a shock grenade. Correct: each disc blast is a heavy distorted guitar chord with a boom, lower for larger discs; grenade-launcher and impulse blasts a deep, dry, distorted bass thump; imploder blasts a held brass chord; the mortar a deep, driven tom boom with a roar, plainly the loudest blast of all at 15 m and still the loudest at 60 m; the shock grenade a crash cymbal; each with a short bright crack on top; the explosive grenade sounds like the disc M blast. Wrong: two blast families that sound alike, or a blast without a crack. Over-corrected: a blast that rings on longer than about a second and a half, or distorts at 15 m.

## Sequencing

1. `sound_cues.cpp`: the five recipe builders, the family table in `explosionRecipe`, today's code moved to the fallback branch; `sound_cues.hpp` Doxygen. `bazel build //src/unbound/audio:sound`.
Not beside MS-2 (both edit `sound_cues.cpp`); after it.

## Open questions

None. The developer confirmed the imploder and tom blasts by ear (26-12-19) and asked for the mortar to be by far the loudest; the driven mortar (`probes/musical-blast-3/wav/03_b_driven_tom_roar.wav`) is the confirmed tom made louder, so it goes in without a further ear round, and the thumper's own gain overrides the shared one for that reason.

## Ready checklist (planner)

- [x] No new function; the Doxygen change is given.
- [x] Every number has a source (probes `musical-blast-1` and `-3`, MS-2 notes; thumper and imploder gains scaled linearly from them); criteria recomputed (shot margin 2.97 ≥ 2, mortar lead 3.12 ≥ 3, peak 0.900 < 0.95).
- [x] "Current state" cited from `sound_cues.cpp`, `weapons.hpp`, `sound_cues_test.cc` at `0825a6a84`.
- [x] The loudness premise carries a probe result with its sanity lines reproduced.
- [x] Playtest step absolute, P-AUD-25 free after the held P-AUD-22..24.
- [x] No new dependency edge.
- [x] Blast radius filled in; within the size limit.
- [x] Audio only; simulation invariants untouched.
- [x] Open questions empty.
