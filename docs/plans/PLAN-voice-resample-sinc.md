# PLAN-voice-resample-sinc: band-limited resampling of voice clips

Status: ready
Pair: low
Backlog source: none (developer request in a planning session: "the pure quality of the samples seems low"); first of the series voice-resample-sinc, faction-voice-standins, voice-banks, faction-voice-routing, faction-voice-keys
Concept sources: none (audio quality; no concept row)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

Voice clips are resampled to the device rate by linear interpolation, which mirrors the voice into the empty band above the clip's Nyquist frequency and plays as a metallic sizzle on every line.
A band-limited (windowed-sinc) resampler removes that artefact for every voice pack, the 24 kHz stand-ins and the 22050 Hz Tribes 2 imports alike.

## Scope

- In: `resampleBandLimited` in `audio/sample_bank`, replacing `resampleLinear`; `SoundMixer`'s constructor uses it.
- Out: the runtime pitch/Doppler interpolation in `audio/voice.cpp` (`OneShotVoice::render`, linear between neighbours at a pitch near 1; not measured, not changed); clip loudness, `k_voice_line_gain`; the voices themselves (later plans of the series).

## Current state

- `audio/sample_bank.hpp` `resampleLinear(samples, from_rate, to_rate)` (linear interpolation, length `round(n * to / from)`, at least 1); its only production caller is `SoundMixer::SoundMixer` (`audio/sound_mixer.cpp:44-47`), which resamples every present clip of the `VoiceSampleBank` to the mixer rate and scales it by `k_voice_line_gain`.
- Mixer rates: the sound thread runs at 44100 Hz (`audio/sound_player.cpp` `k_sample_rate`, constructs `SoundMixer` at line 49, on the sound thread); offline capture at 48000 Hz (`app/replay_capture.hpp` `k_capture_sample_rate`).
- Clip rates: the shipped stand-in pack `sounds/voice/standin/` is 24000 Hz PCM16 mono; Tribes 2 imports are 22050 Hz (`docs/status/presentation.md`, audio bullet).
- Tests: `audio/sample_bank_test.cc` has five `ResampleLinearTest` cases (lines 171-210).

Measured by the planner on `HEAD` 1b0b403 (numpy model, no build; the model is the kernel of the Design section, evaluated exactly):

| quantity | linear (today) | band-limited (this plan) |
|---|---|---|
| 47 stand-in clips, 24000 to 44100: energy at 12-22.05 kHz relative to 4-12 kHz, median | -15.8 dB | -76.3 dB |
| same, worst clip | -12.0 dB | -64.7 dB |
| sine at 0.4 x lower rate, amplitude error (24000/22050/11025 to 44100, 24000 to 48000, 44100 to 22050, 48000 to 44100) | n/a | at most 0.009 % |
| upsampling: energy above from_rate/2 for that sine | n/a | -98.4 dB or lower |
| 44100 to 22050: sine at 0.55 x 22050 Hz after resampling | n/a | -89.4 dB |
| constant 0.3 in, max deviation out | 0 | 1.7e-16 |

The first row is the artefact: the band above 12 kHz should be empty for a 24 kHz clip, and today it sits only 12-16 dB under the voice's presence band.

## Design

- Module: `audio` only (`:sound` target: `sample_bank.hpp/.cpp`, `sound_mixer.hpp/.cpp`). No new target, no new edge.
- `resampleBandLimited` replaces `resampleLinear`, which is deleted (no other caller).
- Kernel (engineering choice, numbers measured above):
  - `s = max(1, from_rate / to_rate)` (as a double): 1 when upsampling, the decimation factor when downsampling.
  - `t` is a tap's distance from the source position in lower-rate sample units: `t = |x - j| / s` for input index `j` and source position `x = i * from_rate / to_rate`.
  - `g(t) = sinc(2 * 0.45 * t) * w(t / 32)` for `t < 32`, 0 beyond; `sinc(u) = sin(pi u) / (pi u)`, `sinc(0) = 1`; `w(u) = I0(8 * sqrt(1 - u^2)) / I0(8)`, the Kaiser window with beta 8 (`I0` the modified Bessel function of order 0, `std::cyl_bessel_i(0.0, ...)`).
  - Taps: every `j` with `|x - j| < 32 * s`; a `j` outside `[0, n)` reads `samples[0]` or `samples[n - 1]`.
  - `out[i] = sum(g(t_j) * samples[clamp(j)]) / sum(g(t_j))`: weights normalised per output sample, so a constant stays constant up to the ends.
  - `g` is tabulated once per call at 512 entries per unit of `t` (16385 entries over `[0, 32]`) and linearly interpolated between entries; no `sin` or Bessel call per tap.
- Constants live in `sample_bank.cpp`'s anonymous namespace: `k_resample_cutoff = 0.45`, `k_resample_half_width = 32`, `k_resample_kaiser_beta = 8.0`, `k_resample_table_per_unit = 512`.
- Cost: `64 * s` taps per output sample. The 47 stand-in clips (about 1.1 M samples at 24 kHz) become about 2.0 M samples at 44.1 kHz, about 130 M multiply-adds. That is well under a second at `-O2`, once per bank, on the sound thread's start (`runSoundThread`), not on the main thread.

### Public API sketch

```cpp
/// \brief `samples` at `from_rate` Hz resampled to `to_rate` Hz by a band-limited
///   (Kaiser-windowed sinc) kernel whose cutoff is 0.45 of the lower of the two rates.
/// \pre from_rate > 0; to_rate > 0.
/// \detail from_rate == to_rate returns `samples` unchanged. Empty in, empty out. Otherwise the
///   result has round(n * to_rate / from_rate) samples, at least 1 when n > 0.
///   out[i] is the normalised weighted sum of the input around source position
///   x = i * from_rate / to_rate: s = max(1, from_rate / to_rate); every input index j with
///   |x - j| < 32 * s is a tap; a j outside [0, n) reads the nearest end sample; tap weight
///   g(|x - j| / s) with g(t) = sinc(0.9 * t) * I0(8 * sqrt(1 - (t / 32)^2)) / I0(8) for t < 32;
///   the weights of one output sum to 1. g is tabulated once per call and interpolated.
///   Consequences the caller may rely on: a constant signal stays that constant (within 1e-6) at
///   every output sample, the ends included; a sine of frequency f <= 0.4 * min(from_rate,
///   to_rate) keeps its frequency and, more than 64 * s input samples from either end, its
///   amplitude within 0.1 %; when upsampling, the output holds less than -80 dB (relative to
///   such a sine) of energy above from_rate / 2; when downsampling, a sine of frequency f with
///   0.55 * to_rate <= f < from_rate / 2 comes out at least 60 dB below its input level. Pure.
[[nodiscard]] std::vector<float> resampleBandLimited(std::span<float const> samples,
                                                     int from_rate, int to_rate);
```

`SoundMixer::SoundMixer`'s `\detail` changes "resampleLinear'd" to "resampleBandLimited'd"; nothing else in its contract changes.

### Blast radius

- `audio/sample_bank.hpp` and `audio/sound_mixer.hpp` are in `//src/unbound/audio:sound`: 80 reverse dependencies (`bazel query 'rdeps(//..., //src/unbound/audio:sound)'`). The header edit is one declaration swap plus a comment word; the rebuild is compile-only.
- Size: 4 files changed, 1 module, about 20 coder turns.

### Derived data

None: no hold table, layout, baked map, kernel hash, snapshot or wire version reads audio. The shipped WAV files do not change.

## Acceptance criteria

- `audio/sample_bank.hpp` declares `resampleBandLimited` with the Doxygen of the API sketch; `resampleLinear` no longer exists in the tree (`grep -rn resampleLinear src` is empty).
- `SoundMixer::SoundMixer` calls `resampleBandLimited`; its Doxygen names it.
- The kernel constants are the four named in Design, in `sample_bank.cpp`.
- `tools/run_tests.sh` is green.

## Test contract

`resampleBandLimited` (tester, `audio/sample_bank_test.cc`; the five `ResampleLinearTest` cases are deleted with the function):
- Equal rates: identity, any length, including empty.
- Empty input, different rates: empty output.
- Length: `round(n * to / from)` for several (n, from, to) pairs, both directions, including a ratio whose product is not an integer (e.g. 47 samples, 24000 to 44100); one input sample gives at least 1.
- Constant: a constant input stays within 1e-6 of the constant at every output index, up and down.
- Passband: sines at 0.4 x min rate for 24000 to 44100, 22050 to 44100, 24000 to 48000, 44100 to 22050: interior amplitude (RMS x sqrt 2 over samples more than 64 x s input samples from both ends) within 0.1 % of the input amplitude.
- Image rejection (upsampling 24000 to 44100, a 9600 Hz sine): windowed spectrum energy above 12000 Hz below -80 dB relative to the total.
- Alias rejection (downsampling 44100 to 22050, a 12128 Hz sine, i.e. 0.55 x 22050): interior RMS at least 60 dB under the input's.
- Preconditions: a rate of 0 or below is a violated `\pre`; undefined, not tested.
- Do not test: the table size, the beta, the half-width, any exact output sample value.

Smoke: none new; the existing mixer voice-line tests (`SoundMixerVoiceLineTest` in `audio/sound_mixer_test.cc`) still pass, constructing mixers over clips at the mixer's own rate (identity path) and at another.

## Playtest steps

- P-VGS-14 Voice clarity (`./play`, local play on any CTF map, default sound settings, wired headphones, `voice_line_sound_percent = 100`):
  1. Play "Shazbot!", "Cover me!", "Defend our flag!", "Spot the enemy flag capper!" from the voice menu, each twice.
  - Correct: the s-, sh- and t-sounds are crisp, with no buzz or metallic hiss riding on them; the voice sounds like a clean recording at its bandwidth.
  - Wrong: a fizzy, metallic or "bit-crushed" layer on sibilants; clicks at a line's start or end.
  - Over-corrected: the voice sounds muffled, as through a wall (lost presence below about 10 kHz).

## Sequencing

1. `audio/sample_bank.hpp/.cpp`: add `resampleBandLimited` (declaration, Doxygen, implementation); switch `SoundMixer::SoundMixer` to it and update its Doxygen; delete `resampleLinear` and the five `ResampleLinearTest` cases (they test the deleted function; list them in the report). One commit; the tree builds.

Parallel: disjoint from PLAN-faction-voice-standins (Python and data only). PLAN-voice-banks edits `audio/sound_mixer.hpp/.cpp` and runs after this plan merges.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises carry a probe result: the numpy model of the kernel on `HEAD` 1b0b403 (table above); no Bazel probe.
- [x] Playtest steps hold only what a human must see, in absolute terms, and name the steps they supersede (none).
- [x] Playtest and issue IDs are free or exist; scene shot times are 10 ms multiples; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (audio only; no sim state).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
