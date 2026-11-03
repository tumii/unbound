# PLAN-flag-events-1-origin: flag events say where the flag came from, and the host's own flag actions count

Status: ready
Pair: normal (one data field and its emitters, the match announcements and the base stats; no wire layout, no `stepWorld` state, no threading change)
Backlog source: docs/backlog/open-decisions-review.md, item 26-09-20-21 (a), turned by the developer into a wording request (planning session): "In general, a field pickup shall not read grab, but 'picked up'; if the flag did not hit the ground it should read 'caught' the flag, if a flag is thrown, not dropped, let it say 'threw'; record longest (hang time) pass (thrown and caught) for highlight stats."
This is part 1 of four:
- Part 1 (this plan) makes the authoritative side say where a grab or return came from, the in-air origin included.
- Part 2, `PLAN-flag-events-2-wording.md`, changes the client's lines, "caught" and "intercepted" included.
- Part 3, `PLAN-flag-events-3-catch.md`, adds the mid-air catch the game does not have yet. The developer: add catching, and a mid-air catch of the own team's flag reads "intercepted".
- Part 4, the longest-pass highlight, is still to be written. A pass is a teammate's catch of the thrower's throw.
Defect found while planning, fixed here: agent id 0 is the listen host's (and local play's) own ego, yet three flag paths read 0 as "nobody":
- `stepMatch` never announces a drop or throw with agent 0;
- the client hides a drop with subject 0;
- `foldStepStats` never credits a return by agent 0.
So the host's own drops, throws and returns go unseen and uncredited. This is the same collision `match-rules-1` fixed for the kill-limit winner.
Concept sources: `guidance/unbound - gametypes.csv` row ",ctf,general,core mechanics as usual. overtime when current play might still change result (i.e. one deciding flag is held) and if draw" (the flag game the log describes). No deviation file applies.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

Every flag event names its origin: from the stand, from the ground, or by the return timer. The match announcements carry that origin to the clients in the existing `detail` byte, so part 2 can write "grabbed", "picked up" and "returned" correctly. The host's own flag actions are announced and credited like anyone else's.

## Scope

- In:
  - `FlagEventOrigin` and `FlagEvent::origin` (`unbound/state/events.hpp`).
  - The three emitters in `physics/flag_step.cpp` set it.
  - `stepMatch`'s flag announcements map it to `detail` and announce every drop and throw, agent 0 included.
  - `foldStepStats` credits a return unless the timer did it.
  - The `MatchEventData` contract text for the flag kinds (`unbound/game/match_event.hpp`).
- Out:
  - The client's lines (part 2).
  - Emitting k_air: catching in flight is part 3. The pass highlight is part 4.
  - The k_match_end and banner subject-0 readers in `render/visuals.hpp`: not flag events; the orchestrator files the follow-up below.
  - `rules/match_stats.cpp`'s fold (it already reads `event.agent` without a 0 skip).
  - The tutorial (it reads the ego's grabs and captures only).

## Current state

- `unbound/state/events.hpp`:
  - `enum class FlagEventKind : std::uint8_t { k_grabbed, k_dropped, k_thrown, k_returned, k_captured };`
  - `struct FlagEvent { FlagEventKind kind; std::uint64_t agent; std::uint8_t flag_team; std::uint8_t agent_team; };` with the doc "`agent` … 0 for a timed return with no agent involved". `//unbound/state:events`, 241 dependents.
  - Every construction site is positional over those four fields.
- `src/unbound/physics/flag_step.cpp` emitters:
  - line 84, the timed return: `FlagEvent{k_returned, 0, team, 0}`;
  - line 279, the GRAB in `resolveFlagTouches`, from a `k_home` or `k_dropped` flag (`flagHandleable`);
  - line 298, the RETURN by an agent touching its own `k_dropped` flag;
  - the drop and throw emitters (lines 185, 325, 409, 433), which always carry the carrier's id.
  - A `k_flying` flag is never touched.
- `src/unbound/rules/match.cpp` `announceStep`: `k_grabbed` -> `k_flag_taken` (value = speed); `k_returned` -> `k_flag_returned`; `k_captured` -> `k_flag_captured`; `k_dropped`/`k_thrown` -> `k_flag_dropped` (detail 1 thrown, 0 dropped) with `if (e.agent == 0) continue;`. `rules/match.hpp` `stepMatch` bullet 3 documents "a drop or throw with agent 0 announces nothing".
- `src/unbound/rules/stats.cpp` `foldStepStats`: `else if (e.kind == FlagEventKind::k_returned && e.agent != 0) stats[e.agent].returns += 1;`.
- `unbound/game/match_event.hpp` documents `k_flag_taken`, `k_flag_returned` ("subject … 0 = a timed return with no credited agent"), `k_flag_captured` and `k_flag_dropped`. `//unbound/game:match_event`, 249 dependents.
- `net/messages.cpp` `decodeMatchEvent` bounds `detail` only for `k_kill`'s value. Flag kinds' `detail` bytes are free, so there is no wire change.
- The client lines (`ui/event_log.hpp`, `ui/flag_announcement.hpp`) key "timed return" and "no drop line" on `subject_agent == 0`. Part 2 changes them. Until then the lines stay as today: the host's drops still hidden, the host's returns read as timed.

## Design

- Modules: `//unbound/state` (one enum and one field), `physics` (`flag_step`), `rules` (`match`, `stats`), `//unbound/game` (Doxygen only). Two of the four are one-edit data/doc headers. No new target or dependency edge.
- Sim invariants: `FlagEvent` lives in `WorldStepEvents`, the side channel, which is not in snapshots. `stepWorld`'s state is unchanged. The kernel identity hash is expected to stay; if `kernel_identity_test` reports a change, update `k_kernel_identity_hash` in the same step.
- Wire: none. `MatchEventData::detail` already rides `k_match_event`, and replays keep their layout.
- Numbers: the `detail` values below are the contract.

### Public API sketch

`unbound/state/events.hpp`:

```cpp
/// \brief Where a flag event's flag came from, for the kinds whose kind alone does not say.
/// \detail k_stand: a k_grabbed of a flag that was k_home. k_ground: a k_grabbed or an agent's
///   k_returned of a flag that was k_dropped (lying in the field). k_air: a k_grabbed (caught) or
///   an agent's k_returned (intercepted) of a flag that was k_flying. k_timer: a k_returned by the
///   unheld-return timer, with no agent (`agent` is then meaningless; it is 0). k_none: every
///   other event (k_dropped, k_thrown, k_captured).
enum class FlagEventOrigin : std::uint8_t { k_none, k_stand, k_ground, k_air, k_timer };

/// \brief One flag event: `agent` is the agent responsible (the grabber, the dropped-from carrier,
///   the thrower, the returner, or the capturer) and may be any agent id, 0 (the host's own ego)
///   included; only `origin == k_timer` means no agent. `flag_team` is the flag's own team (the
///   stand's team); `agent_team` is the acting agent's team, meaningful only for `k_captured`
///   (the capturer's own team, the one credited); `origin` as FlagEventOrigin.
struct FlagEvent {
    FlagEventKind kind = FlagEventKind::k_grabbed;
    std::uint64_t agent = 0;
    std::uint8_t flag_team = 0;
    std::uint8_t agent_team = 0;
    FlagEventOrigin origin = FlagEventOrigin::k_none;
};
```

`src/unbound/physics/flag_step.hpp`: the `resolveFlagTouches` GRAB and RETURN sentences gain "(`origin` k_stand for a k_home flag, k_ground for a k_dropped one)" and "(`origin` k_ground)". `advanceFlags`' timed-return sentence gains "(`agent` 0, `origin` k_timer)".

`src/unbound/rules/match.hpp`, `stepMatch` bullet 3 becomes:

```cpp
///   3. Per FlagEvent: k_grabbed -> k_flag_taken (value = the grabber's speed, llround of
///      |velocity| in mm/s, from ctx.world; 0 if it has no body; detail 0 for origin k_stand,
///      1 for k_ground, 2 for k_air); k_returned -> k_flag_returned (detail 1 for origin k_timer,
///      which also sets subject 0; detail 2 for k_air; detail 0 for any other return by an agent,
///      whose id is the subject, 0 included);
///      k_captured -> k_flag_captured; k_dropped/k_thrown -> k_flag_dropped (detail 1 thrown,
///      0 dropped) for every agent, 0 included. Subject the agent, winner_team the flag's team.
///      Steps 2 and 3 run in every mode, with the round index of `prev`.
```

`unbound/game/match_event.hpp`, the flag rows of the kind table:

```cpp
///   k_flag_taken   subject = the grabbing agent, winner_team = the flag's own team, other = 0,
///                  value = the grabber's speed at the event tick, mm/s, detail = 0 from the
///                  stand, 1 picked up from the ground, 2 caught in the air
///   k_flag_returned subject = the returning agent (any id, 0 = the host's ego), winner_team = the
///                  flag's own team, other = 0, detail = 0 returned by that agent, 1 returned by
///                  the timer (subject then 0 and meaningless), 2 intercepted in the air by that
///                  agent
///   k_flag_captured subject = the capturing agent, winner_team = the flag's own team, other = 0
///   k_flag_dropped subject = the carrier (any id, 0 included), winner_team = the flag's own team,
///                  detail = 0 dropped, 1 thrown
```

(Keep the existing wording of the `k_flag_dropped` row where it already says more; only the subject and detail sentences change.)

`src/unbound/rules/stats.hpp` `foldStepStats` Doxygen, the returns sentence: "a `k_returned` adds 1 to `returns` of its agent unless its origin is k_timer". In `stats.cpp`, `e.agent != 0` becomes `e.origin != FlagEventOrigin::k_timer`.

### Blast radius

| Header | Target | rdeps |
|---|---|---|
| `unbound/state/events.hpp` | `//unbound/state:events` | 241 |
| `unbound/game/match_event.hpp` (Doxygen) | `//unbound/game:match_event` | 249 |
| `src/unbound/rules/match.hpp` (Doxygen) | `//src/unbound/rules:match` | 73 |
| `src/unbound/rules/stats.hpp` (Doxygen) | `//src/unbound/rules:stats` | 73 |
| `src/unbound/physics/flag_step.hpp` (Doxygen) | `//src/unbound/physics:sim` | 182 |

The two most-included headers (`events.hpp`, `match_event.hpp`) are edited in step 1 alone.

Size: 8 production files (`events.hpp`, `match_event.hpp`, `flag_step.hpp`/`.cpp`, `match.hpp`/`.cpp`, `stats.hpp`/`.cpp`), four packages (two of them one-edit data/doc headers). About 40 coder turns.

### Derived data

- The kernel hash is expected unchanged (see Design).
- Tests that pin "no announcement for a drop by agent 0" or "no return credit for agent 0" are rewritten to the new contract.

## Acceptance criteria

1. A grab of a `k_home` flag emits `origin` k_stand, a grab of a `k_dropped` flag k_ground, an agent's return k_ground, and the timer's return k_timer with agent 0. Every other flag event emits k_none. k_air is defined here but not emitted until the catching plan.
2. `stepMatch` maps origins to `detail` as specified (k_air included, fed directly in tests) for every agent id, 0 included, and announces every drop and throw.
3. `foldStepStats` credits a return to any agent, 0 included, and never for a timed return.
4. No wire or snapshot layout change. `bazel build //...`, `tools/run_tests.sh`, `python3 scripts/unused_deps.py --check`, `scripts/dependency-graph.sh --check` and `python3 scripts/check_docs_refs.py --check` are green.

## Test contract

`resolveFlagTouches` / `advanceFlags` (physics, fixture worlds with flag stands):
- An enemy grabs a home flag: one `k_grabbed` with `origin` k_stand.
- An enemy grabs a dropped flag: `origin` k_ground.
- The own team's agent touches its dropped flag: `k_returned`, `origin` k_ground, agent = that agent.
- A dropped flag's timer runs out: `k_returned`, agent 0, `origin` k_timer.
- A drop, a throw and a capture: `origin` k_none.
- Agent id 0 as the grabber and as the returner: the same origins, agent 0.

`stepMatch` (flag events fed directly):
- `k_grabbed` k_stand -> `k_flag_taken` detail 0; k_ground -> detail 1; k_air -> detail 2. The value (speed) is unchanged.
- `k_returned` k_timer -> `k_flag_returned` detail 1, subject 0. `k_returned` k_ground by agent 0 -> detail 0, subject 0. By agent 5 -> detail 0, subject 5. k_air by agent 5 -> detail 2, subject 5.
- `k_dropped` and `k_thrown` by agent 0 -> `k_flag_dropped` with subject 0, detail 0 and 1.

`foldStepStats`: a `k_returned` by agent 0 with k_ground adds 1 to agent 0's returns; a k_timer return adds to nobody.

Smoke (`GameServer` on a ctf fixture map, the ego as agent 0 on team 1, an enemy on team 2):
1. The ego grabs team 2's flag from its stand (one tick on the stand): `matchEvents()` has `k_flag_taken` with subject 0 and detail 0.
2. The ego throws it (`k_flag_dropped`, subject 0, detail 1).
3. The ego picks it up from the ground: detail 1.

Do not test: flag geometry, return timer length, speed values.

## Playtest steps

None of its own: nothing a player sees changes until part 2, whose steps cover this plan.

## Sequencing

1. `unbound/state/events.hpp` (enum, field, doc) and the `match_event.hpp` Doxygen. Builds alone (the default is k_none). Commit.
2. `physics/flag_step.cpp`/`.hpp`: set `origin` at the three emitters. Update the kernel hash only if its test reports a change. Commit.
3. `rules/match.hpp`/`.cpp` (details, no agent-0 skip) and `rules/stats.hpp`/`.cpp` (returns). Commit.

Independent of every other ready plan's files except `rules/match.*`, which `PLAN-match-rules-2-spawn-gate-and-flags` (running) also edits. Start after it merges. `PLAN-flag-events-2-wording` follows this one.

## Out of scope / follow-ups

- When this plan lands, the orchestrator files an issue for agent id 0 doubling as "nobody" outside the flag events:
  - Where: `render/visuals.hpp`, the k_match_end banner reads `subject_agent == 0` as a draw or no-winner; `ui/event_log.hpp` for k_flag_returned, until part 2.
  - Done when every "nobody" in a subject field has its own sentinel or flag, not 0.
- Catching in flight: part 3. The longest-pass highlight: part 4 (runway).

## Open questions

(none)

## Ready checklist (planner)

- [x] Every changed declaration has `\brief`; no new preconditions.
- [x] The `detail` values are the documented contract; no other numbers.
- [x] Every "Current state" claim cited from code read for this plan (`events.hpp`, `flag_step.cpp` emitters, `match.cpp` `announceStep`, `stats.cpp`, `messages.cpp` `decodeMatchEvent`, `event_log.hpp`, `flag_announcement.hpp`, `director.cpp`).
- [x] No wire or snapshot change; kernel hash rule stated.
- [x] No new dependency edge.
- [x] Blast radius filled in; the shared headers are step 1 alone; 8 files.
- [x] Simulation invariants hold.
- [x] Acceptance criteria and test contract cover every "In" line.
- [x] Open questions empty.
