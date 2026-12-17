# PLAN-synth-instruments: drive, vibrato, filter glide and a plucked string for the synth

Status: ready
Pair: normal
Backlog source: docs/backlog/improve-sound-effects.md (series `docs/plans/PLAN-RUNWAY-musical-sound-effects.md`, piece MS-1; branch `feature/musical-sound-effects`)
Concept sources: none (`guidance/` has no sound rows).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

The series turns every weapon into an instrument (distorted and clean guitar, bass guitar, keys, violin, drums, cymbal) built from `SynthRecipe`s.
Today's synth cannot make a guitar or a violin: it has no distortion, no plucked string, no vibrato, and the filter of a tonal layer cannot move.
This plan adds those four tools to `SynthLayer` without changing how any existing recipe sounds, so the recipe plans after it (MS-2, MS-3) only write data.

## Scope

- In: `SynthLayer` fields `drive`, `vibrato_hz`, `vibrato_cents`, `filter_end_hz`, `filter_sweep_ms`, `pluck_damping`; `Waveform::k_pluck` (Karplus-Strong string); `k_max_synth_layers` from 6 to 8; `renderRecipe` honouring them.
- Out: any recipe change (`sound_cues.cpp` untouched), the loops in `voice.cpp`, the mixer, ISSUE 26-07-09-03.

## Current state

`src/unbound/audio/synth.hpp` / `synth.cpp` (target `//src/unbound/audio:sound`, 83 dependents):
- `enum class Waveform : std::uint8_t { k_sine, k_triangle, k_square, k_saw, k_noise }`; `FilterKind { k_none, k_lowpass, k_bandpass, k_highpass }`.
- `SynthLayer` fields in order: `wave, start_hz, end_hz, sweep_ms, fm_ratio, fm_index, filter, filter_hz, filter_q, delay_ms, attack_ms, hold_ms, decay_ms, tremolo_hz, tremolo_depth, gain`; `operator==` defaulted. Recipes build layers through helpers (`tone`, `noise`, `filtered` in `sound_cues.cpp`), none by positional aggregate initialisation past `gain`.
- `renderRecipe`: per layer, per sample i (t_ms = i·1000/sr − delay_ms, skipped while < 0): `env = envelope(t)`, `hz = glideHz(t)` (exponential start→end over sweep_ms), phase oscillator with optional FM (`fm_index · sin(fm_phase)`, fm_phase advancing at hz·fm_ratio), then the SVF (`SvfFilter::process`) at `filter_hz` for tonal waves or at `hz` for `k_noise`, then tremolo, `mix += sample · env · tremolo · gain`; noise from a per-layer LCG seeded `k_noise_seed + index · k_noise_seed_step`; at the end `clamp(mix · recipe.gain, −1, 1)`.
- `k_max_synth_layers = 6`; `cueRecipe` promises 1..k_max_synth_layers layers (`sound_cues.hpp`); `renderRecipe` \pre `layers.size() <= k_max_synth_layers`.
- The mixer renders a cue once on first use on the sound thread and caches it (`sound_mixer.cpp`, at most 512 cached cues), so render cost is paid once per (kind, origin, weapon, intensity).

## Design

All changes in `synth.hpp` and `synth.cpp`. New fields go after `gain`, so every existing initialisation stays valid. `Waveform::k_pluck` is appended after `k_noise` (existing enumerator values unchanged).

Signal path per layer and sample, in this order (new steps marked *):
1. Frequency: `hz = glideHz(t)`; *if `vibrato_hz > 0` and `vibrato_cents != 0` and the wave is not `k_noise`: `hz *= 2^((vibrato_cents / 1200) · sin(2π · vibrato_hz · t_ms / 1000))`.
2. Source: phase oscillator with FM as today; *`k_pluck`: the string (below); `k_noise`: the LCG.
3. *Drive, when `drive > 0`: `s = tanh(drive · s) / tanh(drive)`. Off (`drive <= 0`): `s` unchanged, no arithmetic on it.
4. Filter, when `filter != k_none`: cutoff `hz` for `k_noise` (as today); for every other wave `filter_hz`, *or, when `filter_end_hz > 0`, the exponential glide from `filter_hz` to `filter_end_hz` over `filter_sweep_ms` (`filter_end_hz` from then on; `filter_sweep_ms <= 0` means `filter_end_hz` throughout). The glide uses `glideHz`'s formula on the layer clock.
5. Tremolo, envelope, gain as today.

So the distortion sits before the filter, as an amplifier sits before its speaker cabinet: a driven pluck through a falling low-pass is the distorted guitar.

**The string (`k_pluck`).** A Karplus-Strong delay line per layer:
- At the layer's first sample (t = 0) the line holds `L0 = ceil(sr / f0) + 2` samples of the layer's own LCG noise (the same generator and seed a `k_noise` layer at that index would use), where `f0 = max(20 Hz, frequency at t = 0)`. The line never grows past `ceil(sr / 20) + 2`.
- Each sample reads the line at a fractional delay `D = sr / max(20, hz) − s`, with linear interpolation between the two neighbouring samples, where `s = 0.5 · clamp(pluck_damping, 0, 1)` is the loop filter's own delay. The loop filter is `y = (1 − s) · x(n − D) + s · x(n − D − 1)`; `y` is written back into the line and is the oscillator output `s` of step 2.
- `pluck_damping` 1 (default) is the classic averaging string (high partials die fastest); 0 removes the loop filter's loss, so only the interpolation's small loss remains and the envelope ends the note. `fm_ratio`/`fm_index` are ignored for `k_pluck` and `k_noise`.
- The pitch follows the glide and the vibrato through D; the envelope multiplies the output, not the loop.

`k_max_synth_layers = 8` (the guitar of MS-2 needs root, fifth, pick noise and body; a blast of MS-3 adds the crack and a sub).

Costs: one `tanh` per driven sample, one `pow` per sample with vibrato and one per sample with a filter glide (a frequency glide already pays one), one interpolated read per pluck sample. The cost per rendered sample stays within a small factor of today's, and a cue is rendered once per process (the mixer's cache), as today.

Numbers: 20 Hz floor (lowest pitch the line supports; the lowest note the series uses is H0 at 30.87 Hz), `s = 0.5 · damping` (Karplus-Strong loop filter), 1 % pitch tolerance (17 cents; below what the developer will hear on a 50 ms shot). Engineering choices, no CSV row.

### Public API sketch

```cpp
/// \brief The oscillator shape of one synth layer. k_pluck: a plucked string (see SynthLayer).
enum class Waveform : std::uint8_t { k_sine, k_triangle, k_square, k_saw, k_noise, k_pluck };

/// \brief One layer: an oscillator gliding exponentially from start_hz to end_hz over sweep_ms
///   (end_hz after; sweep_ms 0 = end_hz throughout), with pitch vibrato of vibrato_cents at
///   vibrato_hz (off when either is 0; ignored for k_noise), optionally phase-modulated by a sine
///   at fm_ratio x the oscillator frequency with depth fm_index rad (0 = off; ignored for k_noise
///   and k_pluck), through a tanh drive (drive > 0: s -> tanh(drive s) / tanh(drive); drive <= 0
///   off), then a state-variable filter at filter_hz / filter_q (for k_noise the cutoff follows
///   the start_hz -> end_hz glide and filter_hz, filter_end_hz and filter_sweep_ms are ignored;
///   for every other wave with filter_end_hz > 0 the cutoff glides exponentially from filter_hz
///   to filter_end_hz over filter_sweep_ms, filter_end_hz after; filter_end_hz <= 0 keeps
///   filter_hz), under an envelope that waits delay_ms, rises linearly over attack_ms, holds
///   hold_ms, decays exponentially to -60 dB over decay_ms and is exactly 0 after; tremolo
///   multiplies by 1 - depth * (0.5 - 0.5 cos(2 pi tremolo_hz t)); times `gain`.
/// \detail The glide, the vibrato, the oscillator phase, the string and the tremolo run on the
///   layer's own clock, which starts after delay_ms. k_pluck is a Karplus-Strong string: its
///   delay line starts as one period (at the frequency at t = 0, at least 20 Hz) of the layer's
///   deterministic noise, and each sample is the line read at one period (the current frequency,
///   at least 20 Hz) through a two-tap averaging loop filter whose weight on the older tap is
///   0.5 x clamp(pluck_damping, 0, 1); 1 is the classic string whose high partials fade first, 0
///   has no loop-filter loss (a note rings longer). Its fundamental is within 1 % of the layer's frequency for frequencies
///   in [40, 2000] Hz at sample rates 44100 and 48000.
struct SynthLayer {
    Waveform wave = Waveform::k_sine;
    double start_hz = 440.0;
    double end_hz = 440.0;
    double sweep_ms = 0.0;
    double fm_ratio = 0.0;
    double fm_index = 0.0;
    FilterKind filter = FilterKind::k_none;
    double filter_hz = 1000.0;
    double filter_q = 0.707;
    double delay_ms = 0.0;
    double attack_ms = 2.0;
    double hold_ms = 0.0;
    double decay_ms = 100.0;
    double tremolo_hz = 0.0;
    double tremolo_depth = 0.0;
    double gain = 1.0;
    double drive = 0.0;
    double vibrato_hz = 0.0;
    double vibrato_cents = 0.0;
    double filter_end_hz = 0.0;
    double filter_sweep_ms = 0.0;
    double pluck_damping = 1.0;
    bool operator==(SynthLayer const&) const = default;
};

/// \brief The most layers one recipe may hold.
inline constexpr std::size_t k_max_synth_layers = 8;

/// \brief Mono float PCM of `recipe` at `sample_rate`: ceil(recipeDurationNs * sample_rate / 1e9)
///   samples (empty without layers), the layers summed, times recipe.gain, clamped to [-1, 1].
/// \detail Deterministic: noise (and a string's initial line) is a fixed-seed LCG per layer
///   index, so equal recipes render identical PCM. Sample i is taken at t = i / sample_rate. A
///   layer with attack_ms > 0 starts at 0 (no click). Filter cutoffs are clamped to
///   [20 Hz, 0.45 * sample_rate]; a non-positive start_hz or end_hz counts as 1 Hz. A layer whose
///   drive, vibrato_hz, vibrato_cents and filter_end_hz are 0 and whose wave is not k_pluck
///   renders exactly as it did before these fields existed (its other fields alone decide its
///   samples).
/// \pre sample_rate > 0; recipe.layers.size() <= k_max_synth_layers.
[[nodiscard]] std::vector<float> renderRecipe(SynthRecipe const& recipe, int sample_rate);
```

`recipeDurationNs`, `SvfFilter`, `FilterKind` and `SynthRecipe` are unchanged.

### Blast radius

`synth.hpp` is in `//src/unbound/audio:sound` (83 dependents: they relink; only `synth.cpp`, `sound_cues.cpp`, `voice.cpp`, `sound_mixer.cpp` and the files including `synth.hpp` recompile). No header outside `src/unbound/audio` changes. Expected size: 2 files (plus the tester's `synth_test.cc`), one module, about 40 coder turns.

### Derived data

None: no recipe changes, so every cue renders the same PCM; the mixer's cue cache is per process.

## Acceptance criteria

- `synth.hpp` carries the fields, enumerator and constant of the API sketch with that Doxygen.
- `sound_cues_test.cc`, `sound_mixer_test.cc` and `voice_test.cc` pass without edits; the existing cases of `synth_test.cc` pass without edits.
- `sound_cues.cpp` is unchanged in the diff.
- No new dependency in `src/unbound/audio/BUILD.bazel`.

## Test contract

Work at 48 kHz unless stated; render single-layer recipes with `recipe.gain = 1`, `gain = 1`, a long decay (≥ 500 ms) and `attack_ms = 0` where a measurement needs a flat envelope. Measure pitch by the autocorrelation peak over a window starting 50 ms in (lags between 0.5 and 1.5 periods), harmonics by a Goertzel magnitude over a whole number of periods.

`renderRecipe`, existing behaviour:
- A recipe built only from the old fields renders identical PCM with the new fields at their defaults (equal recipes, equal output) and the old test cases are the reference.
- Eight layers are accepted; nine violate the \pre (undefined, not tested).

`drive`:
- Classes: drive ≤ 0 (off), small (1), large (16).
- Off: a sine layer with drive 0 equals the same layer with drive −1 sample for sample.
- A 220 Hz sine: the ratio of the 3rd-harmonic (660 Hz) magnitude to the fundamental's grows strictly for drive 0, 1, 4, 16; the 2nd harmonic (440 Hz) stays more than 40 dB below the fundamental at every drive (tanh is odd).
- Peak bound: before the clamp a unit sine stays within [−1, 1] at any drive (check with recipe gain 0.5: no sample beyond ±0.5).
- Drive applies before the filter: a 220 Hz sine with drive 16 through a 300 Hz low-pass has a lower 3rd-to-fundamental ratio than the same without the filter.

`vibrato_hz`, `vibrato_cents`:
- Off when either is 0 (sample-equal to the layer without vibrato).
- A 440 Hz sine, vibrato 5 Hz, 50 cents, over 1 s: every zero-crossing period (rising crossings) lies within [440 · 2^(−50/1200) · 0.99, 440 · 2^(50/1200) · 1.01] Hz as frequency, and the measured frequencies span more than half of [440 · 2^(−50/1200), 440 · 2^(50/1200)].
- `k_noise` ignores vibrato (sample-equal with and without).

`filter_end_hz`, `filter_sweep_ms`:
- `filter_end_hz` 0: sample-equal to the layer without the fields.
- A 110 Hz saw through a low-pass 4000 → 300 Hz over 200 ms: the 2200 Hz (20th-harmonic) to fundamental ratio in the window 0–20 ms exceeds that in the window 250–270 ms by at least 20 dB.
- `filter_sweep_ms` 0 with `filter_end_hz` 300: sample-equal to a fixed 300 Hz low-pass.
- `k_noise` ignores both fields.

`k_pluck`:
- Pitch: for f in {41.2, 110, 440, 1046.5, 2000} Hz at 48 kHz and f = 440 at 44.1 kHz, damping 0, 0.5 and 1: the measured fundamental is within 1 % of f.
- Determinism: two renders are equal; two k_pluck layers at different indices in one recipe differ (different seeds).
- Damping: over a 440 Hz pluck with `hold_ms` 1000 and `attack_ms` 0, the ratio RMS(400–500 ms) / RMS(0–100 ms) is lower for damping 1 than for 0.
- Brightness falls over time at damping 1: the 3rd-to-fundamental magnitude ratio at 400 ms is below that at 20 ms.
- Start: with `attack_ms > 0` the first sample is 0; before `delay_ms` every sample is 0.
- `fm_index` is ignored (sample-equal with fm_index 0 and 3).
- Glide: a pluck from 220 to 440 Hz over 100 ms measures within 1 % of 440 Hz in a window from 200 ms.

Do not test: exact sample values of a pluck, tuning constants, render time.
Smoke: one eight-layer recipe that uses every new field (a driven pluck through a falling low-pass with vibrato, a second pluck a fifth above, a noise click, a sine sub, and four old-style layers) renders non-silent PCM within [−1, 1] of the length `recipeDurationNs` gives, through `SoundMixer` as a cue (any existing mixer test fixture that pushes a recipe works).

## Playtest steps

None: no cue changes how it sounds in this plan. The series' instruments are heard in MS-2 and MS-3.

## Sequencing

1. `synth.hpp`: the enumerator, fields, constant and Doxygen; `synth.cpp`: vibrato, drive and the filter glide (no k_pluck yet; `k_pluck` falls back to silence until step 2). Build `//src/unbound/audio:sound` and run its tests.
2. `synth.cpp`: the string.
Disjoint from `PLAN-cue-board.md` and `PLAN-flag-alarm.md`; may run beside both.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises carry a probe result: none (DSP contract, checked by the test contract).
- [x] Playtest steps hold only what a human must see: none.
- [x] Playtest and issue IDs are free or exist; scene shot times are 10 ms multiples; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (audio only, no sim code).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
