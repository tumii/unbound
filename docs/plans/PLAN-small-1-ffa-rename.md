# PLAN-small-1-ffa-rename: the teamless kill mode is called `ffa`

Status: ready
Pair: low
Backlog source: docs/backlog/list-of-small-changes.md, line 1: "rename arena to ffa (free for all)" (also listed in docs/backlog/ZZZ-housekeeping.md)
Concept sources: guidance/unbound - gametypes.csv rows ",arena/duelling/shootout,second column of competetive play: 1v1 - there will be item- and no-item-maps and a team mode", ",item maps (arena-mode),"here, there are power-ups / health-kits / shield-kits distributed, leading to usual item-timing/-control gameplay"". The sheet keeps its word "arena"; only the game's token and enumerator change, no behaviour, so no deviation note is needed. No `guidance/deviation-*.md` or `under-playtest-*.md` touches these rows.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

The teamless first-to-N-kills mode is named `ffa` (free for all) everywhere a player or a config names it: `/mode`, `/force mode`, `/vote`, `game_mode = ffa`. "Arena" reads as a map or a room; "ffa" says what the mode is. First of the small-changes series (plans `small-1` .. `small-7`).

## Scope

- In:
  - enumerator `ModeKind::k_arena` becomes `ModeKind::k_ffa`, at the same position;
  - `modeName` returns `"ffa"`;
  - the `game_mode` config choice list says `"ffa"`;
  - every use of the enumerator, test files included (a mechanical rename so the tree builds);
  - test helper names and comments that call the mode "arena".
- Out:
  - `tutorial::Phase::k_arena` (the tutorial's arena room, not a mode);
  - map names in tests (`"arena"` as a `map_name` in `shell/funnel_test.cc` and `session/replay_thread_smoke_test.cc`, `"kick_arena"` in `server/chat_commands_test.cc:826`);
  - the stress client's comment "converge on the arena" (`tests/stress/stress_client.cpp:114`, the play area);
  - hiding unfinished modes (`PLAN-small-3`, `PLAN-small-4`);
  - an alias that still accepts `arena` (GUIDELINES: no back-compat in dev).

## Current state

- `unbound/game/game_mode.hpp` (`//unbound/game:game_mode`): `enum class ModeKind : std::uint8_t { k_roam, k_duel, k_shootout, k_arena, k_tdm, k_ctf, k_control, k_roughball, k_slice_wars }`. Also in this header: `k_all_mode_kinds` (enum order), `modeName` (`case ModeKind::k_arena: return "arena";`), `modeKindFromName`, the `k_merc_team` brief "(roam, arena)", and the `rulesFor(k_arena)` preset (team_count 0, `ScoringKind::k_kills`).
- `src/unbound/config/game_config_fields.cpp:485-488`: the `game_mode` `EnumField` with a hand-written list `{"roam", "duel", "shootout", "arena", "tdm", "ctf", "control", "roughball", "slice_wars"}`.
- Non-test code naming the enumerator: only the two files above (`grep -rn k_arena src unbound tests tools`, tutorial phase excluded).
- Tests naming it:
  - `src/unbound/server/game_server_test.cc` (lines 970-1099; `ArenaStats` and `arenaScoreOf`, 5311-5482);
  - `src/unbound/server/chat_commands_test.cc:341` (the token list `{"roam", "arena", "roughball"}`);
  - `src/unbound/ui/match_summary_layout_test.cc:87,310`;
  - `src/unbound/rules/match_test.cc` (lines 1449-1669, `arenaWithKills`);
  - `src/unbound/world/game_mode_test.cc:13,95` (`EXPECT_EQ(modeName(ModeKind::k_arena), "arena")`);
  - `src/unbound/config/game_config_test.cc:2097` (the choice list).
- Shipped configs: no `configs/*.cfg` sets `game_mode = arena` (`default` uses duel, `tester` roam, `le-testeur` and `tester2` tdm).
- The mode travels as its enumerator byte (`net/messages.cpp:644` range-checks it against `k_all_mode_kinds.size()`), never as its name.
- STATUS.md "Game modes, match flow" says "Teamless `k_kills` (arena)". PLAYTEST.md P-HUD-35 and P-MOD-29 use `arena`. Issue `low-26-11-03-20-arena-tie-sudden-death.md` is titled after it.

## Design

- Modules: `unbound/game` (one header) and `src/unbound/config` (one line); test files across server, ui, rules, world and config, renamed mechanically.
- No new dependency edge.
- Rename `k_arena` to `k_ffa` **in place**. The enumerator keeps position 3 between `k_shootout` and `k_tdm`, so the mode byte on the wire, in replays and in `k_match_summary` is unchanged.
- `modeName(ModeKind::k_ffa)` returns `"ffa"`. Update the doc strings in `game_mode.hpp` that list the tokens (the `modeName` brief, the `k_merc_team` brief "(roam, ffa)").
- The `rulesFor` comment "Item-map FFA" stays; the preset values stay.
- The `game_mode` `EnumField` list in `game_config_fields.cpp` says `"ffa"` where it said `"arena"`. `PLAN-small-3` later derives this list from the table.
- Tests (mechanical, so the tree builds):
  - `ModeKind::k_arena` becomes `ModeKind::k_ffa`;
  - the token `"arena"` becomes `"ffa"` where it names the mode (`chat_commands_test.cc:341`, `game_config_test.cc:2097`, `game_mode_test.cc:95`);
  - helpers `ArenaStats` becomes `FfaStats`, `arenaScoreOf` becomes `ffaScoreOf`, `arenaWithKills` becomes `ffaWithKills`;
  - comments "FFA arena" become "FFA".
- Config: a file still saying `game_mode = arena` now fails the enum parse. It warns and keeps the domain default, as for any bad value (`game_config.cpp:224-231`).
- Docs at landing (orchestrator):
  - STATUS.md "(arena)" becomes "(ffa)";
  - PLAYTEST P-HUD-35 (`/vote drop arena`) and P-MOD-29 (`game_mode = arena`) say `ffa`;
  - issue 26-11-03-20 wording says ffa (its ID and file name stay).

### Public API sketch

```cpp
/// \brief The playable modes.
/// \detail Only k_roam and k_duel have server logic behind them; the rest
/// are declared here so the data model and wire protocol are ready for them.
/// The enumerator values are the wire's mode byte: never reorder.
/// \todo ISSUE 26-08-04-10 Unimplemented game modes and open CTF/flag features
enum class ModeKind : std::uint8_t {
    k_roam, k_duel, k_shootout, k_ffa, k_tdm, k_ctf, k_control, k_roughball, k_slice_wars,
};

/// \brief The config token of `kind`: "roam", "duel", "shootout", "ffa", "tdm", "ctf",
///   "control", "roughball", "slice_wars" (the `game_mode` config choices).
[[nodiscard]] constexpr std::string_view modeName(ModeKind kind);

/// \brief The ModeKind whose modeName equals `name` exactly (case-sensitive), else nullopt.
///   "arena" names no mode.
[[nodiscard]] constexpr std::optional<ModeKind> modeKindFromName(std::string_view name);
```

### Blast radius

- `unbound/game/game_mode.hpp`, `//unbound/game:game_mode`: 659 dependents (`bazel query 'rdeps(//..., //unbound/game:game_mode)' | wc -l`). Nearly the whole tree rebuilds once. The edit is a rename with no layout or value change, kept in this plan of its own so later plans do not touch this header.
- `src/unbound/config/game_config_fields.cpp`, `//src/unbound/config:config`: 86 dependents (a `.cpp` edit relinks them; no header change).
- Size: 2 source files plus 6 test files; modules game and config, plus test-only edits in server, ui, rules and world; about 25 coder turns.

### Derived data

- None.
- Snapshot version, kernel hash, replay format: unchanged (enumerator value unchanged; the name is not serialized).
- Shipped configs: none use the old token (checked).
- Docs: listed under Design for the orchestrator.

## Acceptance criteria

- `grep -rn "k_arena" src unbound tests tools` finds only `tutorial::Phase::k_arena` and its uses in `src/unbound/tutorial/`.
- `modeName(ModeKind::k_ffa) == "ffa"`; `modeKindFromName("arena")` is `std::nullopt` (`world/game_mode_test.cc`).
- The diff keeps `k_ffa` between `k_shootout` and `k_tdm` in both `ModeKind` and `k_all_mode_kinds`.
- `configSchemaJson()`'s `game_mode` choices contain `"ffa"` and not `"arena"` (`config/game_config_test.cc`).
- `/force mode ffa` yields `SetModeCommand{ModeKind::k_ffa}`; `/mode` lists `ffa` (`server/chat_commands_test.cc`).
- `tools/run_tests.sh`, `python3 scripts/check_docs_refs.py --check` and the other merge gates pass.

## Test contract

- `modeName` / `modeKindFromName`:
  - round trip for every kind in `k_all_mode_kinds`;
  - `"arena"`, `"FFA"` (case) and `""` give nullopt.
- `parseGameConfigDomain(k_server, ...)`:
  - `game_mode = ffa` parses to `"ffa"` without a warning, and `modeRulesFromConfig` gives `rulesFor(ModeKind::k_ffa)` (all overrides 0);
  - `game_mode = arena` warns and leaves `game_mode` at the schema default.
- Chat commands: `/force mode ffa` and `/vote <map> ffa` resolve to `k_ffa`; `/force mode arena` answers "no mode matches 'arena'".
- Existing behavioural tests of the mode (kill limit, summary columns, stats) keep their assertions with the enumerator renamed; nothing new about them.
- Smoke: `modeRulesFromConfig` of a server domain parsed from text with `game_mode = ffa` equals `rulesFor(ModeKind::k_ffa)`, and that preset is teamless (`team_count == 0`) with kill scoring.
- Do not test: the preset's numbers (score limit, clocks); the enumerator's numeric value.

## Playtest steps

- P-MOD-57 FFA name: `./play --host` with server config `game_mode = ffa`, map `drop`, `bots = 2`.
  - Correct: chat `/mode` answers "mode: ffa; modes: ..." with `ffa` and no `arena`; the match ends at the kill limit as before; `/vote drop ffa` starts a vote.
  - Wrong: `arena` still listed; the server falls back to another mode at start (the config warned).

## Sequencing

1. Rename in `unbound/game/game_mode.hpp` and `src/unbound/config/game_config_fields.cpp`, and the mechanical test renames in the same commit, so `bazel build //...` and `bazel test //...` stay green.

Runs in parallel with `PLAN-small-2` (disjoint hunks; `game_config_fields.cpp` is touched in another region) and `PLAN-small-5`. Must land before `PLAN-small-3`, which replaces the same choice list.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises carry a probe result; derived data is listed.
- [x] Playtest and issue IDs are free or exist; scene shot times are 10 ms multiples; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (pure `stepWorld`, fixed-point state, affine time).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
