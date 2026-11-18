# PLAN-tutorial-session-gates: close the chat-command and F5 routes in a tutorial

Status: ready
Pair: low
Backlog source: docs/backlog/finish-tutorial-for-v0.md (part 1 of 4; see "Out of scope / follow-ups")
Concept sources: none (tutorial flow; no guidance row covers chat commands in the tutorial)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

A first-start player in the tutorial can still type `/team core <name>`, `/spec <name>`, `/mode`, `/restart` or `/map` in chat. Those move the tutorial ego off DEEP, rebuild the world under the director, or reopen every spawn anchor, and F5 still opens the debug spectate camera. v0's tutorial must survive one run from a fresh config dir with no route out of the course. This plan closes both routes and closes three issues the developer accepted.

## Scope

- In:
  - In a tutorial session every chat command that would run a server command is refused with one line. Listings, `/help` and usage lines still answer.
  - F5 does nothing in a tutorial.
  - Close issues 26-10-26-21, 26-10-29-06 and 26-10-26-20: delete their files and code links.
- Out:
  - Closing chat in the tutorial (the developer decided chat stays open).
  - Any change to the host or dedicated-server command path.
  - The arm-slot magazine reset in `GameServer::setAgentArm` (26-10-26-20 (b), accepted: no caller reaches it).
  - KEYS.md: the orchestrator adds "and in a tutorial" to the F5 row when this lands.

## Current state

- Local chat commands: `src/unbound/session/local_session.cpp` (around line 489) calls `handleChatOrCommand(...)`. It then calls `localCommandReply(std::move(*reply))` (`session/local_commands.hpp`), publishes `local_reply.lines` and queues `local_reply.command` as a `PendingCommand`. `executeLocalCommand` runs each queued command:
  - `SpectateCommand` and `MoveTeamCommand` on `k_ego_agent_id` move the ego.
  - `ChangeMapCommand`, `RestartCommand` and `SetModeCommand` rebuild a bots-only world.
  - None of them checks for a tutorial. In the same function `tutorial.director != nullptr` marks a tutorial session (used at lines 161, 397, 540, 644).
- `ServerCommand` (`server/server_command.hpp:91`) has these variants: ChangeMap, SetMode, Restart, SpawnBots, Kick, Spectate, MoveTeam, Record, Forfeit, Ready, ForceReady, CallVote, CastVote. `CommandReply` (`server/chat_commands.hpp:39`) is `{lines, optional command}`.
  - `/dev_test_map <map>` yields a `ChangeMapCommand` (`chat_commands.cpp:399`). Without an argument it only lists maps.
- `localCommandReply` already rewrites Record, Ready, ForceReady, CallVote and CastVote. CallVote becomes its proposal, with the line "vote passed: ...".
- F5: `src/unbound/shell/routing.cpp`, `case RouteStage::k_fly:` (line ~514). It fires `ToggleDebugSpectate` on F5 down, not a repeat, in play, with no panel open, on a mouselook backend and not spectating. There is no `session.tutorial_active` check. Doc: `shell/routing.hpp` line ~480 ("k_fly: F5 down, not a repeat, in play, no panel open, a mouselook backend, not spectating: ToggleDebugSpectate."). `RouteContext`'s doc already says "F1-F5 (team, auto-team) and F8 (spectate) never open in a tutorial".
- Issue links to remove:
  - `shell/routing.cpp:191-192` (`// ISSUE 26-10-26-21 ...`, two comment lines);
  - `session/sound_feed.cpp:230` (`// ISSUE 26-10-29-06 ...`);
  - `server/game_server.cpp:652` (`// ISSUE 26-10-26-20 ...`).
- Issue items and their outcome:
  - 26-10-26-21:
    - (a) `/spec` and `/team` in a tutorial: fixed here.
    - (b) F5: fixed here.
    - (c) zone owners after `/mode`, `/restart`, `/map`: unreachable once those are refused.
    - (d) `drawFunnelPanel`'s doc: obsolete. The function no longer exists; the funnel is `ui/funnel_panels.hpp`.
    - (e) an unreachable test: accepted.
  - 26-10-29-06: own shots made no sound once, never again. `ShotCueFilter::admits` drops only duplicate shockwave cues (`sound_feed.cpp:231`). No cause in the code. Accepted as a one-off.
  - 26-10-26-20:
    - (a) and (c): test gaps, accepted (P-MOD-14 covers the lock by hand).
    - (b): latent, accepted.

## Design

Modules: `session` (local_commands, local_session, sound_feed comment) and `shell` (routing). Plus a one-line comment removal in `server/game_server.cpp`. No new dependency edge.

- `session/local_commands.{hpp,cpp}`: add `k_tutorial_command_refused_line` and `tutorialCommandReply` (sketch below).
- `local_session.cpp`: right after `CommandReply local_reply = localCommandReply(std::move(*reply));`, add `if (tutorial.director != nullptr) local_reply = tutorialCommandReply(std::move(local_reply));`. This is the one shared predicate. The host and dedicated-server paths never run a tutorial.
- `shell/routing.cpp` `k_fly`: add `!session.tutorial_active` to the condition. Rewrite the `k_fly` bullet in `routing.hpp`'s routeEventStep doc as: "k_fly: F5 down, not a repeat, in play, not in the tutorial, no panel open, a mouselook backend, not spectating: ToggleDebugSpectate."
- Line text (engineering choice): `"not in the tutorial"`.

### Public API sketch

```cpp
// session/local_commands.hpp

/// \brief The line a tutorial session answers to any command that would change the session.
inline constexpr std::string_view k_tutorial_command_refused_line = "not in the tutorial";

/// \brief `reply` as a tutorial session answers it: the tutorial's team, mode, map and roster are
///   the director's, so no command runs.
/// \detail Applied after localCommandReply. With a command (any ServerCommand alternative): lines
///   {std::string(k_tutorial_command_refused_line)} and no command; the previous lines are
///   replaced, not kept (so a vote's "vote passed: ..." line is gone too). Without a command
///   (listings, /help, usage and refusal lines, and the lines localCommandReply already answered
///   for /record, /ready and /n): `reply` unchanged. Pure.
[[nodiscard]] CommandReply tutorialCommandReply(CommandReply reply);
```

`routeEventStep` keeps its signature. Its doc changes only in the `k_fly` bullet, quoted above.

### Blast radius

| Changed header | Target | rdeps |
|---|---|---|
| `session/local_commands.hpp` | `//src/unbound/session:local_commands` | 10 |
| `shell/routing.hpp` (doc only) | `//src/unbound/shell:routing` | 21 |

`.cpp`-only changes: `session/local_session.cpp`, `session/sound_feed.cpp` (42 rdeps relink), `server/game_server.cpp` (88 rdeps relink; comment only).

Size: 7 source files and 3 issue files deleted. 3 modules, but `server` gets a comment removal only. About 30 coder turns.

### Derived data

None: no map, wire, snapshot or kernel change.

## Acceptance criteria

1. `tutorialCommandReply` exists in `session/local_commands.hpp` with the Doxygen above. `k_tutorial_command_refused_line` equals `"not in the tutorial"`.
2. In `local_session.cpp` the only call of `tutorialCommandReply` is guarded by `tutorial.director != nullptr` and comes after `localCommandReply`.
3. `routing.cpp`'s `k_fly` condition contains `!session.tutorial_active`. `routing.hpp`'s `k_fly` bullet reads as in Design.
4. `docs/issues/low-26-10-26-21-tutorial-redo-leftovers.md`, `docs/issues/low-26-10-29-06-tutorial-own-shot-sounds-missing.md` and `docs/issues/nit-26-10-26-20-tutorial-legs-leftovers.md` are deleted. `grep -rn 'ISSUE 26-10-26-21\|ISSUE 26-10-29-06\|ISSUE 26-10-26-20' src maps tools` is empty.
5. `python3 scripts/check_docs_refs.py --check`, `python3 scripts/unused_deps.py --check` and `scripts/dependency-graph.sh --check` pass.

## Test contract

- `tutorialCommandReply` (`session/local_commands_test.cc`):
  - One case per command class: a reply whose command is each of the 13 `ServerCommand` alternatives, with arbitrary prior lines. Assert the result has no command and its lines equal exactly `{k_tutorial_command_refused_line}`.
  - No command: lines-only replies (empty lines; one line; several lines) come back unchanged.
  - Composition: `tutorialCommandReply(localCommandReply(r))` for a `CallVoteCommand` reply gives the refusal line only. For a `RecordCommand` reply it gives `{"local play does not record"}` and no command (localCommandReply had already dropped the command).
- `routeEventStep` (`shell/routing_test.cc`, existing F5 fixtures):
  - F5 down in play, with `session.tutorial_active = true` and otherwise the conditions that fire today: no `ToggleDebugSpectate`.
  - The same with `tutorial_active = false`: exactly one, as before.
- Smoke: none new. The route is a pure function plus one guarded call. P-MOD-74 checks the real session.
- Do not test: the exact routing stage order, other stages, or the text of other replies.

## Playtest steps

- P-MOD-74 Tutorial command and F5 gates (`./play --tutorial`, any phase after the name dialog):
  - In chat, type `/team core <your name>`, `/spec <your name>`, `/mode tdm`, `/restart`, `/map drop`, `/force mode tdm` and `/vote drop`. Correct: each answers "not in the tutorial", nothing else changes, and the course continues. Wrong: a team change, spectating, a rebuilt world, or every spawn spot opening on M.
  - `/help` and `/map` (no argument) still list.
  - Press F5 in 3D: nothing happens. Wrong: the spectator HUD appears.
  - Outside the tutorial (`./play`, local), `/mode tdm` and F5 still work as before (Over-corrected if not).

## Sequencing

1. `session/local_commands.{hpp,cpp}`: add the constant and `tutorialCommandReply`. Builds alone.
2. `session/local_session.cpp`: the guarded call. Builds after step 1.
3. `shell/routing.{hpp,cpp}`: the F5 gate and the doc bullet. Remove the 26-10-26-21 link.
4. Remove the links in `session/sound_feed.cpp` and `server/game_server.cpp`. Delete the three issue files.

Disjoint from PLAN-tutorial-course-v0, PLAN-tutorial-map-v0 and PLAN-half-pipe-exit: it can run in parallel with any of them.

## Out of scope / follow-ups

This is part 1 of the backlog draft. The other parts:
- PLAN-tutorial-course-v0: texts, the targeting-laser popup, the early-grab stall, minimap flags, capsule props, tutorial-module issue closures.
- PLAN-tutorial-map-v0: the leg A wall on the east, the pipe's early gaps, generator docs, map issue closures.
- PLAN-half-pipe-exit: the ramped lane ends.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises carry a probe result (none here); derived data is listed.
- [x] Playtest and issue IDs are free or exist; scene shot times are 10 ms multiples; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (pure `stepWorld`, fixed-point state, affine time).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
