# PLAN-heavy-bullet-sound: the revolver's heavy round sounds deeper than the light pistol's

Status: ready
Pair: low
Backlog source: docs/plans/PLAN-RUNWAY-sidearms.md, "A sound of its own for the heavy bullet"
Concept sources: guidance/unbound - numbers - weapons.csv rows ",pistol,sa,small projectile,3000,fast,low,-,medium,,," and ",heavy pistol,sa,large projectile,3000,medium,low+,-,small,,,"; guidance/unbound - weapons - public summary.csv rows "light pistol: small fast projectile, high rof, medium magazine" and "heavy pistol: heavy fast projectile, medium rof, small magazine". No deviation file touches them.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

The developer settled that the heavy round (`k_revolver`, `k_bullet_heavy`) may look like the light one in flight, and that a deeper sound tells the two apart.
Today both side arms fire the same cue and their rounds fly by with the same hiss, so a player cannot hear which pistol shot at them.
After this plan the revolver's shot and its round's fly-by are the light pistol's sounds lowered by one common factor. They keep the same character, so they read as the same family, a heavier calibre.

## Scope

- In: the k_fire cue of `k_revolver`, and the k_flyby loop of every `k_bullet_heavy` round, both deeper than the light pistol's. One shared constant sets how much deeper.
- Out: impact, bounce or hit sounds; the protector's cue (it keeps `pistolFire()` pitched up); gains, mixing and voice budgets; any sim, wire or render change.

## Current state

- `src/unbound/audio/sound_cues.cpp`:
  - `pistolFire()` (line 97) returns a bandpass noise burst (2200 Hz) and a falling sine (900 to 300 Hz), gain 0.25, nominal 900 Hz.
  - `fireRecipe` (lines 175-177) returns `pistolFire()` for both `k_pistol` and `k_revolver`.
  - `scaleFrequencies(recipe, factor)` (line 59) multiplies every layer glide, fixed cutoff and `nominal_hz`.
  - `cueRecipe` applies the remote rule (`k_remote_freq_scale` 0.8, `k_remote_gain_scale` 0.7) to every k_fire recipe.
- `src/unbound/audio/voice.cpp` lines 239-244: the k_flyby loop gives `k_bullet_light` and `k_bullet_heavy` one timbre, bandpass noise at `3500.0 * m_pitch` Hz, Q 3, times 2. `voice.cpp` already includes `sound_cues.hpp`.
- `src/unbound/audio/sound_cues.hpp` `cueRecipe` Doxygen lists the k_fire families, starting "Families: pistol; shotgun; ...". `src/unbound/audio/voice.hpp` `LoopVoice` Doxygen: "`weapon` names ... the round (k_flyby, its timbre by weapon::projectile; k_launcher_grenade has k_grenade's timbre)".
- Both files are in `//src/unbound/audio:sound` (63 dependents). `k_max_synth_layers` is 6 (`synth.hpp` line 59).
- `docs/status/combat.md` says the revolver plays "the pistol's fire sound"; the orchestrator updates it on landing.

## Design

- New public constant in `sound_cues.hpp`, read by `sound_cues.cpp` and `voice.cpp`. The value 0.7 is an engineering choice: about six semitones lower, clearly deeper and still the same timbre.
- New `revolverFire()` in the anonymous namespace of `sound_cues.cpp`: `pistolFire()` with `scaleFrequencies(&recipe, k_heavy_bullet_pitch)`, plus one layer `tone(Waveform::k_sine, 160.0, 80.0, 60.0, 90.0, 0.5)` (a low thump), and recipe gain 0.27. Thump and gain are engineering choices for a heavier round. `fireRecipe`: `k_pistol` returns `pistolFire()`, `k_revolver` returns `revolverFire()`.
- `voice.cpp`: split the bullet case. `k_bullet_light` keeps `3500.0 * m_pitch`; `k_bullet_heavy` uses `3500.0 * k_heavy_bullet_pitch * m_pitch`, with the same Q, noise and gain.
- No new dependency edge, no config key, no wire change.

### Public API sketch

```cpp
// sound_cues.hpp
/// \brief How much deeper the heavy bullet's sounds are than the light bullet's: the revolver's
///   fire cue and a k_bullet_heavy round's fly-by take the light pistol's frequencies times this
///   factor (0 < factor < 1).
inline constexpr double k_heavy_bullet_pitch = 0.7;

/// cueRecipe Doxygen, k_fire bullet, replaces "Families: pistol;" with:
///   Families: pistol (k_pistol); heavy pistol (k_revolver); shotgun; ...
/// and adds after the chaingun sentence:
///   The heavy pistol's recipe is the pistol's with every layer's start_hz, end_hz and filter_hz,
///   and nominal_hz, times k_heavy_bullet_pitch, plus at least one further layer: its nominal_hz
///   is strictly below the pistol's for either origin, and it differs from every other weapon's
///   recipe.
[[nodiscard]] SynthRecipe cueRecipe(SoundEvent const& event);

// voice.hpp, LoopVoice class Doxygen, the k_flyby clause becomes:
///   `weapon` names the chaingun (k_spin) or the round (k_flyby, its timbre by
///   weapon::projectile; k_launcher_grenade has k_grenade's timbre; k_bullet_heavy has
///   k_bullet_light's timbre with its band centre times k_heavy_bullet_pitch, so at equal
///   placement and pitch factor its output changes sign less often than the light bullet's)
```

### Blast radius

`sound_cues.hpp` and `voice.hpp` (Doxygen and one constant) are in `//src/unbound/audio:sound`, which has 63 dependents. Changed files: `sound_cues.hpp`, `sound_cues.cpp`, `voice.hpp`, `voice.cpp`. One module, about 15 coder turns.

### Derived data

None. No sim state, snapshot, kernel hash or table changes.

## Acceptance criteria

- `cueRecipe` for k_fire `k_revolver` differs from `k_pistol`'s, and its `nominal_hz` is strictly below the pistol's for both `k_local` and `k_remote` origin.
- `cueRecipe` for k_fire `k_pistol` and `k_protector` is unchanged: `sound_cues_test` passes without edits to their expectations.
- A `LoopVoice(k_flyby, 44100, k_revolver)` and a `LoopVoice(k_flyby, 44100, k_pistol)` with equal placement and pitch factor render different output. Over the first 100 ms after `attack()`, the revolver's left channel changes sign fewer times than the pistol's.
- `k_heavy_bullet_pitch` is declared once, in `sound_cues.hpp`, and both `sound_cues.cpp` and `voice.cpp` read it (grep).
- `tools/run_tests.sh` and the three merge-gate scripts pass.

## Test contract

- `cueRecipe`, k_fire:
  - Classes: `k_revolver` against `k_pistol`, for each origin (`k_local`, `k_remote`).
  - Assert: the recipes are unequal, and the revolver's `nominal_hz` is less than the pistol's.
  - The revolver's recipe differs from every other weapon's k_fire recipe, including the protector's.
  - The existing "well formed" check (1..6 layers, duration in range) covers the revolver.
  - Update `fireFamily` in `sound_cues_test.cc` so the revolver is its own family.
- `LoopVoice` k_flyby:
  - Classes: `k_revolver` (heavy) against `k_pistol` (light), at 44.1 kHz, the same `setPlacement` and `setPitchFactor(1.0)`, after `attack()`.
  - Assert: the rendered buffers differ, and the heavy one's left-channel sign changes over 4410 frames are fewer than the light one's (bandpassed noise crosses zero about twice per period of its band centre).
  - Both voices are deterministic, so compare one render each.
- Must not be tested: the value 0.7, the thump layer's frequencies or gain, or exact sign-change counts. Only the "fewer" relation.
- Smoke: `//:smoke` passes unchanged.

## Playtest steps

P-AUD-18 Heavy and light pistol by ear. `./play --host`, any map, two bots or a second client with the revolver and one with the light pistol, at 20 to 40 m. Listen to their shots, then stand in their line of fire and listen to the fly-bys.
- Correct: the revolver's shot and fly-by sound clearly deeper than the light pistol's, but recognisably the same kind of sound.
- Wrong: both sound the same.
- Over-corrected: the revolver sounds like a different weapon class (a launcher or a chaingun), or its fly-by is lost under jet noise.

## Sequencing

1. Add `k_heavy_bullet_pitch` with its Doxygen to `sound_cues.hpp`, `revolverFire()` and the `fireRecipe` split to `sound_cues.cpp`, and the new `cueRecipe` Doxygen. One commit.
2. Split the bullet fly-by case in `voice.cpp` and update the `LoopVoice` Doxygen in `voice.hpp`. One commit.

This plan can run in parallel with any plan outside `src/unbound/audio`, including `PLAN-weapon-drawn-parts-split.md`.

## Out of scope / follow-ups

- Distinct impact sounds for the two bullets (no impact cue exists for bullets today).

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source (0.7, 160/80 Hz, 0.27 stated as engineering choices).
- [x] Every "Current state" claim is cited from code read for this plan.
- [x] No geometric premise; no probe needed.
- [x] P-AUD-18 is the next free ID; no issue closed; no "with tests" in coder steps.
- [x] No new dependency edge.
- [x] Blast radius filled in; fits the size limit.
- [x] Simulation invariants untouched.
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
