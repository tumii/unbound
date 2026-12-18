# PLAN-railgun-fire-violin: the railgun shot as a marcato violin stroke

Status: ready
Pair: low
Backlog source: docs/backlog/improve-sound-effects.md ("rail: violin?"; series `docs/plans/PLAN-RUNWAY-musical-sound-effects.md`, piece MS-5a; branch `feature/musical-sound-effects`)
Concept sources: none (`guidance/` has no sound rows).
Depends on: MS-3 `PLAN-musical-blasts.md` merged (all three edit `src/unbound/audio/sound_cues.cpp`; never run beside MS-2 or MS-3).

## Goal

The railgun's `k_fire` cue becomes one short, sharp violin stroke on E5 (the developer's pick `b_marcato`, probe `musical-fire-2`). The sustained part of the sound is the beam hum of MS-5b, a separate loop; this plan only changes the shot.

## Scope

- In: the `k_railgun` case of `fireRecipe` in `src/unbound/audio/sound_cues.cpp`.
- Out: the beam hum (MS-5b, `PLAN-railgun-beam-hum.md` to follow), every other cue, the `cueRecipe` Doxygen (the railgun is already its own family there and stays so).

## Current state

- `sound_cues.cpp` `fireRecipe`, `case WeaponType::k_railgun`: a band-passed 1600 Hz saw (decay 120 ms), a 4 kHz high-passed noise snap (decay 20 ms) and a sine falling 3200→800 Hz; recipe gain 0.3, nominal 1600 Hz.
- `sound_cues.hpp` `cueRecipe` \detail lists "railgun" as its own k_fire family; "Recipes of two families differ" (test `sound_cues_test.cc`, the family table around line 90).
- Remote origin applies MS-2's `darken` to every k_fire recipe; nothing railgun-specific.

## Design

The recipe is round 2's `b_marcato` (`/ai/unbound/probes/musical-fire-2/probe.patch`, BASE `0825a6a84`) with its hold shortened from the beam's 1300 ms to a 150 ms stroke, because the held part moves to the beam hum (developer, 26-12-18: "fireing sound once and then the beam may humm that sound 1 or 2 octaves lower").

```
nominal_hz n = 440 * 2^(7/12)  (E5, 659.26 Hz; the probe's note)
recipe gain 0.0936               (0.0882, round 2's level match to today's railgun cue, × 10^(0.52/20):
                                  the shorter hold lowers the loudest window by 0.52 dB, probe musical-rail-1)
layer 1: k_saw  start=end=n,        attack 5 ms, hold 150 ms, decay 400 ms, gain 1.0,
         vibrato 6 Hz, 30 cents; k_lowpass 6000 -> 2500 Hz over 150 ms, q 1.0
layer 2: same as layer 1 at n * 0.997, gain 0.6
layer 3: k_noise k_highpass start=end=4000 Hz, q 0.707, attack 0.3 ms, decay 20 ms, gain 0.4
```

Every other field keeps the `SynthLayer` default. Probe `musical-rail-1` (BASE `4aa4536fd`, docs-only after `0825a6a84`, on MS-2's patch; the loudness test's metric): today's railgun shot −21.97 dB; the stroke at hold 1300 −21.94 dB, at hold 150 −22.46 dB (peak 0.174 at gain 0.0882, length 555 ms); so at gain 0.0936 the stroke is back at −21.94 dB, peak 0.185. The loudest shot stays the boom blaster (−20.14 dB), so the blast-over-shot margin is unchanged. Sanity: the hold-1300 peak reproduced round 2's 0.174. The developer can hear the stroke alone at `/ai/unbound/probes/musical-rail-1/wav/03_shot_only.wav` (rendered at 0.0882).

### Public API sketch

No signature or Doxygen change.

### Blast radius

`sound_cues.cpp` only (`//src/unbound/audio:sound`, a `.cpp` edit; 83 dependents relink). About 8 coder turns.

### Derived data

None. The cue board's railgun fire files change, as intended.

## Acceptance criteria

- `fireRecipe`'s railgun case builds exactly the three layers above with the stated values, `nominal_hz` written as `440 * 2^(7/12)` (or from a named A4 constant), recipe gain 0.0936.
- `bazel test //src/unbound/audio:all //tools/cue_board:all` passes.

## Test contract

`cueRecipe` k_fire railgun, local origin:
- nominal_hz = 440 × 2^(7/12) within 1e−9 relative.
- Its first two layers are `k_saw` with nonzero vibrato and start_hz == end_hz; it has a `k_noise` layer.
- recipeDurationNs is below `k_beam_hold_ns` (`render/visuals.hpp`'s beam hold; compare to the literal 1.3 s in the test with a comment naming that constant, since audio tests do not include render): the stroke is shorter than the beam, the hum carries the rest.
- Unchanged and still passing: families differ, the 2 dB loudness test, the remote test, every cue well formed.
Do not test: the gain, the filter values, the vibrato rate.

## Playtest steps

Held with P-AUD-22..25 for the main merge.
- P-AUD-26 Railgun shot: headphones, default volumes, `./play --host`, testbed, a railgun. Fire at a wall 30 m away, then let a bot fire one past you. Correct: each shot is one short, bright violin stroke (about half a second) with a tiny snap at the start; the bot's shot the same stroke, darker and quieter. Wrong: a sustained violin note that outlasts the stroke (that is MS-5b's hum, not this cue), or the old electronic zap. Over-corrected: the stroke is shrill or louder than a disc shot.

## Sequencing

1. `sound_cues.cpp` railgun case. `bazel build //src/unbound/audio:sound`.

## Open questions

None.

## Ready checklist (planner)

- [x] No API change.
- [x] Every number from probes `musical-fire-2` (`b_marcato`, note) and `musical-rail-1` (gain after the shorter hold) or the developer's split (shot once, hum after); hold 150 ms is the planner's stroke length.
- [x] Current state cited from `sound_cues.cpp` at `0825a6a84`.
- [x] Playtest step absolute; P-AUD-26 free after the held P-AUD-22..25.
- [x] No new dependency edge.
- [x] Open questions empty.
