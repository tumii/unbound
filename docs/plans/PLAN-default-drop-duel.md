# PLAN-default-drop-duel: drop in duel mode is the default match

Status: ready
Pair: low (three default values in one header and one shipped config file, plus one stale comment; no sim, wire or threading change)
Backlog source: docs/backlog/commands-and-voting.md (planning session for the commands series). Developer, verbatim: "Default map becomes drop (Duell)". Asked to confirm, the developer chose: drop in duel mode, bots 0, in both defaults.
Concept sources: guidance/unbound - gametypes.csv rows "arena/duelling/shootout","second column of competetive play: 1v1 - there will be item- and no-item-maps and a team mode" and "no-item maps (duel-mode)","round-based gameplay, you have to do with what you spawn". No deviation file applies.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Belongs to the commands series (see `PLAN-commands-1-force.md`). It is independent of every other plan in the series and may land before or after any of them.

## Goal

A fresh install hosts and serves the 1v1 duel on `drop`, a round 200 m arena with a south (team 1) and a north (team 2) spawn zone (`maps/drop_source/gen_drop.py`). It is the game's second competitive pillar and fits a two-player first session. Until now the defaults were tdm on `cave` with 5 bots (shipped config) and roam on `rolling_hills_1600x1600` with 3 bots (compiled fallback). `rolling_hills_1600x1600` becomes an internal test map in `PLAN-commands-2-internal-maps`.

## Scope

- In: `configs/default.server.cfg` `map_path`, `game_mode` and `bots`; the compiled defaults `GameConfig::map_path`, `game_mode` and `bots` in `src/unbound/config/game_config.hpp`; the stale comment above `game_mode`.
- Out: every other server key (`team_count = 2`, `score_limit = 5`, `warmup_s = 5`, `intermission_s = 2` and the rest stay as they are; `team_count` 0 in the compiled default keeps the duel preset's 2); the tutorial's map; personal configs.

## Current state

- `configs/default.server.cfg`: `map_path = maps/cave.fpsmap` (line 2), `game_mode = tdm` (line 10), `bots = 5`.
- `src/unbound/config/game_config.hpp`: `map_path = "maps/rolling_hills_1600x1600.fpsmap"` (`:260`), `game_mode = "roam"` (`:306`), `bots = 3` (`:341`). The comment above `game_mode` (`:299–305`) says roam "is the default and the only mode with server logic behind it yet" and "no in-game vote, no mid-session change". Both statements are false today.
- `modeRulesFromConfig` (`:931`): a 0 option keeps the preset, so the compiled `team_count = 0` gives duel's own team count.
- `//src/unbound/config:config` has 86 reverse dependencies of 1105 targets.
- Tests: `config/default_config_files_test` reads `//configs:default_cfgs` and checks the files parse. `game_config_test.cc:81` compares a round trip against `GameConfig{}` (a relation, unaffected).

## Design

- `configs/default.server.cfg`: `map_path = maps/drop.fpsmap`, `game_mode = duel`, `bots = 0`.
- `game_config.hpp`: `map_path = "maps/drop.fpsmap"`, `game_mode = "duel"`, `bots = 0`. The comment above `game_mode` becomes: the mode the server starts with, by `modeName`; duel on drop by default; changed in game by `/force mode` (and by a vote once votes exist). Keep the "overrides, applied on top of rulesFor(game_mode)" sentence. The `bots` comment says the default is 0, and that 0 means no bots.

No API changes. No new dependencies.

### Blast radius

`src/unbound/config/game_config.hpp`, `//src/unbound/config:config`: 86 rdeps. This is a value-only edit in a header shared by app, serve, shell and tools, so it is the plan's only code step. Size: 2 files, 1 module, about 15–30 coder turns. Any extra turns go to tests that relied on the old defaults.

### Derived data

None in code (no sim, kernel hash, snapshot or map change). PLAYTEST's preamble names `configs/default.server.cfg` as every step's setup. Steps that silently relied on tdm, cave or 5 bots now start in a duel on drop with no bots (see Playtest steps).

## Acceptance criteria

1. `GameConfig{}` has `map_path == "maps/drop.fpsmap"`, `game_mode == "duel"`, `bots == 0`, and `modeRulesFromConfig(GameConfig{})` equals `rulesFor(ModeKind::k_duel)`.
2. `configs/default.server.cfg` reads `map_path = maps/drop.fpsmap`, `game_mode = duel`, `bots = 0`; every other line is unchanged.
3. `./play --host` with the shipped configs starts a duel on drop. `./play --serve` does the same headless.
4. `tools/run_tests.sh`, `python3 scripts/unused_deps.py --check`, `scripts/dependency-graph.sh --check` and `python3 scripts/check_docs_refs.py --check` pass.

## Test contract

- `GameConfig{}`: assert criterion 1 as relations (`modeRulesFromConfig(GameConfig{}) == rulesFor(ModeKind::k_duel)`). Pinning the default stem `drop` and `bots == 0` is allowed: these defaults are the developer's decision and the contract of this plan.
- `default_config_files_test`: the shipped server file parses to the same three values.
- Smoke: none beyond the existing config tests; playtest covers the session.
- Do not test any other default.

## Playtest steps

- P-MOD-45 Default duel (fresh config dir: `UNBOUND_CONFIG_DIR=$(mktemp -d) ./play`, pass the first-start wizard, then Play host; a second client `./play --connect 127.0.0.1`): both land on drop's spawn screen, the HUD reads duel. Host and joiner take the two slots and a round starts after warmup. No bots on the field. Wrong: cave or tdm, bots present, or a joiner stuck in spectators with the second slot free.

The orchestrator reviews PLAYTEST steps that need bots or tdm under the default config (`grep -n 'default.server.cfg\|bots' docs/PLAYTEST.md`) and adds the server settings they need (`game_mode = tdm`, `bots = 5`) where a step does not name them. STATUS "Game modes, match flow" bullet 1: "roam (default)" becomes "duel on drop is the shipped default".

## Sequencing

1. `game_config.hpp` defaults and comments, `configs/default.server.cfg`, plus any existing test that pinned an old default (move it to the new value or make it a relation). One commit; it builds on its own.

May run in parallel with any plan: it shares no file with the other commands plans.

## Out of scope / follow-ups

- The duel-specific values in `default.server.cfg` (`score_limit = 5` came from tdm): leave as is; tune after playtest.

## Open questions

None.

## Ready checklist (planner)

- [x] No API change; no `\pre` needed.
- [x] Every value has a source (the developer's answer; drop's zones from `gen_drop.py`).
- [x] Current-state lines cited from `game_config.hpp` and `default.server.cfg` as read.
- [x] No geometric premises; derived data listed (PLAYTEST setup).
- [x] Playtest ID P-MOD-45 is free (series uses P-MOD-42..44).
- [x] No new edge.
- [x] Blast radius filled in (86 rdeps; value-only).
- [x] Simulation invariants untouched.
- [x] Criteria cover every "In" line.
- [x] Open questions empty.
