# PLAN-attach-hum: a warmer, quieter wall-lock hum

Status: ready
Pair: low
Backlog source: docs/backlog/playtest-findings-10-28.md, bullet "attachment sound was not well received, could be warmer, less aufdringlich"
Concept sources: none in guidance/ (sound design is engineering); ISSUE 26-07-09-03 (sound design upgrades) stays open for the broader sound work.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

The hum that plays while a body is locked to a wall (`LoopKind::k_attach`) was too present in the playtest. It is a bare 110 Hz sine plus a 2nd harmonic at the full loop amplitude 0.25, the same loudness as the jet. It becomes a lower, low-passed tone at less than half that gain, so it reads as a soft "you are on the wall" bed under the jet and ski sounds rather than a buzz.

## Scope

- In: the `k_attach` branch of `LoopVoice`'s oscillator in `src/unbound/audio/voice.cpp`: fundamental, harmonic mix, a low-pass, its own gain. The carve-work pitch rise (`loopPitchScale`, `k_loop_pitch_range`) and the shared 40 ms attack / 120 ms release envelope stay.
- Out (non-goals and follow-ups):
  - Other loop kinds (jet, ski, overcharge, spin, fly-by), the voice budget, a new volume key.
  - When the hum plays (`app/sound_feed.cpp`: while `ski_locked`): unchanged.
  - Sampled replacements: ISSUE 26-07-09-03.

## Current state

- `src/unbound/audio/voice.cpp`: constants at the top (`k_attach_freq_hz = 110.0`, `k_loop_amplitude = 0.25`, `k_ski_freq_hz = 82.0`, `k_ski_cutoff_hz = 400.0`, `k_ski_gain = 0.14`). `LoopVoice` oscillator switch (~line 186): `k_attach` returns `(sin(phase) * 0.7 + sin(2 * phase) * 0.2) * k_loop_amplitude`; `k_ski` shows the low-passed pattern to copy (`m_filter.process(FilterKind::k_lowpass, raw, cutoff, 0.707, m_sample_rate) * gain`).
- `src/unbound/audio/voice.hpp` `LoopVoice` Doxygen (~line 60): "an oscillator per LoopKind under a 40 ms attack / 120 ms release envelope ... the attach hum additionally rises with loopPitchScale(carve_work)". It names no attach frequencies or gains.
- `src/unbound/audio/voice_test.cc` uses `k_attach` as the sample loop for the envelope, pan, release and revive tests (no click on attack: first sample < 0.02, max step < 0.05; release to silence; pan; revive continuity). These must stay green.
- A body that is skiing and wall-locked at once plays the ski loop (82 Hz) and the attach hum together.

## Design

- Only `voice.cpp` changes; no header change, no dependency change, no sim/wire/thread change.
- New constants (engineering choices, flagged for the playtest): `k_attach_freq_hz = 98.0` (lower and warmer than 110; about a minor third above the ski loop's 82 Hz, so the two do not beat when they play together, as 73 Hz would at about 9 Hz); `k_attach_cutoff_hz = 350.0`; `k_attach_gain = 0.10` (below the ski loop's 0.14 and 40 % of the old 0.25).
- Oscillator: `raw = sin(phase) + 0.35 * sin(2 * phase) + 0.12 * sin(3 * phase)`; return `m_filter.process(FilterKind::k_lowpass, raw, k_attach_cutoff_hz, 0.707, m_sample_rate) * k_attach_gain`. The phase advance (`k_attach_freq_hz * m_pitch`) and the carve pitch stay as they are.
- `LoopVoice`'s own filter state (`m_filter`) is per voice already (the ski branch uses it); an attach voice never also runs the ski branch, so sharing the member is safe.

### Public API sketch

No public declaration changes. `voice.hpp`'s `LoopVoice` Doxygen gains one sentence so the tester can pin the relation:

```cpp
/// \detail ... The attach hum is a low-passed tone whose peak level is below the ski loop's and
///   below the jet's. ...
class LoopVoice;
```

## Acceptance criteria

- The steady-state peak of a `k_attach` voice (placement {1, 1}, pitch 1, carve 0, after the attack) is below that of a `k_ski` voice and below that of a `k_jet` voice rendered the same way.
- Existing `voice_test.cc` loop tests stay green unchanged.
- `tools/run_tests.sh` and the four merge gates green.

## Test contract

- `LoopVoice` (`audio/voice_test.cc`, one new test): render 0.5 s of `k_attach`, `k_ski` and `k_jet` at 44.1 kHz with placement {1, 1}; compare the maximum absolute sample of the last 0.25 s: attach < ski and attach < jet. This pins the documented relation, not a level.
- Do not test: the frequency, cutoff, gain or harmonic weights.
- Smoke: none (the sound thread has no headless smoke).

## Playtest steps

- P-AUD: `./play` local on `testbed` (or the tutorial's leg A wall), headphones, default volumes. Lock onto a wall (hold ski + forward along it) for several seconds, then jet while locked. Correct: a soft, low hum you notice when you listen for it, under the jet; it rises slightly while you carve. Wrong: a buzzy or nasal tone as loud as the jet. Over-corrected: you cannot tell whether you are locked by ear at all, or it booms on headphones.
- P-AUD: ski along a wall so ski and attach sound together: no slow wobble or beating between the two.

## Sequencing

1. `voice.cpp` constants and the `k_attach` branch, `voice.hpp` Doxygen sentence, the new test. One commit; builds alone. Disjoint from every other playtest plan.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Simulation invariants in GUIDELINES.md hold (pure `stepWorld`, fixed-point state, affine time).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
