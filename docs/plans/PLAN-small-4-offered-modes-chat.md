# PLAN-small-4-offered-modes-chat: /mode, /force mode and /vote offer only finished modes

Status: ready
Pair: low
Backlog source: docs/backlog/list-of-small-changes.md, line 6: "game modes: remove control/roughball/slice wars until they are more properly implemented." Developer, this session: hidden "everywhere players pick".
Concept sources: as `PLAN-small-3-offered-modes-config` (gametypes.csv rows control, roughball; slice wars has none).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

The chat commands list and accept the same modes as the editors (`isOfferedMode`, from `PLAN-small-3`). A player cannot `/vote` or `/force` a server into control, roughball or slice wars, which have no finished rules. A server config can still start one; `/mode` then names it as the current mode.

## Scope

- In: `runMode`, `runForceMode` and `runVoteMap` match and list only offered modes; their Doxygen in `chat_commands.hpp` says so.
- Out:
  - the editors (`PLAN-small-3`);
  - removing `CommandContext::map_hosts_slice_wars` or the slice-wars refusals (they become unreachable while slice wars is hidden and stay for its redo, see Design);
  - `/dev_test_map`;
  - the host's mode switch itself (`SetModeCommand` handling).

## Current state

- `src/unbound/server/chat_commands.cpp` (`//src/unbound/server:chat_commands`, 39 dependents) builds the name list `for (ModeKind const kind : k_all_mode_kinds) names.emplace_back(modeName(kind));` in three places:
  - `runMode` (line 140) lists them after "mode: <current>; modes: ";
  - `runForceMode` (line 173) matches the needle with `matchMapNames(names, needle)`, then refuses `k_slice_wars` when `!context.map_hosts_slice_wars` (line 179);
  - `runVoteMap` (line 311) matches the optional mode arg the same way, then refuses `k_slice_wars` with "slice_wars cannot be voted; use /force mode" (line 316).
- `modeLabel(context)` (line 107) is `modeName(context.rules.kind)`, the running mode, whatever it is.
- Doxygen contract: `chat_commands.hpp` lines 107-108 ("every modeName in enum order"), 130-134 ("over the nine modeNames"), 170-172 (same for `/vote`).
- After `PLAN-small-3`: `unbound/game/offered_modes.hpp` (`//unbound/game:offered_modes`) declares `constexpr bool isOfferedMode(ModeKind)`, false for exactly `k_control`, `k_roughball`, `k_slice_wars`.

## Design

- Module: server only (`chat_commands.cpp`, `chat_commands.hpp`, `server/BUILD.bazel`). New target dep `//unbound/game:offered_modes` on `:chat_commands`; the package edge server to game exists.
- One file-local helper in `chat_commands.cpp`, `offeredModeNames()`: `modeName(k)` for every `k` in `k_all_mode_kinds` with `isOfferedMode(k)`, enum order. It replaces the three loops.
- A needle that matches only hidden modes therefore answers "no mode matches '<needle>'", exactly as an unknown word does today. Matching is `matchMapNames` (`src/unbound/world/chat_command.hpp:32`): exact case-insensitive name first, else substring.
- `/mode` keeps "mode: <current>" for the running mode even when it is hidden (a config started it).
- The two slice-wars refusals stay in code, unreachable while `isOfferedMode(k_slice_wars)` is false. Their Doxygen says "(only once slice_wars is offered)". This keeps the redo in `docs/backlog/REDO-BROKEN--add-gamemode-slice-wars.md` a one-line change.

### Public API sketch

Doxygen changes in `src/unbound/server/chat_commands.hpp` (the function signatures do not change):

```cpp
///   - "mode": no command, ever; args ignored: "mode: <mode>; modes: " + every offered mode's
///     modeName (`isOfferedMode`, unbound/game/offered_modes.hpp) in enum order joined by ", "
///     (same split). <mode> is the running mode's name even when it is not offered.
///     - "mode": no needle: "usage: /force mode <mode>". Else the needle args[1] (later args
///       ignored) through matchMapNames over the offered modes' names: unique: SetModeCommand and
///       "changing mode to <name>" (slice_wars, only once it is offered: refused with
///       "slice_wars needs a slice-wars map" when !map_hosts_slice_wars); several: "matches: a, b"
///       (same split); none (a hidden mode's name included): "no mode matches '<needle>'".
///       Choosing the current mode is allowed.
///     args[1], when given, through matchMapNames over the offered modes' names: several:
///     "matches: …", none (a hidden mode's name included): "no mode matches '<needle>'";
///     slice_wars, only once it is offered: "slice_wars cannot be voted; use /force mode".
```

### Blast radius

- `chat_commands.hpp`, `//src/unbound/server:chat_commands`: 39 dependents (doc-only header change, one rebuild).
- Size: 3 files; module server; about 15 coder turns.

### Derived data

- `docs/KEYS.md` chat list: unchanged (it names `/mode`, not the mode tokens).
- Snapshot, kernel hash: none.

## Acceptance criteria

- `/mode` lists exactly the offered modes, in enum order (`server/chat_commands_test.cc`).
- `/force mode control`, `/force mode roughball`, `/force mode slice_wars` answer "no mode matches '<needle>'" with no command; `/force mode ffa` and `/force mode tdm` are accepted.
- `/vote <map> roughball` answers "no mode matches 'roughball'" and calls no vote; `/vote <map> ctf` calls one.
- With `context.rules.kind == ModeKind::k_control`, `/mode` begins "mode: control; modes: " and the list after it contains no hidden mode.
- `chat_commands.cpp` has one offered-name builder and no `k_all_mode_kinds` loop of its own (diff).

## Test contract

- `runChatCommand` (`chat_commands.hpp:183`) for `/mode`, `/force mode <needle>`, `/vote <map> <mode>`. Matching is `matchMapNames` (`world/chat_command.hpp:32`: an exact case-insensitive name wins, else every name containing the needle). Classes, over offered roam, duel, shootout, ffa, tdm, ctf and hidden control, roughball, slice_wars:
  - an offered exact name (`tdm`, `FFA` case-insensitive): accepted;
  - a substring matching several offered names (`d` gives duel and tdm; `o` gives roam and shootout): "matches: ...", no command;
  - a substring that matched a hidden name too and is now unique (`ro`, which matched roam and roughball, now gives roam): accepted;
  - a hidden exact name (`control`, `Control`, `slice_wars`): "no mode matches '<needle>'";
  - a substring matching only hidden names (`contr`, `rough`): "no mode matches";
  - an unknown word: "no mode matches".
- Existing chat tests that use a hidden mode token as an accepted one (e.g. the token loop at `chat_commands_test.cc:341`) move to the hidden class.
- Smoke: a `CommandContext` running `k_slice_wars` (as a config would start it) answers `/mode` with its name first, and `/vote <map> slice_wars` is refused with "no mode matches 'slice_wars'".
- Do not test: the help text's literal lines; the list's join width.

## Playtest steps

- P-MOD-59 Chat mode lists: `./play --host`, map `drop`, `game_mode = duel`.
  - `/mode` shows roam, duel, shootout, ffa, tdm, ctf;
  - `/force mode roughball` answers "no mode matches 'roughball'";
  - `/vote drop control` answers "no mode matches 'control'";
  - `/force mode tdm` switches.
  - Then restart with `game_mode = control` in the server config: `/mode` answers "mode: control; modes: roam, duel, ...".
  - Wrong: a hidden mode listed or accepted; the running hidden mode not named.

## Sequencing

1. `server/BUILD.bazel` dep; `chat_commands.cpp` helper and the three call sites; `chat_commands.hpp` Doxygen. One commit; builds alone.

Requires `PLAN-small-3` on `main` (the leaf header). Disjoint from `PLAN-small-2` and `PLAN-small-5`.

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
