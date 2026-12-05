# PLAN-vgs-voice-packs: choose a voice pack in the sound settings

Status: ready
Pair: low
Backlog source: docs/backlog/add-full-vgs.md, follow-up "investigate sources for the voice lines"; developer decision in planning: "add option to audio config which pack to use (each pack is a directory and has to have correctly named waves => easy to extend also with custom/private voicepacks)"
Concept sources: guidance/unbound - gameplay.csv row "voicecommands (vgs),"especially in order to make public play more enjoyable, use the tribes-typical voice-command system""
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Second of three voice-pack plans. Needs `PLAN-vgs-voice-standin` merged (pack directories, `<stem>.wav` names, `app::k_default_voice_pack`). Can run in parallel with `PLAN-vgs-voice-import-t2` (disjoint files).

## Goal

The player picks the voice pack in the sound settings: the shipped stand-in, a pack imported from their own Tribes 2 install, or any private pack. A pack is a directory `sounds/voice/<pack>/` of `<stem>.wav` files. A pack that lacks a line, like T2 for the ten role lines it never recorded, plays the stand-in's clip for that line, so no line goes silent.

## Scope

- In:
  - the sound config key `voice_pack` (default `standin`, applied on restart);
  - `app::voicePackNameValid` and `app::loadVoicePack`, which resolve the pack under the runtime search roots and fill each line from the pack, else from `standin`;
  - `main.cpp` uses the new loader;
  - the config menu marks the key "(restart)";
  - `configs/default.sound.cfg` lists the key.
- Out:
  - switching packs live;
  - a dropdown of the installed packs (it would need `setEnumFieldChoices` before the first config parse);
  - a voice per player (all players are heard in the local player's pack);
  - the T2 importer (`PLAN-vgs-voice-import-t2`).

## Current state

After `PLAN-vgs-voice-standin`:
- `src/unbound/app/voice_samples.hpp` has `k_default_voice_pack = "standin"` and `loadVoiceSamples(pack_dir)`, which reads `pack_dir / sample_file` per line and prints `missing` or `undecodable`.
- `main.cpp` (~line 1112) calls `loadVoiceSamples(platform::resolveRuntimePath("sounds/voice/standin"))` once before the sound thread starts. The const bank goes to `runSoundThread` (pointer) and `CaptureRun` (reference).
- `src/unbound/platform/paths.hpp` (`//src/unbound/platform:paths`):
  - `runtimeSearchRoots()` returns exe dir, runfiles `_main`, `.`, then the install prefix.
  - `resolveUnder(roots, rel)` returns the first root joined with `rel` where that path exists, else `rel` unchanged.
  - So `./play` from the repo root finds a local `./sounds/voice/<pack>` (runfiles hold only `standin`), and a dist folder finds `<folder>/sounds/voice/<pack>` beside the exe.
- Config:
  - `GameConfig` (`src/unbound/config/game_config.hpp:58-66`) holds the sound percents.
  - Descriptors are in `game_config_fields.cpp:439-450` (`ConfigSection::k_sound`).
  - `StringField` is free text; the parse of an empty value is undocumented (`docs/issues/nit-26-11-24-01-stringfield-empty-value-doc.md`, not closed here).
  - `k_field_help` is a `std::array<..., 30>` (`game_config_fields.cpp:354`).
- `app/config_menu.cpp:51-73` `fieldAppliesLive`: `k_sound` returns true for every key today.
- `default_config_files_test` requires `configs/default.sound.cfg` to list exactly the section's keys and to parse without warnings.
- The dependency rules allow it: `scripts/dependency_rules.txt:11` has `app -> *`, and `app` already depends on `//src/unbound/platform:paths` (`app/BUILD.bazel:630`).

## Design

- **Config.**
  - `GameConfig::voice_pack` (`std::string`, default `"standin"`), commented with the sound percents: "the voice pack directory under sounds/voice/; lines it lacks play from standin; restart to apply".
  - Descriptor `{"voice_pack", ConfigSection::k_sound, StringField{&GameConfig::voice_pack}}` right after `voice_line_sound_percent`.
  - `k_field_help` grows to 31 with `{"voice_pack", "Voice pack: a folder under sounds/voice/. Lines it lacks play from standin. Restart to apply."}`.
  - `configs/default.sound.cfg` gets `voice_pack = standin`.
  - `fieldAppliesLive`: `case ConfigSection::k_sound: return field.key != "voice_pack";`, split out of the shared `return true` group.
- **Name rule.** A pack name has 1 to 32 characters, each `a`-`z`, `0`-`9`, `_` or `-` (engineering choice: a plain directory name, no path separators, no `..`, the same on every OS). The importer's names (`t2_male1`) satisfy it.
- **Load.** `loadVoicePack(roots, requested)` returns a `VoicePackLoad`.
  - The fallback bank is `loadVoiceSamples(resolveUnder(roots, "sounds/voice/standin"))` (its `missing`/`undecodable` lines stay).
  - If `requested` is `k_default_voice_pack`: `pack = "standin"`, `lines_from_pack` = number of filled entries, done.
  - If the name is invalid: print `[sound] voice pack '<requested>': invalid name, using 'standin'`; `pack = "standin"`, `lines_from_pack` = 0.
  - Else `dir = resolveUnder(roots, "sounds/voice/<requested>")`. If it is not an existing directory: print `[sound] voice pack '<requested>': not found, using 'standin'`; `pack = "standin"`, `lines_from_pack` = 0.
  - Else `pack = requested`, and for each line:
    - if `dir / sample_file` exists and `decodeWav` accepts it, that clip replaces the fallback entry and counts in `lines_from_pack`;
    - if it exists but does not decode, print `[sound] voice line '<requested>/<sample_file>': undecodable` and keep the fallback;
    - a missing file keeps the fallback silently.
  - Then print `[sound] voice pack '<requested>': <lines_from_pack> of <k_count> lines, the rest from 'standin'`.
  - The bank is filled once, before any thread reads it. No live swap, so no new thread ownership.
- **main.cpp.** Replace the `loadVoiceSamples` call with `loadVoicePack(platform::runtimeSearchRoots(), config.voice_pack)` and keep `voice_samples` a `const VoiceSampleBank` (moved out of the result).
- **BUILD.** `app:voice_samples` gains the dependency `//src/unbound/platform:paths`. That is a new target edge, allowed by `app -> *`.
- KEYS: unchanged. Wire, map, sim: unchanged.

### Public API sketch

```cpp
// src/unbound/app/voice_samples.hpp

/// \brief What loadVoicePack loaded.
struct VoicePackLoad {
    VoiceSampleBank bank;             ///< per line: the pack's clip, else standin's, else empty
    std::string pack;                 ///< the pack used: the requested name, or "standin"
    std::size_t lines_from_pack = 0;  ///< entries filled from `pack`'s own directory
};

/// \brief Whether `pack` can name a voice pack directory: 1 to 32 characters, each a lowercase
///   ASCII letter, a digit, '_' or '-'.
/// \detail "standin", "t2_male1", "my-pack" are valid; "", "T2", "a/b", "..", "a b" and a
///   33-character name are not. Pure.
[[nodiscard]] bool voicePackNameValid(std::string_view pack);

/// \brief Every voice line's sample from the voice pack `requested`, each line it lacks from
///   k_default_voice_pack, resolved under `roots` (as platform::resolveUnder does).
/// \detail Fallback: loadVoiceSamples(resolveUnder(roots, "sounds/voice/standin")).
///   - requested == k_default_voice_pack: that bank; pack "standin"; lines_from_pack = its
///     filled entries.
///   - !voicePackNameValid(requested), or resolveUnder(roots, "sounds/voice/<requested>") is not
///     an existing directory: the fallback bank; pack "standin"; lines_from_pack 0; one line
///     "[sound] voice pack '<requested>': invalid name, using 'standin'" or "...: not found,
///     using 'standin'".
///   - else pack == requested; for each line, the pack directory's sample_file, if it exists and
///     decodeWav accepts it, replaces the fallback entry and counts in lines_from_pack. If it
///     exists but does not decode, the fallback stays and one line "[sound] voice line
///     '<requested>/<sample_file>': undecodable" is printed. If it is missing, the fallback
///     stays and nothing is printed. Then one line "[sound] voice pack '<requested>': <n> of
///     <VoiceLineId::k_count> lines, the rest from 'standin'".
///   The first root holding the pack directory wins, even when another root also has one.
///   Reads files only; prints to stdout.
[[nodiscard]] VoicePackLoad loadVoicePack(std::vector<std::string> const& roots,
                                          std::string_view requested);
```

```cpp
// src/unbound/config/game_config.hpp, in GameConfig beside the sound percents
// voice_pack: the voice pack directory under sounds/voice/ whose clips voice lines play; lines it
// lacks play from standin. Restart to apply.
std::string voice_pack = "standin";
```

### Blast radius

| Changed header | Target | rdeps |
|---|---|---|
| `src/unbound/config/game_config.hpp` | `//src/unbound/config:config` | 114 |
| `src/unbound/app/voice_samples.hpp` | `//src/unbound/app:voice_samples` | 8 |
| `app/config_menu.cpp` (no header change) | `//src/unbound/app:config_menu` | 12 |

`game_config.hpp` gets one added member, its own step 1, API-stable.

Size: `game_config.hpp`, `game_config_fields.cpp`, `configs/default.sound.cfg`, `config_menu.cpp`, `voice_samples.hpp`, `voice_samples.cpp`, `app/BUILD.bazel`, `main.cpp`: 8 files, modules config and app. About 30 coder turns.

### Derived data

- `configs/default.sound.cfg` is updated (pinned by `default_config_files_test`).
- `configSchemaJson` gains the key automatically; the browser config UI is schema-driven (no file).
- Personal `*.sound.cfg` files without the key keep the default.
- STATUS presentation (audio bullet) and MAP (`app` `voice_samples.hpp`) are the orchestrator's.
- Nothing else.

## Acceptance criteria

- `voice_pack` is a `k_sound` `StringField` with default `standin`, listed in `configs/default.sound.cfg`, with help text; the in-game config menu's sound tab shows "(restart)" after it and after no other sound key (`fieldAppliesLive` is false only for that sound key).
- `voicePackNameValid` and `loadVoicePack` exist with the sketched Doxygen.
- `app:voice_samples` depends on `//src/unbound/platform:paths`.
- `main.cpp` loads the bank with `loadVoicePack(platform::runtimeSearchRoots(), config.voice_pack)`, and the capture path uses the same bank.
- With `voice_pack = standin`, `loadVoicePack` prints nothing, by its contract (requested == standin prints no summary) and because the standin pack is complete (smoke test below).
- `tools/run_tests.sh`, `unused_deps.py --check`, `dependency-graph.sh --check`, `check_docs_refs.py --check` are green.

## Test contract

- `voicePackNameValid`:
  - Valid: one character (`a`), 32 characters, letters with digits, `_`, `-`, `standin`.
  - Invalid: empty; 33 characters; an uppercase letter; `/`; `\`; `.` (so `..` too); a space; a non-ASCII byte.
- `loadVoicePack`: build roots in `::testing::TempDir()` with synthetic PCM16 mono WAVs (the `monoWav` helper of `voice_samples_test.cc`). Make the stand-in and the pack distinguishable by sample count or rate. Classes:
  1. `requested == "standin"`: the bank equals `loadVoiceSamples(<root>/sounds/voice/standin)`; `pack == "standin"`; `lines_from_pack` equals the filled count.
  2. Valid name, directory with a subset of files: those entries come from the pack, every other entry from standin, `lines_from_pack` equals the subset size, `pack == requested`.
  3. Valid name, no such directory under any root: the bank equals the standin bank, `pack == "standin"`, `lines_from_pack == 0`.
  4. Invalid name (`"../standin"`, `""`): same as 3.
  5. A pack file that is garbage: that entry is standin's, not counted.
  6. A line missing in both: empty entry.
  7. Two roots, the pack only in the second: found. The pack in both: the first root's clip is used.
  8. A pack name that is a regular file, not a directory: same as 3.
- Config: `voice_pack = mine` parses to `"mine"`; the default is `"standin"`; serialize/parse is a fixed point (the existing parameterised default-file tests cover it once the cfg lists the key). `fieldAppliesLive` is false for `voice_pack` and true for `voice_line_sound_percent`.
- Smoke: `loadVoicePack({<runfiles root>}, "standin")` with `data = ["//sounds:voice_samples"]` fills every entry; `lines_from_pack == VoiceLineId::k_count`.
- Do not test: the printed text, the help text, `default.sound.cfg`'s comment lines, clip contents.

## Playtest steps

- P-VGS-11 Choosing a voice pack (`./play` from the repo root, local play, any CTF map):
  1. Make a private pack. `mkdir sounds/voice/mine && cp sounds/voice/standin/oops.wav sounds/voice/mine/shazbot.wav`.
  2. Open the config menu's sound tab: `voice_pack` reads `standin` with "(restart)" after it. Set it to `mine`, save, restart.
  3. The console shows `[sound] voice pack 'mine': 1 of 47 lines, the rest from 'standin'`. Play Shazbot (V G S, then V V S) and any other line.
     - Correct: Shazbot says "Oops!", every other line is the stand-in voice.
     - Wrong: Shazbot silent or still "Shazbot!", other lines silent.
  4. Set `voice_pack = ../standin` and restart: the console says `invalid name, using 'standin'`. Set `voice_pack = nosuch`: `not found, using 'standin'`. Lines play normally both times.
  5. `git status` does not show `sounds/voice/mine/`. Set `voice_pack = standin` and delete the directory afterwards.

## Sequencing

1. `game_config.hpp`: the member and its comment. `game_config_fields.cpp`: the descriptor, and help with the array size 31. `configs/default.sound.cfg`: `voice_pack = standin`. Builds; `default_config_files_test` is green.
2. `config_menu.cpp` `fieldAppliesLive`: the `k_sound` case as in Design.
3. `voice_samples.hpp/.cpp`: `VoicePackLoad`, `voicePackNameValid`, `loadVoicePack` (a private helper in the `.cpp` reads and decodes one file, shared with `loadVoiceSamples`). `app/BUILD.bazel`: `:voice_samples` dep `//src/unbound/platform:paths`.
4. `main.cpp`: switch to `loadVoicePack`.

Parallel with `PLAN-vgs-voice-import-t2`: disjoint files.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real (none: every input is handled).
- [x] Every number has a source (47 = `VoiceLineId::k_count`, probe vgs-voice-3 S1; 32-character name limit: engineering choice).
- [x] Every "Current state" claim is cited from code read for this plan.
- [x] No geometric or search premise; no probe needed beyond `PLAN-vgs-voice-standin`'s.
- [x] P-VGS-11 is free; no issue IDs named except 26-11-24-01, which exists and stays open.
- [x] New edge `app:voice_samples` to `platform:paths` is allowed (`app -> *`).
- [x] Blast radius filled; the config header is step 1 alone; 8 files, 2 modules.
- [x] No sim change.
- [x] Acceptance criteria and test contract cover every "In" line.
- [x] Open questions empty.
