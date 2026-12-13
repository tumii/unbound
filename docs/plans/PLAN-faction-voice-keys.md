# PLAN-faction-voice-keys: a voice pack key per faction

Status: ready
Pair: normal
Backlog source: none (developer request in a planning session: DEEP keeps an American voice, CORE gets a British one, MERC an Australian one; "pack key per faction"); fifth and last of the series voice-resample-sinc, faction-voice-standins, voice-banks, faction-voice-routing, faction-voice-keys
Concept sources: none (voice casting and a sound setting)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

Each faction's voice is a sound setting of its own: `voice_pack_deep`, `voice_pack_core`, `voice_pack_merc` name the pack each faction speaks with, by default the generated stand-ins (DEEP American, CORE British, MERC a placeholder).
With PLAN-faction-voice-routing this makes a line tell by ear which side spoke, and an imported Tribes 2 set can replace one faction's voice without touching the others.

## Scope

- In: the three config keys replace `voice_pack`; `loadVoicePack` takes its fallback pack; `loadVoiceBanks` and `voicePacksOf` load one pack per bank; `app/main.cpp` uses them; the sound tab marks the three keys "(restart)"; the old `sounds/voice/standin/` pack, `k_default_voice_pack` and the `voice_pack` key are gone; the importer's hint and the dist READMEs name the new keys.
- Out: an Australian voice (follow-up: needs a TTS engine with an en-AU voice, Kokoro has none); a migration of a user's old `voice_pack` line (it warns once per start as an unknown key, see Design); per-bot or per-player voices.

## Current state

- `config/game_config.hpp:67-69`: `std::string voice_pack = "standin";` ("The voice pack directory under sounds/voice/ whose clips voice lines play; lines it lacks play from standin. Restart to apply."). Target `//src/unbound/config:config`, 137 reverse deps.
- `config/game_config_fields.cpp:412-414` help text for `voice_pack`; `:449` `{"voice_pack", ConfigSection::k_sound, StringField{&GameConfig::voice_pack}}`.
- `configs/default.sound.cfg:7` and `configs/tumi.sound.cfg:6`: `voice_pack = standin`.
- Unknown keys: `parseGameConfig` warns and keeps the default (`config/game_config.hpp:963`, `:1037` "Unknown key / bad value: kept the default").
- `app/config_menu.cpp:60`: in `k_sound`, `fieldAppliesLive` is `field.key != "voice_pack"`; `app/config_menu.hpp:44-51` documents it twice ("except voice_pack", "False for every other field: voice_pack, ...").
- `app/voice_samples.hpp`: `k_default_voice_pack = "standin"`; `loadVoiceSamples(pack_dir)`; `VoicePackLoad {bank, pack, lines_from_pack}`; `voicePackNameValid`; `loadVoicePack(roots, requested)` with the fallback hard-wired to `standin` (its Doxygen gives the console lines). Target `//src/unbound/app:voice_samples` (deps `audio:sound`, `audio:sound_types`, `platform:paths`, `game:voice_line`), 11 reverse deps.
- After PLAN-voice-banks, `app/main.cpp` builds `VoiceBanks const voice_banks` by filling every bank with `loadVoicePack(runtimeSearchRoots(), config.voice_pack).bank`. After PLAN-faction-voice-standins, `sounds/voice/standin_deep/`, `standin_core/`, `standin_merc/` (47 clips each) and `sounds/voice/README.md` exist, are tracked, and are in `//sounds:voice_samples` beside `voice/standin/*.wav`.
- Bank numbering: `audio/sound_types.hpp` `k_voice_bank_count` (3), numbered as `render::factionIndex` (`render/faction_style.hpp`: MERC 0, CORE 1, DEEP 2).
- Tests that name the old pack or key: `audio/sample_bank_test.cc:139-150` `AcceptsTheShippedVoiceSample` reads `sounds/voice/standin/shazbot.wav`; `app/voice_samples_test.cc` (`standinRoot`, `expectStandinFallback`, `TheShippedStandinFillsEveryLineFromThePack` at line 283, `k_default_voice_pack`); `config/game_config_test.cc:667-672`; `app/config_menu_test.cc:540`, `:563` (key lists).
- Hints: `tools/voice/import_t2_voices.py:289` prints "set voice_pack = t2_%s in the sound settings and restart"; `dist/README.txt:51` and `dist/README-linux.txt:57` say "then set voice_pack = t2_male1 in the sound settings and restart".
- `.gitignore:138-139`: `/sounds/voice/*`, `!/sounds/voice/standin/` (plus the faction lines from PLAN-faction-voice-standins).

## Design

- Modules: `config` (struct, field table, two shipped cfgs) and `app` (`voice_samples`, `config_menu`, `main.cpp`); data and text: `sounds/`, `.gitignore`, `dist/` READMEs, the importer's hint.
- Keys (`ConfigSection::k_sound`, `StringField`, restart to apply), in this order in struct, table and cfg files: `voice_pack_deep = standin_deep`, `voice_pack_core = standin_core`, `voice_pack_merc = standin_merc`. Help texts: "DEEP voice: a voice pack folder under sounds/voice/. Lines it lacks play from standin_deep. Restart to apply." and the same for CORE and MERC.
- `voice_pack` is removed outright; a user's sound config that still has it gets the parser's unknown-key warning and is otherwise unaffected (the faction keys take their defaults). Saving the sound tab rewrites the file from the schema, which drops the line. No migration code.
- `fieldAppliesLive`: in `k_sound`, false for the three `voice_pack_*` keys, true for every other sound key.
- Loader:
  - `loadVoicePack(roots, requested, fallback)`: today's contract with `standin` replaced by `fallback`.
  - `k_standin_voice_packs`: the stand-in pack names by bank, `{"standin_merc", "standin_core", "standin_deep"}`. Its order is pinned by `static_assert`s against `render::factionIndex` in `voice_samples.cpp`, so `app:voice_samples` gains a dep on `//src/unbound/render:faction_style` (`app -> *` allows it).
  - `voicePacksOf(config)`: the three keys in bank order. `voice_samples` gains a dep on `//src/unbound/config:config`.
  - `loadVoiceBanks(roots, requested)`: bank b is `loadVoicePack(roots, requested[b], k_standin_voice_packs[b]).bank`.
  - `main.cpp`: `VoiceBanks const voice_banks = loadVoiceBanks(runtimeSearchRoots(), voicePacksOf(config));`.
- Data:
  - Delete `sounds/voice/standin/` (47 WAVs and its README), its `//sounds:voice_samples` glob entry and its `.gitignore` exception.
  - `sounds/voice/README.md` gains one sentence: the sound keys `voice_pack_deep`, `voice_pack_core` and `voice_pack_merc` choose each faction's pack; these stand-ins are their defaults and fill the lines a chosen pack lacks.
  - `sounds/BUILD.bazel`'s comment names the three shipped packs.
- Hints: the importer prints "set voice_pack_deep, voice_pack_core or voice_pack_merc = t2_%s in the sound settings and restart". Both dist READMEs say "then set voice_pack_deep, voice_pack_core or voice_pack_merc = t2_male1 in the sound settings (one faction or all three) and restart", wrapped at their line width.
- Start-up cost: three different packs are resampled on the sound thread (PLAN-voice-banks already prepares three banks).

### Public API sketch

```cpp
// app/voice_samples.hpp

/// \brief The generated stand-in pack of each voice bank, in bank order (render::factionIndex):
///   "standin_merc", "standin_core", "standin_deep". Each is shipped under sounds/voice/ and is
///   both its faction's default and its fallback.
inline constexpr std::array<std::string_view, k_voice_bank_count> k_standin_voice_packs = {
    "standin_merc", "standin_core", "standin_deep"};

/// \brief What loadVoicePack loaded.
struct VoicePackLoad {
    VoiceSampleBank bank;             ///< per line: the pack's clip, else the fallback's, else empty
    std::string pack;                 ///< the pack used: the requested name, or the fallback
    std::size_t lines_from_pack = 0;  ///< entries filled from `pack`'s own directory
};

/// \brief Every voice line's sample from the voice pack `requested`, each line it lacks from the
///   pack `fallback`, resolved under `roots` (as platform::resolveUnder does).
/// \pre voicePackNameValid(fallback).
/// \detail Fallback bank: loadVoiceSamples(resolveUnder(roots, "sounds/voice/<fallback>")),
///   which keeps printing its own "missing" and "undecodable" lines.
///   - requested == fallback: that bank; pack = fallback; lines_from_pack = its filled entries;
///     nothing else is printed.
///   - !voicePackNameValid(requested), or resolveUnder(roots, "sounds/voice/<requested>") is not
///     an existing directory (absent under every root, or a regular file): the fallback bank;
///     pack = fallback; lines_from_pack 0; one line "[sound] voice pack '<requested>': invalid
///     name, using '<fallback>'" or "[sound] voice pack '<requested>': not found, using
///     '<fallback>'".
///   - else pack == requested; for each line with a sample_file, the pack directory's
///     sample_file, if it exists and decodeWav accepts it, replaces the fallback entry and counts
///     in lines_from_pack. If it exists but does not decode, the fallback stays and one line
///     "[sound] voice line '<requested>/<sample_file>': undecodable" is printed. If it is missing,
///     the fallback stays and nothing is printed. Then one line "[sound] voice pack
///     '<requested>': <n> of <VoiceLineId::k_count> lines, the rest from '<fallback>'".
///   A line missing from both keeps an empty entry. The first root holding the pack directory
///   wins, even when a later root also has one. Reads files only; prints to stdout.
[[nodiscard]] VoicePackLoad loadVoicePack(std::vector<std::string> const& roots,
                                          std::string_view requested, std::string_view fallback);

/// \brief The three voice_pack_* keys of `config` in bank order (render::factionIndex):
///   {voice_pack_merc, voice_pack_core, voice_pack_deep}. Pure.
[[nodiscard]] std::array<std::string, k_voice_bank_count> voicePacksOf(GameConfig const& config);

/// \brief Every voice bank: bank b is loadVoicePack(roots, requested[b],
///   k_standin_voice_packs[b]).bank, loaded in bank order (so the console lines come MERC, CORE,
///   DEEP). Reads files only; prints what loadVoicePack prints.
[[nodiscard]] VoiceBanks loadVoiceBanks(std::vector<std::string> const& roots,
                                        std::array<std::string, k_voice_bank_count> const& requested);
```

`k_default_voice_pack` is deleted. `loadVoiceSamples` and `voicePackNameValid` are unchanged.

```cpp
// config/game_config.hpp (replaces voice_pack)
// The voice pack directory under sounds/voice/ each faction's voice lines play from; lines a
// pack lacks play from that faction's stand-in pack (standin_deep, standin_core, standin_merc).
// Restart to apply.
std::string voice_pack_deep = "standin_deep";
std::string voice_pack_core = "standin_core";
std::string voice_pack_merc = "standin_merc";
```

`fieldAppliesLive` (`app/config_menu.hpp`): "in sound for every field except voice_pack_deep, voice_pack_core and voice_pack_merc (the voice banks are loaded once at start)", and the false list names the three keys in place of `voice_pack`.

### Blast radius

- `//src/unbound/config:config` (`game_config.hpp`): 137 of 1946 targets. The edit renames one string field into three; step 1 on its own, with the field table, the cfgs and the config tests.
- `//src/unbound/app:voice_samples`: 11; `app/config_menu`, `main.cpp`: app-only.
- Size: 8 code files (`game_config.hpp`, `game_config_fields.cpp`, `config_menu.hpp/.cpp`, `voice_samples.hpp/.cpp`, `app/BUILD.bazel`, `main.cpp`), 2 cfgs, 6 one-line text or data edits (`sounds/BUILD.bazel`, `.gitignore`, `sounds/voice/README.md`, two dist READMEs, the importer's print), one directory deleted; 2 C++ modules; about 60 coder turns. Retargeted tests (listed in the report): `audio/sample_bank_test.cc` `AcceptsTheShippedVoiceSample` (reads `standin_deep/shazbot.wav`), `app/voice_samples_test.cc` (the fallback name is a parameter; the shipped-pack case loads the three stand-ins), `config/game_config_test.cc` (the key round-trip uses the three keys), `app/config_menu_test.cc` (key lists).

### Derived data

- `//sounds:voice_samples` loses `voice/standin/`: the dist packages lose about 2.2 MB, and their layout tests follow the filegroup.
- No map, hold table, kernel hash, snapshot or wire version.
- PLAYTEST: P-VGS-10 (one stand-in voice) and P-VGS-12 (T2 voices via `voice_pack`) are superseded by P-VGS-15 and P-VGS-16 below.

## Acceptance criteria

- `GameConfig` has `voice_pack_deep`, `voice_pack_core`, `voice_pack_merc` with the defaults of the sketch, and no `voice_pack`; the field table has the three in `k_sound` with help texts; `configs/default.sound.cfg` and `configs/tumi.sound.cfg` carry the three lines and not `voice_pack`.
- `fieldAppliesLive` is false for exactly the three keys among the sound fields; its Doxygen names them.
- `app/voice_samples.hpp` has `k_standin_voice_packs`, the three-argument `loadVoicePack`, `voicePacksOf` and `loadVoiceBanks` with the Doxygen of the sketch, and no `k_default_voice_pack`; `voice_samples.cpp` pins `k_standin_voice_packs`' order with `static_assert`s on `render::factionIndex`.
- `app/main.cpp` builds its banks with `loadVoiceBanks(runtimeSearchRoots(), voicePacksOf(config))`.
- `sounds/voice/standin/` does not exist; `//sounds:voice_samples` globs the three `standin_*` packs only; `.gitignore` has no `standin/` line.
- The old key and constant are gone: `grep -rnw voice_pack src configs dist tools` and `grep -rn k_default_voice_pack src` are both empty.
- The importer's last line and both dist READMEs name the three keys.
- `tools/run_tests.sh`, `python3 scripts/unused_deps.py --check` and `scripts/dependency-graph.sh --check` pass.

## Test contract

`loadVoicePack(roots, requested, fallback)` (tester, `app/voice_samples_test.cc`): today's matrix with the fallback as a parameter, using a fallback name other than any shipped one (e.g. "fb"):
- `requested == fallback`: that bank, pack = fallback, nothing printed beyond `loadVoiceSamples`' lines.
- Invalid name and absent or regular-file directory: the fallback bank, pack = fallback, `lines_from_pack` 0, the console line names `fallback`.
- Subset pack: its lines from the pack, the rest from the fallback, the count line names `fallback`.
- Undecodable file, root order: as today.
- `\pre` violation (an invalid `fallback`): undefined, not tested.

`voicePacksOf`: three distinct values in the three keys come back in bank order, `[render::factionIndex(k_merc)]` = `voice_pack_merc` and so on; a default `GameConfig` gives `k_standin_voice_packs` element for element.

`loadVoiceBanks`:
- A root with three distinct fallback packs (each a constant clip of its own level for every line) and `requested` = `k_standin_voice_packs`: bank b holds pack b's clips.
- One faction requests a subset pack: that bank mixes pack and its own stand-in; the other two banks are untouched.
- One faction requests an absent pack: that bank is its stand-in; the others are unaffected.

Shipped packs (`TheShippedStandinFillsEveryLineFromThePack`, retargeted): `loadVoiceBanks({cwd}, k_standin_voice_packs-as-strings)` fills every line of every bank.

`GameConfig` (tester, `config/game_config_test.cc`): defaults are the three stand-in names; each key round-trips through parse and serialize; a file holding `voice_pack = mine` parses with one unknown-key warning and leaves the three defaults.

`fieldAppliesLive` (`app/config_menu_test.cc`): false for each of the three keys, true for `voice_line_sound_percent`.

Do not test: the voices themselves, file sizes, which Kokoro voice a pack holds.

Smoke: the shipped-pack case above is the end-to-end check that the game's default config loads three full, distinct banks from the runfiles.

## Playtest steps

Supersedes P-VGS-10 and P-VGS-12.

- P-VGS-15 Faction voices (`./play` from the repo root; fresh `UNBOUND_CONFIG_DIR`; default sound settings; headphones):
  1. Local play on any CTF map; pick team DEEP in the funnel. Say "Shazbot!", "Cover me!", "Defend our flag!" and "Good game!".
     - Correct: an American male voice, the same speaker for every line.
  2. Switch to team CORE (spawn screen team choice) and say the same four lines.
     - Correct: a British male voice, clearly a different speaker from step 1.
  3. `/mode ffa` and say the same four lines.
     - Correct: a third male voice, different from both (MERC's placeholder; American, not yet Australian).
  4. Listen host `./play --host` (ctf, team DEEP) and `./play --connect 127.0.0.1` (team CORE). From each side say a Global line ("G" page); on both machines the line plays in its speaker's faction voice, never in the listener's.
  - Wrong: one voice for every faction; a line in the listener's faction voice; a silent line or a `[sound] voice line '...': missing` console line.
- P-VGS-16 Classic T2 voices for one faction (`./play` from the repo root; local play on a CTF map):
  1. `python3 tools/voice/import_t2_voices.py generated/t2/x/vl2` (or your own `GameData/base`); it reports `wrote 37 of 37 lines` and names the three `voice_pack_*` keys.
  2. Set `voice_pack_core = t2_male1` in the sound tab (the row shows "(restart)") and restart. The console shows `[sound] voice pack 't2_male1': 37 of 47 lines, the rest from 'standin_core'`.
  3. On team CORE, play the Vicinity, Flag, Taunt and Compliment lines.
     - Correct: the classic Tribes 2 voice, clean, about as loud as the stand-in; role lines without a T2 clip (e.g. "Roaming") are the British stand-in.
     - Wrong: noise or crackle, silence, chipmunk or slow speech.
  4. Switch to team DEEP: the lines are the American stand-in.
  5. Windows portable zip: unzip it, run `py tools\import_t2_voices.py "<T2>\GameData\base"` inside the folder, set `voice_pack_core = t2_male1`, and check that `sounds\voice\t2_male1\` appears and plays the same way.

## Sequencing

1. Config: the three fields replace `voice_pack` in `game_config.hpp`, the field table and help texts, both shipped sound cfgs; `config/game_config_test.cc` retargeted. `app/main.cpp` passes `config.voice_pack_deep` where it passed `config.voice_pack` (keeps building; replaced in step 2). `app/config_menu.cpp/.hpp` and `config_menu_test.cc`: the three keys. The tree builds.
2. Loader: `k_standin_voice_packs`, the three-argument `loadVoicePack`, `voicePacksOf`, `loadVoiceBanks`; `app/BUILD.bazel` deps (`config:config`, `render:faction_style`); `main.cpp` uses `loadVoiceBanks`; `k_default_voice_pack` deleted; `voice_samples_test.cc` retargeted. The tree builds; the game plays the three stand-in packs.
3. Data and text: delete `sounds/voice/standin/`, its glob entry and `.gitignore` line; `sounds/voice/README.md` and `sounds/BUILD.bazel` comment; `sample_bank_test.cc` reads `standin_deep/shazbot.wav`; the importer's hint and both dist READMEs. The tree builds and the dist layout tests pass.

Runs after PLAN-voice-banks and PLAN-faction-voice-standins merge. Parallel with PLAN-faction-voice-routing (disjoint files: that plan touches `session` and the rule file). Until routing lands, every line plays from bank 0 (MERC, `standin_merc`); the playtest steps need both plans.

## Out of scope / follow-ups

- MERC's Australian voice: Kokoro-82M has no en-AU voice and espeak-ng has no en-AU variant. Finding one means another TTS engine (open licence, offline) for the MERC pack only; it is a new generator, not a change to this plan's keys.
- The male stand-ins are Kokoro's weaker voices; if the faction voices still sound flat after the resampler fix, evaluating another engine for all three packs is the same follow-up.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] No geometric, manoeuvre or search premise; derived data listed.
- [x] Playtest steps hold only what a human must hear, in absolute terms, and name the steps they supersede.
- [x] Playtest and issue IDs are free (P-VGS-14 is the resampler plan's; 15 and 16 here); no "with tests" in coder steps.
- [x] New edges `app:voice_samples` to `config:config` and `render:faction_style` are covered by `app -> *`.
- [x] Blast radius filled in; the shared-header edit (`game_config.hpp`) is step 1; fits the size limit.
- [x] Simulation invariants untouched.
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
