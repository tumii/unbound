# PLAN-voice-banks: one voice bank per faction in the mixer

Status: ready
Pair: low
Backlog source: none (developer request in a planning session: a different voice per faction); third of the series voice-resample-sinc, faction-voice-standins, voice-banks, faction-voice-routing, faction-voice-keys
Concept sources: none (audio plumbing)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

The mixer holds three voice banks, one per faction a speaker is drawn as, and a voice-line event names the bank it plays from.
This is the audio half of faction voices: after this plan every producer still names bank 0 and the app fills all three banks with the one loaded pack, so nothing sounds different yet.
PLAN-faction-voice-routing makes the session name the speaker's bank, and PLAN-faction-voice-keys loads a different pack into each bank.

## Scope

- In: `k_voice_bank_count`, `VoiceBanks` and `SoundEvent::voice_bank` in `audio/sound_types.hpp`; `SoundMixer` holds and plays per-bank clips; `runSoundThread`, `CaptureAudio` and `CaptureRun` take `VoiceBanks`; `app/main.cpp` fills every bank with today's loaded pack.
- Out: choosing the bank from the speaker (PLAN-faction-voice-routing); per-faction packs and config keys (PLAN-faction-voice-keys); any change to `loadVoicePack` or `VoiceSampleBank`.

## Current state

- `audio/sound_types.hpp:170-172`: `using VoiceSampleBank = std::array<std::optional<PcmClip>, VoiceLineId::k_count>` (one pack's clips by line). `SoundEvent` (lines 99-113) carries `voice_line` and `voice_placement`, read by `k_voice_line` only.
- `audio/sound_mixer.hpp:44` `SoundMixer(int sample_rate, VoiceSampleBank const& samples = {})`; the constructor (`sound_mixer.cpp:39-49`) resamples each present clip to the mixer rate (`resampleLinear` today, `resampleBandLimited` after PLAN-voice-resample-sinc) and scales it by `k_voice_line_gain` into `m_voice_clips` (`sound_mixer.hpp:160-162`, one `shared_ptr` per line). `push` (`sound_mixer.cpp:202-205`) takes `m_voice_clips[event.voice_line]` and drops the event when it is null.
- `audio/sound_player.hpp:24-27` `runSoundThread(..., VoiceSampleBank const* samples)` builds `SoundMixer mixer(k_sample_rate, *samples)` (`sound_player.cpp:49`).
- `app/capture_audio.hpp:24` `CaptureAudio(int sample_rate, VoiceSampleBank const& samples, SoundKindVolumes, float)`, `app/capture_run.hpp:50-52` `CaptureRun(..., VoiceSampleBank const& samples, ...)`, both pass the bank to their mixer.
- `app/main.cpp:1137-1139` `VoiceSampleBank const voice_samples = loadVoicePack(runtimeSearchRoots(), config.voice_pack).bank;` passed to `runSoundThread` (line 1145) and `CaptureRun` (line 1239).
- Faction numbering: `render/faction_style.hpp` `Faction { k_merc = 0, k_core = 1, k_deep = 2 }`, `factionIndex`, `k_faction_count = 3`. `audio` may not depend on `render` (`scripts/dependency_rules.txt`: `audio -> sync`, `audio -> game`, `* -> common` only), so audio carries a plain bank index; the routing plan ties it to `factionIndex` with a `static_assert`.

## Design

- Module `audio` (`:sound_types`, `:sound`, `:sound_player`) and the app's pass-throughs (`:capture_audio`, `:capture_run`, `main.cpp`). No new target, no new edge.
- `VoiceSampleBank` keeps its meaning (one pack, by line); `VoiceBanks` is the new array of `k_voice_bank_count` of them.
- `SoundEvent::voice_bank` (`std::uint8_t`, default 0): the bank a `k_voice_line` plays from. A value of `k_voice_bank_count` or more plays nothing, the same as a missing clip. No producer sets it in this plan.
- Mixer: `m_voice_clips` becomes `std::array<std::array<std::shared_ptr<std::vector<float> const>, VoiceLineId::k_count>, k_voice_bank_count>`; the constructor prepares every present clip of every bank as today's code prepares the one bank. `push` reads `m_voice_clips[voice_bank][voice_line]`. There is no fallback across banks; filling gaps is the loader's job (PLAN-faction-voice-keys).
- `main.cpp`: `VoiceBanks const voice_banks` is built from the one `loadVoicePack(...).bank`, copied into every bank (`std::array::fill`), and passed where `voice_samples` was.
- Cost: the mixer prepares 3 copies of the same pack, three times today's start-up resampling. With the band-limited kernel that is well under a second per bank, on the sound thread. Decoded and prepared PCM is about 37 MB for three 47-line packs (1.1 M samples decoded and 2.0 M resampled per pack, 4 bytes each). Accepted; PLAN-faction-voice-keys loads three different packs anyway.

### Public API sketch

```cpp
// audio/sound_types.hpp

/// \brief How many voice banks the mixer holds: one per faction a speaker is drawn as, numbered
///   as render::factionIndex numbers the factions (0 MERC, 1 CORE, 2 DEEP).
inline constexpr std::size_t k_voice_bank_count = 3;

/// \brief Every voice bank's clips, indexed [bank][VoiceLineId]; an empty entry has none.
using VoiceBanks = std::array<VoiceSampleBank, k_voice_bank_count>;

struct SoundEvent {
    // ... existing fields ...
    /// \brief Read by k_voice_line only: the bank whose clip of voice_line plays. A value of
    ///   k_voice_bank_count or more plays nothing.
    std::uint8_t voice_bank = 0;
};
```

```cpp
// audio/sound_mixer.hpp

/// \pre sample_rate > 0.
/// \detail Each present clip of every bank of `banks` is resampleBandLimited'd from its rate to
///   `sample_rate` and scaled by k_voice_line_gain once, here.
explicit SoundMixer(int sample_rate, VoiceBanks const& banks = {});

/// \brief Offers one one-shot.
/// \detail ... (unchanged up to the voice-line sentence) ... A k_voice_line plays the prepared
///   clip of event.voice_line in bank event.voice_bank (never a recipe, never the cue cache),
///   backwards when event.reversed; it is dropped when voice_bank >= k_voice_bank_count or that
///   bank had no clip for that line, even if another bank has one. Admission, epoch and
///   positional rules are those of every one-shot.
void push(SoundEvent const& event);
```

```cpp
// audio/sound_player.hpp: the last parameter becomes VoiceBanks const* banks; `banks` is handed
// to the SoundMixer constructor.
// app/capture_audio.hpp: CaptureAudio(int sample_rate, VoiceBanks const& banks,
//   SoundKindVolumes volumes, float master_gain); "a mixer at sample_rate over banks".
// app/capture_run.hpp: CaptureRun(..., VoiceBanks const& banks, ...); handed to CaptureAudio.
```

### Blast radius

- `//src/unbound/audio:sound_types`: 129 of 1946 targets depend on it. The edit is additive (a constant, an alias, a defaulted field), step 1 on its own.
- `//src/unbound/audio:sound`: 80; `:sound_player`: 10; `//src/unbound/app:capture_audio`: 14; `:capture_run`: 12.
- Size: 10 files (`sound_types.hpp`, `sound_mixer.hpp/.cpp`, `sound_player.hpp/.cpp`, `capture_audio.hpp/.cpp`, `capture_run.hpp/.cpp`, `main.cpp`), 2 modules, about 40 coder turns. Existing tests that build a mixer, a `CaptureAudio` or a `CaptureRun` from a `VoiceSampleBank` (`audio/sound_mixer_test.cc` `bankOf`, `app/capture_audio_test.cc`, `app/capture_run_test.cc`, `app/capture_run_slowmo_smoke_test.cc`, `session/voice_feed_test.cc` `VoiceFeedSmokeTest`) change to a `VoiceBanks` with the clip in bank 0; list them as retargeted.

### Derived data

None: the sound thread and the capture are not in any snapshot, wire, replay or map format; `SoundEvent` never leaves the process.

## Acceptance criteria

- `audio/sound_types.hpp` declares `k_voice_bank_count`, `VoiceBanks` and `SoundEvent::voice_bank` with the Doxygen of the sketch.
- `SoundMixer`, `runSoundThread`, `CaptureAudio` and `CaptureRun` take `VoiceBanks`; no production code passes a lone `VoiceSampleBank` to a mixer.
- `SoundMixer::push`'s Doxygen states the bank rule of the sketch, including no fallback across banks.
- `app/main.cpp` passes one `VoiceBanks` with every bank equal to the loaded pack to both the sound thread and the capture.
- `tools/run_tests.sh` is green.

## Test contract

`SoundMixer` (tester, `audio/sound_mixer_test.cc`):
- Bank choice: banks 0, 1, 2 hold the same line as constant clips of three distinct levels; an event with `voice_bank` b renders at bank b's level (times `k_voice_line_gain` and the kind volume) for each b.
- Out of range: `voice_bank == k_voice_bank_count` and `voice_bank == 255` are dropped: no one-shot voice, silent render.
- No cross-bank fallback: the line is present in bank 0 only; an event for bank 2 is dropped.
- Default: a `SoundEvent` with `voice_bank` left at its default plays bank 0.
- Every existing voice-line case (radio, positional, volume, missing line) still holds with the clip in bank 0.

`CaptureAudio` / `CaptureRun`: their existing tests pass with the banks argument; one case shows a voice line pushed with `voice_bank` 1 is heard in a capture whose bank 1 holds the clip.

Do not test: memory use, start-up time, which faction a bank index means (that is the routing plan's `static_assert`).

Smoke: the existing `//:smoke` suite stays green; no new smoke case (nothing produces a non-zero bank yet).

## Playtest steps

None: no audible change in this plan.

## Sequencing

1. `audio/sound_types.hpp`: `k_voice_bank_count`, `VoiceBanks`, `SoundEvent::voice_bank`. Additive; the tree builds.
2. `SoundMixer` (header, constructor, `push`, member) and its test helper `bankOf`; `runSoundThread`; `CaptureAudio`, `CaptureRun` and their tests; `app/main.cpp`. One commit; the tree builds and the suite passes.

Runs after PLAN-voice-resample-sinc merges (both edit `SoundMixer`'s constructor). Parallel with PLAN-faction-voice-standins (disjoint). PLAN-faction-voice-routing and PLAN-faction-voice-keys need this plan merged.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] No geometric, manoeuvre or search premise; derived data listed.
- [x] Playtest steps: none (no audible change).
- [x] Playtest and issue IDs are free or exist; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; the shared-header edit is step 1 on its own; the plan fits the size limit.
- [x] Simulation invariants untouched (audio only).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
