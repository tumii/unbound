# PLAN-gender-setting: the player picks male or female

Status: ready
Pair: low (one config field threaded to the existing identity path; no sim, wire or threading change)
Backlog source: none; the developer's request of 26-12-17, quoted in `docs/plans/PLAN-RUNWAY-female.md` (piece FB-1b: "Add option per player config male/female")
Concept sources: none (`guidance/` has no gender row)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Depends on `PLAN-gender-wire` (FB-1a) being merged: it reads `Gender`, `genderName`, `genderFromName` (`unbound/common/gender.hpp`) and `AgentIdentity::gender`.

## Goal

The player sets `player_gender = male | female` in the player config (config menu, browser panel or file), and the choice reaches every client through the identity messages FB-1a extended, live on edit like name and colours.
Later pieces of the runway draw and voice it.

## Scope

- In: the `player_gender` field in `GameConfig` and the descriptor table (player domain, `EnumField`, default `male`); `configs/default.player.cfg`; `PlayerIdentity::gender` and a defaulted `operator==`; `toAgentIdentity` copies the gender; `app/main.cpp` builds the local identity in one place and re-announces it when the gender changes.
- Out: the first-start wizard and the tutorial name dialog (runway FB-8); any reader that draws or voices the gender (FB-2 onward); `tester.player.cfg`, `tumi.player.cfg` (a missing key keeps the default).

## Current state

- `config/game_config.hpp:184-196`: `player_name`, `player_color_{r,g,b}`, `effect_color_{r,g,b}` under "Player identity"; target `//src/unbound/config:config` (140 dependents), deps listed in `src/unbound/config/BUILD.bazel:21-28`.
- `config/game_config_fields.cpp:519-525`: their descriptors, `ConfigSection::k_player`. An `EnumField{&GameConfig::member, {choices...}}` with `std::string_view` choices renders as a combo in the config menu (`app/config_menu.cpp` `k_combo`) and as a select in the browser panel (schema-driven); a value outside the choices fails the parse with a warning and keeps the default (`game_config_fields.hpp` `EnumField` doc).
- `app/config_menu.hpp` `fieldAppliesLive`: true for every field of the player domain, so the new field applies live with no change there.
- `config/default_config_files_test.cc:121`: each `configs/default.<domain>.cfg` holds every descriptor key of its domain exactly once (compared as a set) and parses with no warning.
- `shell/session_datums.hpp:253` `struct PlayerIdentity { std::string name; int color_r, color_g, color_b, effect_r, effect_g, effect_b; std::uint64_t uid; }` (all defaulted, no `operator==`); target `//src/unbound/shell:session_datums` (128 dependents).
- `session/session_agent.cpp:52-56` `toAgentIdentity(identity, agent_id)` builds `AgentIdentity` positionally from name, both colours and uid. Every path that announces the local identity goes through it: `host_session.cpp:156, 314` (`GameHost::setLocalIdentity`), `client_session.cpp:1326` (`encodePlayerInfo` on an `IdentityRequest`); `local_session.cpp:596` stores the `PlayerIdentity` itself.
- `app/main.cpp:1160-1164` builds the initial `local_identity` from `config`; `:2188-2204` compares seven config fields with it every frame and, on a difference, rebuilds it (same expression) and publishes an `IdentityRequest`.

## Design

- `GameConfig::player_gender` (`std::string`, default `"male"`), after the effect colour, with a comment in the style of its neighbours: join metadata announced through the roster, chooses the body and voice others see and hear, applies live.
- Descriptor after `effect_color`: `{"player_gender", ConfigSection::k_player, EnumField{&GameConfig::player_gender, {genderName(Gender::k_male), genderName(Gender::k_female)}}}`. `//src/unbound/config:config` gains the dep `//unbound/common:gender` (an allowed `* -> common` edge).
- `configs/default.player.cfg`: the line `player_gender = male` after `effect_color`.
- `PlayerIdentity`: `Gender gender = Gender::k_male;` as the last member and `friend bool operator==(PlayerIdentity const&, PlayerIdentity const&) = default;`; `//src/unbound/shell:session_datums` gains `//unbound/common:gender`.
- `toAgentIdentity` sets `gender = identity.gender` (designated initialisers for the whole `AgentIdentity`).
- `app/main.cpp`: a file-local function in its anonymous namespace, `PlayerIdentity localIdentityOf(GameConfig const& config)`, holding the one construction (the seven fields, `parsePlayerUid(config.player_uid)`, and `genderFromName(config.player_gender).value_or(Gender::k_male)`). Line 1160 initialises `local_identity` with it; the per-frame check becomes `if (PlayerIdentity const wanted = localIdentityOf(config); wanted != local_identity) { local_identity = wanted; ... }`, publishing the `IdentityRequest` as today. `main.cpp` is not unit-tested; the reviewer checks the two call sites.
- Live: an edit to `player_gender` in either editor publishes an `IdentityRequest`; the host re-sends its roster (encoding differs) and a client re-sends `k_player_info`, both through `toAgentIdentity`.

### Public API sketch

```cpp
// src/unbound/config/game_config.hpp  (GameConfig member)
    // Join metadata like player_color ("player_gender = male|female"), announced through the
    // roster: the body and voice other players see and hear for this player (no gameplay
    // effect). Any other value is rejected at parse time (the EnumField path). Applies live.
    std::string player_gender = "male";
```

```cpp
// src/unbound/shell/session_datums.hpp
/// \brief The locally-controlled player's display identity, from GameConfig -- join metadata,
///   never sim state. (existing detail) `gender` is `genderFromName(player_gender)`, `k_male`
///   when the config holds no valid token. Two identities are equal when every member is.
struct PlayerIdentity {
    std::string name;
    int color_r = 0;
    int color_g = 0;
    int color_b = 0;
    int effect_r = 0;
    int effect_g = 0;
    int effect_b = 0;
    std::uint64_t uid = 0;
    Gender gender = Gender::k_male;
    friend bool operator==(PlayerIdentity const&, PlayerIdentity const&) = default;
};
```

```cpp
// src/unbound/session/session_agent.hpp
/// \brief `identity` (int 0-255 channels) as the `AgentIdentity` of `agent_id`: name, both
///   colours (each channel cast to a byte, alpha 255), uid and gender. Shared by every site that
///   hands an identity to GameHost::setLocalIdentity, encodePlayerInfo or the roster.
[[nodiscard]] AgentIdentity toAgentIdentity(PlayerIdentity const& identity, std::uint64_t agent_id);
```

The descriptor's contract, for the tester (from `configSchemaJson` and `parseGameConfig*`): key `player_gender`, section player, an enum with choices exactly `["male", "female"]` in that order, default `male`, no `unlisted`.

### Blast radius

| Changed header | Target | Dependents |
|---|---|---|
| `src/unbound/config/game_config.hpp` | `//src/unbound/config:config` | 140 |
| `src/unbound/shell/session_datums.hpp` | `//src/unbound/shell:session_datums` | 128 |
| `src/unbound/session/session_agent.hpp` (doc only) | `//src/unbound/session:session_agent` | 26 |

Size: 9 files (`game_config.hpp`, `game_config_fields.cpp`, `config/BUILD.bazel`, `configs/default.player.cfg`, `session_datums.hpp`, `shell/BUILD.bazel`, `session_agent.hpp`, `session_agent.cpp`, `app/main.cpp`), packages config, shell, session and app, each a few lines; about 25 coder turns. Four packages because one field crosses config → shell → session → app; each step builds alone.

### Derived data

None: no wire, snapshot, kernel hash, map or hold-table change (the identity bytes are FB-1a's). `docs/status/config.md` and STATUS are the orchestrator's.

## Acceptance criteria

- `GameConfig::player_gender` exists with default `"male"`; the descriptor `player_gender` is an `EnumField` in `ConfigSection::k_player` with choices `genderName(k_male)`, `genderName(k_female)`.
- `configs/default.player.cfg` contains `player_gender = male`; `default_config_files_test` passes.
- `PlayerIdentity` has `gender` (last, default `k_male`) and a defaulted `operator==`.
- `toAgentIdentity` copies the gender.
- `app/main.cpp` has one construction of `PlayerIdentity` from `config` (`localIdentityOf`), used for the initial identity and the per-frame comparison; the seven-field comparison is gone.
- `tools/run_tests.sh` and the four gate scripts pass.

## Test contract

- Config parse (`player` domain): `player_gender = female` parses to `"female"` with no warning; `male` likewise; `Female`, `f`, `` (empty) and `other` each give one warning and keep `"male"`; a file without the key keeps `"male"`. Serialize → parse is a fixed point for both values.
- Schema (`configSchemaJson`): the `player_gender` entry is in the player section, an enum with choices exactly `["male","female"]`, default `"male"`, no `"unlisted"` key.
- `fieldAppliesLive` for the `player_gender` descriptor: true.
- `PlayerIdentity::operator==`: equal when all members are; differs when only `gender` differs; differs when only `uid` differs.
- `toAgentIdentity`: gender female and male each copied; name, colours (alpha 255), uid and `agent_id` as today.
- Smoke: a `player` config text with `player_gender = female`, parsed; a `PlayerIdentity` built from it as `localIdentityOf` does (`genderFromName(config.player_gender).value_or(k_male)`), `toAgentIdentity(·, 7)`, `encodePlayerInfo`, `decodePlayerInfo`: the decoded gender is `k_female`.
- Do not test: `main.cpp` (no unit entry), the combo's look, the order of lines in `default.player.cfg`.

## Playtest steps

None: nothing is drawn or voiced differently until FB-2 and FB-3; the editors are schema-driven and the schema is tested.

## Sequencing

1. `config/game_config.hpp` member and comment, `game_config_fields.cpp` descriptor, `config/BUILD.bazel` dep `//unbound/common:gender`, `configs/default.player.cfg` line. `bazel test //src/unbound/config/...`.
2. `shell/session_datums.hpp` (`gender`, `operator==`, doc) and `shell/BUILD.bazel` dep. `bazel build //...`.
3. `session/session_agent.cpp` (copy the gender) and its header doc. `bazel test //src/unbound/session/...`.
4. `app/main.cpp` `localIdentityOf` and the two call sites. `tools/run_tests.sh` and the four gate scripts.

Not in parallel with `PLAN-gender-wire` (it builds on it); may run beside plans that touch none of these files.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises carry a probe result: none here; derived data is listed.
- [x] Playtest steps hold only what a human must see, in absolute terms, and name the steps they supersede (none).
- [x] Playtest and issue IDs are free or exist; scene shot times are 10 ms multiples; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle (`* -> common`).
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit (package count explained).
- [x] Simulation invariants in GUIDELINES.md hold (no sim change).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
