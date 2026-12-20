# PLAN-voice-grab-call-words: the capper's grab calls speak their directions and time

Status: ready
Pair: normal
Backlog source: docs/backlog/advent-19-improve.md: "=> before re-recording, write a short plan to extend the vgs voice of the capper to inrorporate a) the directions and b) the time". Runway `docs/plans/PLAN-RUNWAY-advent-19.md`, piece 8.
Concept sources: none (voice presentation; the call texts are `unbound/game/voice_line.hpp`'s table)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

The three capper grab calls say what their chat text says:
- `VR8` says "Grabbing! In forty seconds.";
- `VRWS4` says "Grabbing! Back to front, in twenty seconds.";
- `VRQ0` says "Grabbing! Exit west.".

Today each of them plays one "Grabbing!" clip.
Decision (developer, 2026-12-20): each call is composed at play time from the line's own clip followed by short word clips. Every stand-in pack gets 17 word clips.

## Scope

- In:
  - new `unbound/game/voice_words.hpp/.cpp`: the word enum, the clip index space and the composition rule;
  - `SoundEvent` carries the call's arguments;
  - `voiceLineSound` fills them;
  - the mixer concatenates the clips;
  - the voice pack loader loads the word clips;
  - `tools/voice/generate_standin.py` gets a `WORDS` table and `--words-only`;
  - 17 new wavs in each of the six stand-in packs;
  - `sounds/voice/README.md`.
- Out:
  - Every other line with arguments (`k_attack_via`, `k_roaming`, `k_incoming_from`, `k_capper_incoming`) keeps its single clip.
  - The 48 existing clips: not regenerated, byte for byte unchanged.
  - `voice_line.hpp` is not touched: it has 498 dependents.
  - A T2-imported pack: it has no word clips, so its calls stay as they are today (see the loader rule).

## Current state

- `VoiceLineId` (`unbound/game/voice_line.hpp`):
  - `k_grab_route` text "Grabbing, {d2} to {d1}" / timed "Grabbing, {d2} to {d1}, in {s}s", shape `k_two_directions_time`;
  - `k_grab_exit` "Grabbing, exit {d1}" / "Grabbing, exit {d1}, in {s}s", `k_direction_time`;
  - `k_grab_time` "Grabbing!" / "Grabbing in {s}s", `k_time`.
  - Each line has one `sample_file` "<stem>.wav". The header says "A line with arguments has one clip, its base phrase."
- `VoiceDirection`: k_none, k_front, k_back, k_left, k_right, k_west, k_east (wire bytes 0..6).
- `k_voice_time_step_s = 5`, `k_voice_time_steps = 9`.
- `VoiceCall{line, audience, placement, direction, direction2, time_step}`: `direction` is the "to" of a route and `direction2` its "from".
- `voiceCallText` (`voice_rules.hpp`): {k_grab_route, front, back, 4} gives "Grabbing, back to front, in 20s".
- `tools/voice/generate_standin.py` `LINES`: `grab_route`, `grab_exit` and `grab_time` all speak "Grabbing!".
  - Clips are shaped by `shape()`: trimmed with 30 ms pad, 5 ms fades, peak -3 dBFS, PCM16 mono at 24000 Hz.
  - `main` writes every `LINES` entry.
  - The Kokoro install is `generated/kokoro/venv/bin/python` with `generated/kokoro/models/kokoro-v1.0.onnx` and `voices-v1.0.bin`. The voices per pack are in `sounds/voice/README.md`.
- `sounds/BUILD.bazel` `:voice_samples` globs `voice/standin_*/*.wav`, so new files are packaged without a BUILD change.
- `src/unbound/audio/sound_types.hpp`:
  - `VoiceSampleBank = std::array<std::optional<PcmClip>, VoiceLineId::k_count>`;
  - `VoiceBanks` = 6 of them;
  - `SoundEvent` has `voice_line`, `voice_placement` and `voice_bank`.
- `SoundMixer` (`audio/sound_mixer.cpp:54-63`):
  - The constructor resamples and scales by `k_voice_line_gain` every filled entry of every bank into `m_voice_clips[bank][i]`, an array sized `VoiceLineId::k_count` (`sound_mixer.hpp:179-182`).
  - `push` (`:226-230`) takes `m_voice_clips[voice_bank][voice_line]` and drops the event when it is null. The pcm feeds `OneShotVoice` (reversed when `event.reversed`).
  - `push` already allocates: `make_unique<OneShotVoice>` and the cue cache.
- `voiceLineSound` (`session/voice_feed.cpp:44`) is the only producer that sets `voice_line`. Live play and replay/capture playback (`playbackVoiceSounds`) both go through it.
- `loadVoiceSamples` and `loadVoicePack` (`app/voice_samples.cpp:66-136`) loop over `bank.size()` with `voiceLineDescription(i).sample_file`.
  - `loadVoicePack` prints "[sound] voice pack '<p>': <n> of <VoiceLineId::k_count> lines, the rest from '<fallback>'".
  - A requested pack's file replaces the fallback entry line by line.
- Offline capture (`app/capture_audio`) mixes through `SoundMixer`, so captures get the composed calls without any change there.

## Design

### Words and the composition rule (`unbound/game/voice_words.hpp`, new leaf)

The words are, in order:
- `k_front`, `k_back`, `k_left`, `k_right`, `k_west`, `k_east`;
- `k_to`, `k_exit`;
- `k_in_5s`, `k_in_10s`, … `k_in_45s` (9).

`k_count` = 17.

The clip index space puts every line first, then every word:
- `voiceLineClip(line) = size_t(line)`;
- `voiceWordClip(word) = VoiceLineId::k_count + size_t(word)`;
- `k_voice_clip_count = VoiceLineId::k_count + VoiceWord::k_count`.

`voiceCallClips(call)` gives the clip sequence. Each word is appended only when its argument is valid: a direction in [k_front, k_east] and a time step in [1, 9].

| line | sequence |
|---|---|
| `k_grab_time` | line, in_{s} |
| `k_grab_exit` | line, exit, d1, in_{s} |
| `k_grab_route` | line, d2, to, d1, in_{s} |
| every other line | line |

Here d1 = `direction`, d2 = `direction2`, and in_{s} = `k_in_5s + (time_step − 1)`. So a route reads "from … to …", the order of its chat text.

Word files are `word_<stem>.wav`:
- `word_front.wav` … `word_east.wav`;
- `word_to.wav`, `word_exit.wav`;
- `word_in_5s.wav` … `word_in_45s.wav`.

No line's stem starts with `word_`, so the names cannot collide.

### `SoundEvent` (`audio/sound_types.hpp`)

- `VoiceSampleBank` becomes `std::array<std::optional<PcmClip>, k_voice_clip_count>`, indexed by `voiceLineClip` / `voiceWordClip`.
- `SoundEvent` gains three fields, read by `k_voice_line` only:
  - `VoiceDirection voice_direction = k_none`;
  - `VoiceDirection voice_direction2 = k_none`;
  - `std::uint8_t voice_time_step = 0`.

### Mixer

- `m_voice_clips` is sized `k_voice_clip_count`. The constructor prepares every filled entry, as it does now.
- `push` for `k_voice_line`:
  1. `seq = voiceCallClips({line, …, voice_direction, voice_direction2, voice_time_step})`.
  2. If the line's own clip is null, the event is dropped, as today.
  3. If `seq` has more than one entry and every word clip of it is present in that bank, the pcm is a new vector: the prepared clips of `seq` joined end to end, with no gap or crossfade (each clip already has a 30 ms pad and 5 ms fades).
  4. Otherwise the pcm is the line's own clip alone.
- `reversed` plays the joined pcm backwards. No cache: a call is built on each push.

### Loader

- `loadVoiceSamples(dir)` loads every clip index: line files as today, word files by `voiceWordFile`. A missing or undecodable word prints the same "missing" / "undecodable" lines with the word's file name.
- In `loadVoicePack`, with a requested pack in use (it is not the fallback, and its directory exists):
  - Lines are taken as today.
  - Words are all or nothing. When the requested directory has every one of the 17 word files and each one decodes, all 17 replace the fallback's. Otherwise all 17 word entries of the bank are cleared.
  - The point: a foreign pack never mixes its own "Grabbing!" with a stand-in voice's words. It plays the bare line, as today.
- `lines_from_pack` and the console line count lines only (`VoiceLineId::k_count`), unchanged.
- New field `bool words_from_pack`: true when the requested pack supplied the words; false otherwise, including when requested == fallback.

### Stand-in packs

`generate_standin.py`:
- gains `WORDS = [(stem, text), …]` in enum order. The texts:
  - "front", "back", "left", "right", "west", "east";
  - "to", "exit";
  - "in five seconds", "in ten seconds", "in fifteen seconds", "in twenty seconds", "in twenty-five seconds", "in thirty seconds", "in thirty-five seconds", "in forty seconds", "in forty-five seconds".

  Each stem is "word_" + the enumerator name without `k_`.
- `main`: writes `LINES` then `WORDS`. A new flag `--words-only` writes `WORDS` alone.
- The six packs are filled with `--words-only`, with each pack's voice from the README table. Run with `generated/kokoro/venv/bin/python` and the two model files under `generated/kokoro/models/`.
- `sounds/voice/README.md`:
  - 65 clips per pack;
  - the "Spoken text" section: a capper grab line is its base phrase followed by word clips, as `voiceCallClips` gives them;
  - the `--words-only` command.

### Public API sketch

`unbound/game/voice_words.hpp` (target `//unbound/game:voice_words`, srcs `voice_words.cpp`, deps `:voice_line`):

```cpp
/// \brief A word clip a composed voice call appends after its line's own clip.
enum class VoiceWord : std::uint8_t {
    k_front, k_back, k_left, k_right, k_west, k_east, k_to, k_exit,
    k_in_5s, k_in_10s, k_in_15s, k_in_20s, k_in_25s, k_in_30s, k_in_35s, k_in_40s, k_in_45s,
    k_count,
};

/// \brief How many clips a voice bank holds: every line, then every word.
inline constexpr std::size_t k_voice_clip_count =
    static_cast<std::size_t>(VoiceLineId::k_count) + static_cast<std::size_t>(VoiceWord::k_count);

/// \brief A bank index of a line's own clip: `size_t(line)`.
/// \pre line < VoiceLineId::k_count.
[[nodiscard]] constexpr std::size_t voiceLineClip(VoiceLineId line);

/// \brief A bank index of a word's clip: `VoiceLineId::k_count + size_t(word)`.
/// \pre word < VoiceWord::k_count.
[[nodiscard]] constexpr std::size_t voiceWordClip(VoiceWord word);

/// \brief The file of `word` inside a voice pack directory: "word_" + the enumerator name
///   without `k_` + ".wav" (e.g. "word_front.wav", "word_in_40s.wav").
/// \pre word < VoiceWord::k_count.
[[nodiscard]] std::string_view voiceWordFile(VoiceWord word);

/// \brief The file of bank index `clip`: the line's `sample_file` below VoiceLineId::k_count,
///   else voiceWordFile of the word.
/// \pre clip < k_voice_clip_count.
[[nodiscard]] std::string_view voiceClipFile(std::size_t clip);

/// \brief The bank indices a call plays, in order (at most 5).
struct VoiceClipSequence {
    std::array<std::size_t, 5> clips{};
    std::size_t size = 0;
    bool operator==(VoiceClipSequence const&) const = default;
};

/// \brief The clips `call` plays: its line's clip, then for the capper grab lines the words of
///   its arguments.
/// \detail k_grab_time: line, in_s. k_grab_exit: line, exit, d1, in_s. k_grab_route: line, d2,
///   to, d1, in_s. Every other line: line alone, whatever its arguments. d1 = call.direction,
///   d2 = call.direction2, in_s = k_in_5s + (time_step - 1). A direction word is appended only
///   for a direction in [k_front, k_east] (k_none or >= k_count: left out); in_s only for
///   time_step in [1, k_voice_time_steps] (0 or larger: left out). `k_exit` and `k_to` are
///   appended whenever their line is, independent of the arguments. Examples:
///   {k_grab_time, step 8} -> [grab_time, in_40s]; {k_grab_route, front, back, 4} ->
///   [grab_route, back, to, front, in_20s]; {k_grab_exit, west, -, 0} -> [grab_exit, exit,
///   west]; {k_grab_time, step 0} -> [grab_time]; {k_attack_via, west} -> [attack_via]. Pure.
/// \pre call.line < VoiceLineId::k_count.
[[nodiscard]] VoiceClipSequence voiceCallClips(VoiceCall const& call);
```

`src/unbound/audio/sound_types.hpp` (deps gain `//unbound/game:voice_words`):

```cpp
/// \brief Every voice clip of one bank, indexed by voiceLineClip / voiceWordClip; an empty
///   entry has none.
using VoiceSampleBank = std::array<std::optional<PcmClip>, k_voice_clip_count>;

// SoundEvent, after voice_bank:
    /// \brief Read by k_voice_line only: the call's arguments (VoiceCall::direction, direction2,
    ///   time_step), which pick the word clips voiceCallClips appends.
    VoiceDirection voice_direction = VoiceDirection::k_none;
    VoiceDirection voice_direction2 = VoiceDirection::k_none;
    std::uint8_t voice_time_step = 0;
```

`SoundMixer::push` doc, the k_voice_line sentence replaced:

> A k_voice_line plays, in bank event.voice_bank, the clips of voiceCallClips({voice_line, -, -, voice_direction, voice_direction2, voice_time_step}). When the line's own clip is present and the sequence has more than one entry and every one of them is present, the prepared clips are joined end to end into one pcm, with no gap. When only the line's clip is present, it plays alone. The pcm plays backwards when event.reversed. It is dropped when voice_bank >= k_voice_bank_count or that bank has no clip for the line, even if another bank has one.

`SoundMixer(int, VoiceBanks const&)` doc: every filled entry of every bank, lines and words, is resampled and scaled by `k_voice_line_gain`, as now.

`voiceLineSound` doc (`session/voice_feed.hpp`): it adds "`voice_direction = call.direction`, `voice_direction2 = call.direction2`, `voice_time_step = call.time_step`".

`src/unbound/app/voice_samples.hpp`:
- `loadVoiceSamples`: "every clip index's file (voiceClipFile)". The missing and undecodable lines name that file.
- `loadVoicePack`, with the requested pack used:
  - "Words (indices voiceWordClip(w)) are all or none. When the pack directory has every voiceWordFile and each decodes, all of them replace the fallback's and `words_from_pack` is true. Otherwise every word entry is emptied, and an undecodable word file prints its "undecodable" line."
  - `lines_from_pack` and the console line count line entries only.
- `VoicePackLoad` gains `bool words_from_pack = false;`.

### Blast radius

`bazel query 'rdeps(//..., T)' | wc -l`, 2026-12-20:

| target | dependents |
|---|---|
| `//unbound/game:voice_words` | new, 0 |
| `//src/unbound/audio:sound_types` | 145 |
| `//src/unbound/audio:sound` | 93 |
| `//src/unbound/session:voice_feed` | 62 |
| `//src/unbound/app:voice_samples` | 12 |

`//unbound/game:voice_line` (498) is not touched.

- Files: `voice_words.hpp/.cpp`, `unbound/game/BUILD.bazel`, `sound_types.hpp`, `audio/BUILD.bazel`, `sound_mixer.hpp/.cpp`, `voice_feed.hpp/.cpp`, `voice_samples.hpp/.cpp`, `generate_standin.py`, `sounds/voice/README.md`, and 102 wavs.
- About 60–90 coder turns.

### Derived data

- The six stand-in packs gain 17 files each.
- No wire, snapshot, kernel or replay format change: replays carry the call, and the sound is composed when it plays.
- Earlier advent captures are not re-made; piece 10 re-records video 19's.

## Acceptance criteria

- `voiceCallClips` gives the sequences of the table for every capper grab line, and the line alone for every other line (`voice_words_test.cc`).
- A mixer with a bank whose line clip and word clips have known lengths plays, for a `k_grab_route` event with both directions and a time step, a one-shot that lasts the sum of the 5 prepared lengths. With one word clip missing it lasts the line's length alone (`sound_mixer_test.cc`).
- `loadVoicePack` on a requested pack with all 17 words takes them (`words_from_pack` true). On one missing a word, every word entry is empty (`voice_samples_test.cc`).
- `sounds/voice/standin_*/` each hold 65 wavs; the 48 old files are unchanged (`git diff --stat` shows only additions under `sounds/voice/`).
- `female_voice_smoke_test` and the existing voice tests pass.

## Test contract

- `voiceCallClips`:
  - each grab line with every argument valid;
  - each with time step 0;
  - k_grab_route and k_grab_exit with a k_none direction, which leaves out that word only;
  - time step 10, which leaves out in_s;
  - a non-capper line with arguments, which gives the line only;
  - two time-step boundaries: 1 → in_5s and 9 → in_45s.
- `voiceLineClip` / `voiceWordClip`: distinct, and together they cover `[0, k_voice_clip_count)`.
- `voiceWordFile`: every word's file is distinct, starts with "word_", ends ".wav", and equals no line's `sample_file`.
- `SoundMixer::push`, `k_voice_line`:
  - a composed call's length is the sum of its clips' lengths;
  - a missing word plays the line alone;
  - a missing line clip drops the event;
  - `reversed` composes and reverses;
  - with `voice_time_step` 0 on k_grab_time, the line alone.
- `voiceLineSound`: copies the three arguments from `delivery.call`.
- `loadVoicePack`: requested == fallback (`words_from_pack` false, the words from the fallback); requested with all words; requested with one word missing (all word entries empty); requested with one word undecodable (all empty and one "undecodable" line).
- `generate_standin.py`:
  - `WORDS` stems equal "word_" + each `VoiceWord` name in enum order, as a Python-side list check against the file names above;
  - `--words-only` with an unknown faction is still an argparse error before the kokoro import.
- Smoke: `female_voice_smoke_test` loads the shipped banks. It must still find every line, and now every word, in all six packs.
- Do not test the spoken audio, the Kokoro texts or exact sample values.

## Playtest steps

`P-AUD-28` (new) — grab calls speak their arguments:
- Setup: `./play --host`, ctf, pick the capper role, CORE team.
- Say `V R 8`, then `V R W S 4`, then `V R Q 0`.
- Correct: you hear "Grabbing! In forty seconds.", then "Grabbing! Back to front, in twenty seconds.", then "Grabbing! Exit west.". The words follow without a gap longer than a short breath, in the same voice. Repeat on DEEP and as a female suit: the same with each faction's voice.
- Wrong: a word in another voice; a missing time; the words before "Grabbing!".
- Known: the joins sound like separately spoken words; this is a stand-in.

## Sequencing

1. `voice_words.hpp/.cpp` and its BUILD block. Builds on its own. Commit "Voice: grab call word clips and their composition rule".
2. `sound_types.hpp`, with the bank size and the `SoundEvent` fields, plus the `audio/BUILD.bazel` dep. `sound_mixer.hpp/.cpp`: the clip array size and the composition in `push`. `voice_feed.cpp/.hpp`. `voice_samples.hpp/.cpp`: the clip loop over `k_voice_clip_count` and the word rule. One commit, since the bank type change touches all of them: "Voice: grab calls play their word clips".
3. `generate_standin.py`: `WORDS` and `--words-only`. Run it six times, outside the sandbox if Kokoro needs it, writing into `sounds/voice/standin_*`. Update `sounds/voice/README.md`. Commit "Voice: word clips in the stand-in packs".

## Open questions

None.

## Out of scope / follow-ups

- The other lines with arguments (`k_attack_via`, `k_roaming`, `k_incoming_from`, `k_capper_incoming`) could speak their words the same way. That needs extra words: "via", "from" and "incoming in". Not asked for.
- A crossfade or a shorter pad at the joins, if the playtest finds them choppy.
