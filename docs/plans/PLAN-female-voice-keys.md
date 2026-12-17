# PLAN-female-voice-keys: a chosen voice pack per female bank

Status: ready
Pair: low (three config keys mirroring three existing ones; no sim, wire or threading change)
Backlog source: none; the developer's request of 26-12-17 ("Also add female voices"), quoted in `docs/plans/PLAN-RUNWAY-female.md` (piece FB-2c)
Concept sources: `guidance/unbound - gameplay.csv` row "voicecommands (vgs)": "especially in order to make public play more enjoyable, use the tribes-typical voice-command system".
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Base: branch `feature/female`. Needs `PLAN-female-voice-banks` (FB-2b) merged: it fills banks 3-5 with the female stand-ins and leaves their requested names to this plan.

## Goal

The female banks can play a chosen pack, as the male ones can: `voice_pack_deep_female`, `voice_pack_core_female`, `voice_pack_merc_female` in the sound domain, defaulting to the female stand-ins.
The use case is the classic Tribes 2 female sets: `tools/voice/import_t2_voices.py SOURCE --set Fem1` already writes `sounds/voice/t2_fem1/` (the T2 archives hold `voice/Fem1/` … `voice/Fem5/` beside `Male1` … `Male5`; checked in the local `generated/t2/x/vl2`).

## Scope

- In: the three keys in `GameConfig`, the descriptor table (with help texts) and `configs/default.sound.cfg`; `voicePacksOf` reads them; `fieldAppliesLive` false for them (restart, like the male keys); the keys sentence of `sounds/voice/README.md`.
- Out: per-player or per-server pack choice; changes to `import_t2_voices.py`.

## Current state (on `feature/female` after FB-2b)

- `config/game_config.hpp:70-72` `voice_pack_deep/core/merc` (`std::string`, defaults `standin_<faction>`); `config/game_config_fields.cpp:456-458` their `StringField` descriptors in `ConfigSection::k_sound`, and `:413-421` their help texts ("DEEP voice: a voice pack folder under sounds/voice/. Lines it lacks play from standin_deep. Restart to apply."). Target `//src/unbound/config:config` (140 dependents).
- `configs/default.sound.cfg` lists the three keys; `config/default_config_files_test.cc` requires every descriptor key of the domain once (as a set).
- `app/config_menu.cpp:61-62` `fieldAppliesLive`: in the sound section false exactly for the three `voice_pack_*` keys; its Doxygen (`config_menu.hpp:43-55`) names them twice.
- After FB-2b: `app/voice_samples.hpp` `voicePacksOf(config)` returns the three keys at banks 0-2 and the constant `standin_{merc,core,deep}_female` at 3-5; `loadVoiceBanks` falls back per bank to `k_standin_voice_packs[b]` (`standin_<faction>_female` for 3-5) for every line the chosen pack lacks, with one console line naming the pack.
- `sounds/voice/README.md` says the three `voice_pack_*` keys choose each faction's pack.

## Design

- `GameConfig`: `voice_pack_deep_female = "standin_deep_female"`, `voice_pack_core_female = "standin_core_female"`, `voice_pack_merc_female = "standin_merc_female"`, after the male keys.
- Descriptors after the male ones, `StringField`, `k_sound`; help texts in the male keys' pattern: "DEEP female voice: a voice pack folder under sounds/voice/. Lines it lacks play from standin_deep_female. Restart to apply." (CORE, MERC likewise).
- `configs/default.sound.cfg`: the three lines after the male keys, values the defaults.
- `fieldAppliesLive`: in the sound section, false exactly when the key starts with `voice_pack_` (six keys); the Doxygen names the six keys.
- `voicePacksOf`: banks 3, 4, 5 = `voice_pack_merc_female`, `voice_pack_core_female`, `voice_pack_deep_female`.
- README: the keys sentence names the six keys and that each female stand-in fills the lines its chosen pack lacks.

### Public API sketch

```cpp
// src/unbound/app/voice_samples.hpp
/// \brief The pack each voice bank requests, in bank order (`voiceBank`): voice_pack_merc,
///   voice_pack_core, voice_pack_deep, voice_pack_merc_female, voice_pack_core_female,
///   voice_pack_deep_female of `config`. Pure.
[[nodiscard]] std::array<std::string, k_voice_bank_count> voicePacksOf(GameConfig const& config);
```

```cpp
// src/unbound/app/config_menu.hpp
/// \brief Whether an edit to this field takes effect in the running game with no restart.
/// \detail ... in sound for every field except the six voice pack keys voice_pack_deep,
///   voice_pack_core, voice_pack_merc, voice_pack_deep_female, voice_pack_core_female and
///   voice_pack_merc_female (the voice banks are loaded once at start) ... (rest unchanged; the
///   "False for" list names the six keys)
[[nodiscard]] bool fieldAppliesLive(FieldDescriptor const& field);
```

Descriptor contract for the tester: keys `voice_pack_{deep,core,merc}_female`, section sound, kind string, defaults `standin_{deep,core,merc}_female`, each with a non-empty help text.

### Blast radius

| Changed header | Target | Dependents |
|---|---|---|
| `src/unbound/config/game_config.hpp` | `//src/unbound/config:config` | 140 |
| `src/unbound/app/voice_samples.hpp` (doc) | `//src/unbound/app:voice_samples` | 11 |
| `src/unbound/app/config_menu.hpp` (doc) | `//src/unbound/app:config_menu` | 15 |

Size: 8 files (`game_config.hpp`, `game_config_fields.cpp`, `default.sound.cfg`, `config_menu.hpp/.cpp`, `voice_samples.hpp/.cpp`, `sounds/voice/README.md`); packages config, app, sounds; about 20 coder turns.

### Derived data

None.

## Acceptance criteria

- The three keys exist in `GameConfig`, the descriptor table (sound, string, help text) and `configs/default.sound.cfg` with the stand-in defaults; `default_config_files_test` passes.
- `voicePacksOf` returns them at banks 3-5.
- `fieldAppliesLive` is false for all six `voice_pack_*` keys and true for every other sound key.
- `tools/run_tests.sh` and the four gate scripts pass.

## Test contract

- Config parse: each new key round-trips a valid pack name (`t2_fem1`); a missing key keeps its default; serialize → parse is a fixed point.
- Schema: each new key present in the sound section, kind string, default `standin_<faction>_female`, a non-empty `help`.
- `fieldAppliesLive`: false for each of the six voice pack keys; true for `master_volume_percent` and `voice_line_sound_percent`.
- `voicePacksOf`: with six distinct names set, each lands in its bank (0 merc, 1 core, 2 deep, 3 merc female, 4 core female, 5 deep female).
- `loadVoiceBanks` with bank 5 requesting a temporary pack directory holding one valid clip for one line: bank 5 has that clip for the line and the `standin_deep_female` clips for the rest; bank 2 is unaffected.
- Do not test: the help texts' wording.

## Playtest steps

New step `P-VGS-19` (next free after FB-2b's P-VGS-18); supersedes nothing.

- P-VGS-19 Classic T2 female voice (`./play` from the repo root; local play on a CTF map; a Tribes 2 install or its `GameData/base`):
  1. `python3 tools/voice/import_t2_voices.py generated/t2/x/vl2 --set Fem1` (or your own `GameData/base`); it reports the lines written and the pack directory `sounds/voice/t2_fem1/`.
  2. In the sound tab set `voice_pack_core_female = t2_fem1` (the row shows "(restart)") and restart. The console shows `[sound] voice pack 't2_fem1': <n> of <total> lines, the rest from 'standin_core_female'`.
  3. With `player_gender = female` on team CORE, play the Vicinity, Flag, Taunt and Compliment lines.
     - Correct: the classic Tribes 2 female voice, clean, about as loud as the stand-in; lines without a T2 clip (e.g. "Roaming") are the British female stand-in.
     - Wrong: the male T2 voice, the male stand-in, noise, silence, chipmunk or slow speech.
  4. Switch `player_gender = male` (live): the lines are the British male stand-in (or `voice_pack_core`'s pack).

## Sequencing

1. `config/game_config.hpp`, `game_config_fields.cpp` (descriptors, help texts), `configs/default.sound.cfg`. `bazel test //src/unbound/config/...`.
2. `app/voice_samples.hpp/.cpp` (`voicePacksOf`), `app/config_menu.hpp/.cpp` (`fieldAppliesLive`), `sounds/voice/README.md`. `tools/run_tests.sh` and the four gate scripts.

After FB-2b; may run beside FB-3 (disjoint files).

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`.
- [x] Every number has a source.
- [x] Every "Current state" claim is cited from code read for this plan (FB-2b's result as that plan specifies it).
- [x] No geometric premise; derived data is listed.
- [x] Playtest steps: what only a human hears, absolute terms.
- [x] P-VGS-19 is free; no "with tests" in coder steps.
- [x] No new dependency edge.
- [x] Blast radius filled in; fits the size limit.
- [x] Simulation invariants untouched.
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
