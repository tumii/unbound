# PLAN-railgun-beam-hum-voice: the beam hum loop in the mixer

Status: ready
Pair: normal
Backlog source: docs/backlog/improve-sound-effects.md ("rail: violin?"; series `docs/plans/PLAN-RUNWAY-musical-sound-effects.md`, piece MS-5b; branch `feature/musical-sound-effects`)
Concept sources: none.
Depends on: MS-5a `PLAN-railgun-fire-violin.md` merged (the hum's level is defined against its stroke). MS-5c `PLAN-railgun-beam-hum-feed.md` follows and is what makes the hum sound in play.

## Goal

The developer (26-12-18, decided 26-12-19): after the railgun's stroke, "the beam may humm that sound … for its visible duration, but only within a short distance", two octaves below the stroke, full within 5 m of the beam, silent beyond 15 m, the own beam included.
This plan gives the audio module a new loop kind that sounds that hum along a segment; MS-5c feeds it from the session.

## Scope

- In: `LoopKind::k_beam_hum`, two `LoopSource` fields (`path_end`, `level`), the hum's distance law and nearest-point placement in `spatial`, its handling in `SoundMixer`, its cap in `voice_budget`, its oscillator in `LoopVoice`.
- Out: building hum sources from rounds (MS-5c), the stroke (MS-5a), Doppler for the hum (it has none: a beam does not move).

## Current state

- `src/unbound/audio/sound_types.hpp`: `enum class LoopKind : std::uint8_t { k_jet, k_attach, k_ski, k_overcharge, k_spin, k_flyby };` and `struct LoopSource { source_id, kind, weapon, owner, position, velocity, thrust_dir, carve_work, spin_levels }` (136 dependents). `LoopKind` is used only in `audio` (`sound_mixer`, `voice`, `voice_budget`), `session/sound_feed.cpp` and `tools/cue_board/board.cpp` (no wire or replay field).
- `sound_mixer.cpp`: a loop's audible gain is 1 for an own loop (`isOwnLoop`: kind not `k_flyby`, owner == listener), `flybyGain(closestApproachMm(...))` for `k_flyby`, otherwise `spatialize(listener, position).gain`; per render chunk the same rule sets placement, and pitch = |tape speed| × `dopplerFactor`.
- `spatial.hpp`: `closestApproachMm(point, from, to)` (distance from a point to a segment), `flybyGain`, `k_flyby_*` constants.
- `voice_budget.cpp` `loopCap`: a `switch` over every `LoopKind` (jet 6, attach 4, ski 6, overcharge 4, spin 6, flyby 8).
- `voice.cpp` `LoopVoice::nextSample`: a `switch` over every `LoopKind`; 40 ms attack / 120 ms release envelope for every kind but `k_spin`.
- Railgun beam timing: `render/visuals.hpp` `k_beam_hold_ns` 1.3 s, `k_beam_fade_ns` 0.2 s (used by MS-5c, not here).

## Design

### The hum

Candidate `a_hum_dark` of probe `musical-rail-1` (BASE `4aa4536fd`, `/ai/unbound/probes/musical-rail-1/`): two saws at n = E5/4 (440 × 2^(7/12) / 4 = 164.81 Hz, two octaves below the stroke) and n × 0.997, gains 1 and 0.6, each with 6 Hz / 30 cent vibrato, summed through a low-pass at 625 Hz, q 1.0 (B4 "bright": 1200 Hz). The loop's own 40 ms attack / 120 ms release envelope applies; the beam's fade comes from `level` through the placement gain.
Level: at placement gain 1 (`stereoGainFrom(Spatialization{1.0, 0.0})`) and level 1, the voice's left channel has a loudest 100 Hz high-passed 50 ms RMS 6 dB below the local railgun `k_fire` cue's (the probe fitted the recipe form of this hum to exactly that). The coder sets `k_beam_hum_gain` (voice.cpp, private) to meet it.

### Placement and gain

- `beamHumGain(d)`: 1 for d ≤ `k_beam_hum_full_mm` (5 000), then linear down to 0 at `k_beam_hum_max_mm` (15 000), 0 at and beyond.
- In the mixer, for a `k_beam_hum` source: d = `closestApproachMm(listener.position, source.position, source.path_end)`; audible gain = `beamHumGain(d) × clamp(source.level, 0, 1)`; pan from `spatialize(listener, closestPointOnSegment(listener.position, source.position, source.path_end))`; pitch factor = |tape speed| (no Doppler). `isOwnLoop` is false for `k_beam_hum`, so the own beam is placed by distance like any other.
- `loopCap(k_beam_hum)` = 3.

### Public API sketch

```cpp
// sound_types.hpp
/// \brief ... (existing kinds) k_beam_hum: a beam's hum along the segment from `position` to
///   `path_end`, at `level`.
enum class LoopKind : std::uint8_t { k_jet, k_attach, k_ski, k_overcharge, k_spin, k_flyby,
                                     k_beam_hum };
struct LoopSource {
    // ... existing fields unchanged ...
    /// The far end of the beam for k_beam_hum (`position` is its muzzle end), mm; zero for every
    /// other kind.
    SoundVec3 path_end;
    /// The beam's fade in [0, 1] for k_beam_hum (1 while it holds, falling to 0 as it fades);
    /// 1 for every other kind and ignored there.
    double level = 1.0;
};

// spatial.hpp
inline constexpr double k_beam_hum_full_mm = 5'000.0;
inline constexpr double k_beam_hum_max_mm = 15'000.0;
/// \brief The beam hum's gain at distance `distance_mm` from the beam: 1 up to
///   k_beam_hum_full_mm, then linear down to exactly 0 at k_beam_hum_max_mm, 0 at and beyond.
///   Non-increasing in d; a negative d counts as 0. Pure.
[[nodiscard]] double beamHumGain(double distance_mm);
/// \brief The point of the segment from `from` to `to` nearest `point` (`from` when the segment
///   has zero length). closestApproachMm(point, from, to) equals the distance from `point` to
///   this point. Pure.
[[nodiscard]] SoundVec3 closestPointOnSegment(SoundVec3 const& point, SoundVec3 const& from,
                                              SoundVec3 const& to);

// sound_mixer.hpp, SoundMixer::setScene \detail, the gain sentence gains:
///   for k_beam_hum: beamHumGain(closestApproachMm(listener position, position, path_end)) x
///   clamp(level, 0, 1); a k_beam_hum loop is never the listener's own.
// ... and the render \detail gains:
///   a k_beam_hum voice is placed by spatialize at closestPointOnSegment(listener position,
///   position, path_end) with that gain, pitched by |tapeSpeed(rate)| alone (no Doppler).

// voice.hpp, LoopVoice \detail gains:
///   k_beam_hum: a sustained, darkened bowed tone two octaves below the railgun's k_fire
///   nominal_hz; at placement gain 1 its loudest 100 Hz high-passed 50 ms RMS lies 6 dB (±0.5)
///   below that of the local railgun k_fire cue.

// voice_budget.hpp, loopCap \detail: k_beam_hum 3.
```

### Blast radius

`sound_types.hpp`: 136 dependents (`bazel query 'rdeps(//..., //src/unbound/audio:sound_types)'`); the change appends an enum value and two defaulted fields, so dependents recompile and nothing else changes. Step 1 is that header alone with the `switch` cases it forces. The rest lies in `//src/unbound/audio:sound` (83 dependents). Files: `sound_types.hpp`, `spatial.hpp/.cpp`, `sound_mixer.hpp/.cpp`, `voice_budget.hpp/.cpp`, `voice.hpp/.cpp`, `tools/cue_board/board.cpp` only if its `switch` needs the case (it constructs a `k_spin` voice; no change expected). One module, about 40 coder turns.

### Derived data

None (no wire, record or replay field: `LoopSource` is built per frame and never serialised).

## Acceptance criteria

- The sketch's declarations and Doxygen exist as written; `loopCap(k_beam_hum)` returns 3.
- `bazel build //...` and `bazel test //src/unbound/audio:all //tools/cue_board:all` pass.

## Test contract

- `beamHumGain`: classes d < 0, [0, 5000], (5000, 15000), ≥ 15000. Boundaries: 4999, 5000, 5001 (1, 1, just below 1), 14999 (just above 0), 15000 and 15001 (0); −1 → 1; non-increasing on a sweep.
- `closestPointOnSegment`: point beside the middle → its foot; beyond either end → that end; zero-length segment → `from`; distance to the result equals `closestApproachMm` (1e−9).
- `SoundMixer` with a `k_beam_hum` source (beam 20 m long along x, listener at its middle):
  - listener 3 m off the beam → audible (non-silent output); 20 m off → silent; 10 m off → quieter than 3 m off.
  - level 0 → silent; level 0.5 quieter than level 1 at the same distance.
  - listener's own agent id as the owner, 20 m off → silent (not treated as own).
  - beam on the listener's right (the nearest point lies along the listener's right vector) → right channel louder than left.
  - four simultaneous sources at equal gain → at most 3 voices sound (use the existing voice-count helpers of `sound_mixer_test`).
- `LoopVoice` k_beam_hum: at placement `stereoGainFrom(Spatialization{1.0, 0.0})`, after attack, its left channel's loudest high-passed 50 ms RMS over 1.5 s lies within [−6.5, −5.5] dB of the local railgun `k_fire` cue's (reuse the 2 dB test's metric); after release it finishes.
Do not test: the saw frequencies, the filter cutoff, `k_beam_hum_gain`.
Smoke: a mixer scene with one beam hum, listener walking from 2 m to 20 m off the beam in steps → output RMS non-increasing step to step, zero at 20 m.

## Playtest steps

None in this plan: the hum is silent in play until MS-5c feeds it; MS-5c carries the playtest step.

## Sequencing

1. `sound_types.hpp` enum value and fields; the `k_beam_hum` cases in `voice_budget.cpp` (`loopCap` 3) and `voice.cpp` (`nextSample` returns 0 for now) so the tree builds. `bazel build //...`.
2. `spatial.hpp/.cpp`: constants, `beamHumGain`, `closestPointOnSegment`. `bazel build //src/unbound/audio:sound`.
3. `sound_mixer.cpp/.hpp`: candidate gain, `isOwnLoop` exclusion, placement and pitch in render. Build.
4. `voice.cpp/.hpp`: the hum oscillator and `k_beam_hum_gain`. Build.

## Open questions

None. B4 (dark or bright hum) was resolved by the planner's default, the dark hum (low-pass 625 Hz), while planning unattended; the developer can still switch to the bright one (1200 Hz, one number) after hearing `/ai/unbound/probes/musical-rail-1/wav/02_shot_and_b_hum_bright.wav` or in P-AUD-27.

## Ready checklist (planner)

- [x] Every new function has `\brief` and its contract; no `\pre` needed (total functions).
- [x] Numbers: 5 m / 15 m and two octaves from the developer (B3); the hum's level relation and timbre from probe `musical-rail-1` (sanity: round 2's stroke peak 0.174 reproduced; both hums fitted to −28.46 dB exactly).
- [x] Current state cited from `sound_types.hpp`, `sound_mixer.cpp`, `voice_budget.cpp`, `voice.cpp`, `spatial.hpp` at `4aa4536fd`.
- [x] Blast radius counted (136 / 83); the shared header is step 1 alone.
- [x] No new dependency edge.
- [x] Audio only; simulation invariants untouched.
- [x] Open questions empty.
- [x] Every fact the test contract pins (gain law, nearest point, never-own, cap 3, hum level relation) has its header sentence in scope (spatial.hpp, sound_mixer.hpp, voice.hpp, voice_budget.hpp, sound_types.hpp).
