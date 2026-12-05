# PLAN-vgs-voice-standin: a generated stand-in voice pack for every voice line

Status: ready
Pair: low
Backlog source: docs/backlog/add-full-vgs.md, follow-up "investigate sources for the voice lines (should be available from t1/t2/ta, except some of the new role-dependent ones)"
Concept sources: guidance/unbound - gameplay.csv row "voicecommands (vgs),"especially in order to make public play more enjoyable, use the tribes-typical voice-command system""
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

First of three voice-pack plans. Next: `PLAN-vgs-voice-packs` (the `voice_pack` sound option, per-line fallback to this pack) and `PLAN-vgs-voice-import-t2` (the Tribes 2 importer); both need this plan merged and can run in parallel with each other.

## Goal

Every one of the 47 voice lines gets a spoken clip, so the voice menu is heard and not only read in the playtest. The clips are generated with Kokoro-82M (Apache-2.0 weights), so they can be committed and shipped. The one existing clip, `sounds/voice/shazbot.wav`, came from a soundboard with no licence and is removed. Packs become directories (`sounds/voice/<pack>/<stem>.wav`), which the next two plans build on.

## Scope

- In: `sounds/voice/standin/` with 47 generated WAVs and a provenance README; `sounds/voice/shazbot.wav` deleted; every `k_voice_lines` row names its pack-relative file `<stem>.wav`; the loader reads one pack directory; `.gitignore` keeps every other pack out of git; the Bazel glob and both dist layout tests follow the subdirectory; `tools/voice/generate_standin.py`, the generator.
- Out: choosing a pack (`PLAN-vgs-voice-packs`); importing T2 (`PLAN-vgs-voice-import-t2`); spoken arguments (directions and seconds) for the five argument lines: they speak their base phrase only (developer decision), and spoken arguments are a later backlog item; any mixer or volume change.

## Current state

- `unbound/game/voice_line.hpp` (`//unbound/game:voice_line`, header-only): `VoiceLineId` has 47 enumerators before `k_count` (probe vgs-voice-3 S1). `VoiceLineDescription::sample_file` is "relative to `sounds/`; empty: no recording". Only `k_shazbot` has one (`"voice/shazbot.wav"`); the other 46 rows have `""`.
- `src/unbound/app/voice_samples.hpp`: `loadVoiceSamples(sounds_dir)` reads `sounds_dir / sample_file` for each line, `decodeWav`s it and prints `[sound] voice line '<sample_file>': missing` or `...: undecodable`. An empty `sample_file` stays silent.
- `src/unbound/app/main.cpp:1112-1113`: `loadVoiceSamples(unbound::platform::resolveRuntimePath("sounds"))`, loaded once at start-up. The same bank feeds the sound thread and `CaptureRun`.
- `sounds/BUILD.bazel` `:voice_samples` = `glob(["voice/*.wav"])`. It is a data dependency of `app:main`, `audio:sample_bank_test` and dist `:data_sounds` (prefix `unbound/sounds`, `strip_prefix.from_pkg()`).
- `src/unbound/audio/sample_bank_test.cc:139-150` `AcceptsTheShippedVoiceSample` opens `sounds/voice/shazbot.wav`.
- `unbound/game/voice_rate_test.cc:15-25` asserts that only `k_shazbot` has a sample.
- `dist/layout_test.py:32-34` and `dist/linux_layout_test.py:25` list `os.listdir("sounds/voice")` for `.wav` files, which is not recursive.
- `decodeWav` (`audio/sample_bank.hpp`) accepts RIFF PCM tag 1, 1 channel, 16 bit, any rate from 1 to INT_MAX. The mixer resamples (`resampleLinear`).
- `.gitignore` has no `sounds/` entry.

## Design

- **Generated clips.** These come from probe **vgs-voice-3** (`generated/probe/vgs-voice-3/`, BASE 3721214).
  - Generator: kokoro-onnx 0.4.7, model `kokoro-v1.0.onnx` (sha256 7d5df8ec…36a6c5), `voices-v1.0.bin` (sha256 bca610b8…1fbf7d), voice `am_michael`, `lang="en-us"`, speed 1.0.
  - Each clip is trimmed to the span above 0.01 plus 30 ms on each side, then peak-normalized to 0.708 (-3 dBFS).
  - Result: 47 files, all `tag=1 ch=1 rate=24000 bits=16`, durations 0.52 s (`no`) to 1.75 s (`will_capture`), every peak 23199. Sanity lines S1 (47 enumerators), S2 (stems in enumerator order) and S3 (peaks) passed, and the prober fixed nothing.
  - The WAVs are at `generated/probe/vgs-voice-3/standin/*.wav`. The generator script is `generated/probe/vgs-voice-3/probe.patch`, which adds `tools/voice/generate_standin.py`.
- **File naming.** Every line's file is `<stem>.wav`, where the stem is the enumerator name without `k_` (`k_dont_know` → `dont_know.wav`). The path is relative to a pack directory `sounds/voice/<pack>/`. The shipped pack is `standin`.
  - Argument lines speak their base phrase: `grab_route` and `grab_exit` "Grabbing!", `attack_via` "Attacking!", `roaming` "Roaming!", `capper_incoming` "Enemy capper incoming!", `incoming_from` "Incoming!".
- **Module edits.**
  - `unbound/game/voice_line.hpp`: change the data only (the 47 `sample_file` strings and two doc comments). Every signature stays as it is.
  - `src/unbound/app/voice_samples.hpp/.cpp`: rename the parameter to `pack_dir` and update the doc. Add `k_default_voice_pack`.
  - `src/unbound/app/main.cpp`: change the one call.
  - No new dependency edge.
- **Git and packaging.**
  - `.gitignore` gets
    ```
    # Voice packs other than the shipped stand-in are local (imported or private), never committed.
    /sounds/voice/*
    !/sounds/voice/standin/
    ```
  - `sounds/BUILD.bazel` globs `voice/standin/*.wav` explicitly, so a local pack on disk never enters runfiles or a dist package.
  - `sounds/voice/standin/README.md` (not globbed, not shipped) records how the pack was generated: the generator command, Kokoro-82M Apache-2.0, kokoro-onnx 0.4.7, voice `am_michael`, the two model sha256 values, the spoken text rule for argument lines. It is written in the present tense and names no plan.
- No config key, no binding, no wire or map change. Threads are unchanged: the bank is still loaded once before the sound thread starts.

### Public API sketch

```cpp
// unbound/game/voice_line.hpp
/// \brief A line's texts, its argument shape and its sample file.
/// \detail `text` is the full chat text of a k_none line, else the template voiceCallText fills
///   (`{d1}`, `{d2}`) when no time is given. `timed_text` is the template for time_step >= 1
///   (`{d1}`, `{d2}`, `{s}`); it is non-empty exactly for the shapes with a time.
///   `sample_file` is the clip's file name inside a voice pack directory (`sounds/voice/<pack>/`):
///   the enumerator's name without `k_`, plus `.wav`, for every line (no directory part, unique
///   across lines). A line with arguments has one clip, its base phrase.
struct VoiceLineDescription { /* unchanged members */ };

/// \brief Every line by VoiceLineId; each line's sample_file is "<enumerator without k_>.wav";
///   k_grab_route is k_two_directions_time, k_grab_exit k_direction_time, k_attack_via,
///   k_roaming and k_incoming_from k_direction, k_capper_incoming k_time, every other line k_none.
inline constexpr std::array<VoiceLineDescription, ...> k_voice_lines{...};

// src/unbound/app/voice_samples.hpp
/// \brief The voice pack the game ships and falls back to: the directory sounds/voice/standin.
inline constexpr std::string_view k_default_voice_pack = "standin";

/// \brief Every voice line's sample: `pack_dir` / voiceLineDescription(line).sample_file read
///   whole and decodeWav'd. A missing or undecodable file leaves that entry empty and prints one
///   line "[sound] voice line '<sample_file>': missing" or "...: undecodable". A line whose
///   sample_file is empty is left without a clip and prints nothing.
[[nodiscard]] VoiceSampleBank loadVoiceSamples(std::filesystem::path const& pack_dir);
```

`main.cpp` calls `loadVoiceSamples(platform::resolveRuntimePath("sounds/voice/" + std::string(app::k_default_voice_pack)))`.

`tools/voice/generate_standin.py` is applied verbatim from the probe patch. Its contract is its own docstring and its usage line, `generate_standin.py --model M --voices V --out DIR [--voice am_michael]`.

### Blast radius

| Changed header | Target | rdeps |
|---|---|---|
| `unbound/game/voice_line.hpp` | `//unbound/game:voice_line` | 283 of 1764 |
| `src/unbound/app/voice_samples.hpp` | `//src/unbound/app:voice_samples` | 8 |
| `sounds/BUILD.bazel` glob | `//sounds:voice_samples` | 12 |

`voice_line.hpp` is changed in a data-only step of its own (step 1), with every signature kept. It rebuilds 283 targets once.

Size: 11 changed text files (`voice_line.hpp`, `voice_rate_test.cc`, `voice_samples.hpp`, `voice_samples.cpp`, `main.cpp`, `sample_bank_test.cc`, `sounds/BUILD.bazel`, `.gitignore`, `dist/layout_test.py`, `dist/linux_layout_test.py`, the README), plus the generator script, 47 added WAVs and 1 deleted WAV. Modules: game (data), app, audio (test path), sounds/dist/tools (no C++). About 30 coder turns.

### Derived data

- STATUS (`docs/status/presentation.md`, audio bullet) and MAP (`sounds/` line: `voice/*.wav`) name the old layout; the orchestrator updates them.
- No snapshot version, kernel hash, map or layout depends on voice samples, and the wire carries only `VoiceLineId`.

## Acceptance criteria

- `git ls-files sounds/` lists exactly `sounds/BUILD.bazel`, `sounds/voice/standin/README.md` and one `sounds/voice/standin/<stem>.wav` per `VoiceLineId` below `k_count`. `sounds/voice/shazbot.wav` is gone.
- Each `k_voice_lines[i].sample_file` equals the enumerator name of `i` without `k_` plus `.wav`.
- Every committed WAV is byte-identical to the file of the same name in `generated/probe/vgs-voice-3/standin/`, or was regenerated by the fallback command in Sequencing step 2.
- `loadVoiceSamples` on the runfiles directory `sounds/voice/standin` fills every entry (test, below).
- `git check-ignore sounds/voice/t2_male1/x.wav` reports it ignored; `git check-ignore sounds/voice/standin/x.wav` does not.
- `bazel test //dist:layout_test //dist:linux_layout_test //src/unbound/audio:sample_bank_test //unbound/game:voice_rate_test //src/unbound/app:voice_samples_test` pass.
  - `dist/data_zip.zip` holds `unbound/sounds/voice/standin/<stem>.wav` for each committed WAV and no other `unbound/sounds/` entry.
- `tools/voice/generate_standin.py` equals the file in `generated/probe/vgs-voice-3/probe.patch`.
- `tools/run_tests.sh` and the four merge-gate scripts are green.

## Test contract

- `loadVoiceSamples(pack_dir)`:
  - Equivalence classes: a directory holding a valid PCM16 mono WAV named by a line's `sample_file` fills that entry with its rate and sample count; a missing file leaves the entry empty; an undecodable file leaves it empty; a directory that does not exist leaves every entry empty.
  - The existing tests (they write `dir / sample_file` of `k_shazbot`) stay valid.
- `k_voice_lines` relations:
  - Every `sample_file` is non-empty, ends in `.wav` and contains no `/`.
  - All 47 are pairwise different.
  - Replace the obsolete "only shazbot" assertion in `voice_rate_test.cc` with these.
- Smoke: `voice_samples_test` gets the data dependency `//sounds:voice_samples` and asserts that `loadVoiceSamples("sounds/voice/standin")` (runfiles-relative) gives every entry with `sample_rate > 0` and non-empty samples.
- `sample_bank_test` `AcceptsTheShippedVoiceSample` reads `sounds/voice/standin/shazbot.wav`.
- Do not test:
  - durations, peaks, the 24000 Hz rate, the TTS voice or the spoken words;
  - `generate_standin.py`, which needs the Kokoro model and is a developer tool;
  - the README text.

## Playtest steps

- P-VGS-10 Stand-in voice pack: `./play`, local play on any CTF map, default sound settings, headphones.
  - Open the voice menu and play every line of Vicinity, Global, Basics, Flag, Taunt and Compliment, then pick a role and play each role line, including one with a direction and one with a time.
  - Correct: every line is spoken by one calm male voice, the words match the chat text (argument lines say only "Grabbing!", "Attacking!", "Roaming!", "Enemy capper incoming!" or "Incoming!"), no clip starts cut off, and none is clearly louder than the others.
  - Wrong: a silent line, a console line `[sound] voice line '...': missing`, or a clipped start.
  - Over-corrected: long silent gaps before or after a line.

## Sequencing

1. `unbound/game/voice_line.hpp`: set the 47 `sample_file` strings to `"<stem>.wav"` and update the two Doxygen comments as sketched. In `unbound/game/voice_rate_test.cc` delete the line `EXPECT_EQ(!d.sample_file.empty(), line == VoiceLineId::k_shazbot) << i;` and rename the test to `EveryLineHasTextAndAWavSample`, because it pins the replaced contract. Builds alone; no test reads a sample through `sample_file` from the runfiles yet.
2. Add the pack and the generator:
   - `git rm sounds/voice/shazbot.wav`.
   - `mkdir -p sounds/voice/standin && cp generated/probe/vgs-voice-3/standin/*.wav sounds/voice/standin/` (the main checkout's `/ai/unbound/generated/`).
   - `git apply /ai/unbound/generated/probe/vgs-voice-3/probe.patch`, which adds `tools/voice/generate_standin.py`.
   - Fallback if the probe directory is gone: `/ai/unbound/generated/kokoro/venv/bin/python -I tools/voice/generate_standin.py --model /ai/unbound/generated/kokoro/models/kokoro-v1.0.onnx --voices /ai/unbound/generated/kokoro/models/voices-v1.0.bin --out sounds/voice/standin`.
   - Write `sounds/voice/standin/README.md`.
   - `.gitignore` block as in Design.
   - `sounds/BUILD.bazel`: `glob(["voice/standin/*.wav"])`; the comment names the pack layout `voice/<pack>/<stem>.wav` and says only the stand-in pack is packaged.
   - In the same commit, because the moved file breaks them otherwise:
     - `src/unbound/audio/sample_bank_test.cc`: change the path to `sounds/voice/standin/shazbot.wav` (both strings).
     - `dist/layout_test.py` and `dist/linux_layout_test.py`: build the expected sounds set by walking `sounds/` recursively (`os.walk`) for every `.wav`, as `unbound/sounds/<path relative to sounds/>`. Keep the "produced no .wav files" assertion, and update both docstrings where they describe `sounds/voice` as flat.
3. `voice_samples.hpp/.cpp`: rename the parameter to `pack_dir`, update the doc, add `k_default_voice_pack`. `main.cpp:1113` loads the standin directory as sketched (check that `<string>` is included).

Every step builds and leaves `tools/run_tests.sh` green. Between steps 1 and 3 the game prints one `missing` line per voice line at start-up, because it still looks in `sounds/`; step 3 ends that. Commit the steps in this order.

Runs after `PLAN-vgs-timer-boxes` or beside it: the file sets are disjoint (`main.cpp` is not in timer-boxes' list; check `git diff --stat` before starting).

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Probe result cited (vgs-voice-3, BASE 3721214, S1–S3 passed, no fixes); derived data listed.
- [x] Playtest and issue IDs are free or exist; no scene shots; no "with tests" in coder steps.
- [x] No new dependency edge.
- [x] Blast radius filled in; the shared-header edit is step 1 alone; the plan fits the size limit.
- [x] Simulation invariants untouched (no sim change).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
