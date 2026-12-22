# PLAN-spectating-delay-bodiless: a player on a team without a body is live for 60 s, then delayed until it spawns

Status: ready
Branch: feature/spectating
Pair: normal
Backlog source: docs/backlog/improve-spectating.md (untracked, deleted since; quoted here): "pure spectators: shall get all the information, BUT have a configurable spectator delay (default: 0s, competitive server config: 60s)"
Concept sources: guidance/unbound - spectating.csv row "out-of-game: use demo player to access server-side stream, has certain delay, cannot interact with players ; e.g. for casters". Runway `PLAN-RUNWAY-spectating.md` decisions D3, D16, D22.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask.

## Goal

A team pick makes a joiner live at once. One that picks a team and never spawns therefore watches live for good, which gets around the spectator delay. After this plan a player on a team has 60 s in total without a body; when they are used up it sees the match delayed, keeps its team, and is live again with its next body (developer, 2026-12-22: "60s is fine; its an edge case anyway").

## Scope

- In:
  - the time limit in `GameHost::joinerDelayed`;
  - the client keeps its team when it turns delayed on one;
  - a delayed viewer that is not watching gets no team chat from the stream.
- Out:
  - Any message to the player, and any change with `spectator_delay_s` 0 or in a ladder mode.
  - A player that leaves the server and joins again starts with a new 60 s. Nothing a client declares identifies it reliably.
  - A body that is held or stands idle: it is in the match, visible to the others.

## Current state (read at b97486f55 on `feature/spectating`)

- `src/unbound/server/game_host.cpp`:
  - `joinerDelayed(Joiner const&)` (837): false with delay 0 or for an admin; with an agent id `teamOf == k_spectator_team && !isQueueEntrant`; without one `!pending_team && matchDelayed()`. `matchDelayed()`: a delay is set and the mode is no ladder mode.
  - `turnDelayedWhereDue()` (850) runs at the start of `tick` and right after `m_server.tick`; `mayTurnLive` (863) and `turnLive` run at the end of `tick`. A body in the world lifts the wait between two switches. All of them ask only `joinerDelayed`.
  - `sendDelayState(joiner)` (927) is the one place that sends `k_delay_state`: at a switch and after an answered Hello.
  - `sendTeamAssigned(joiner, {team, forced})` (1680) sends `k_team_assigned` reliably, or owes it when the outbox is full. Delayed joiners get it too.
  - `Joiner::last_spawn_request` is set by every spawn request that reaches `placeSpawnRequest`, and cleared by a map or mode change.
- `src/unbound/rules/`: `shootoutBodyAllowed(match, id)` (`shootout.hpp`) is false for a waiting player while a round runs; `isEliminated(match, id)` (`match.hpp`); `GameServer::spawnRefusalFor(id, team, suit)` gives `k_no_lives` or `k_suit_full`.
- `src/unbound/session/client_session.cpp`:
  - `start_delay` (716) sets `session_team = k_spectator_team` for a client with an agent id or one that watches by choice.
  - `k_team_assigned` (about 1203) sets `session_team`; with `forced` false it does nothing else.
  - `sessionBodilessKind` gives `k_watching` only with `watching_by_choice`, so a player on a team stays `k_owed` and `DelayedSpool::publish` gives it the delayed world under its own screens ("not watching").
- `src/unbound/session/delayed_spool.cpp` (220): the chat of the view is `mergedChat(<the stream's lines>, <live's lines>)` for every viewer. The stream holds every player's team chat of both teams.

## Design

1. **The count.** `Joiner` gains `std::int64_t bodiless_ticks = 0`. Once per `tick`, right after `m_server.tick` and before the `turnDelayedWhereDue` that follows it, and only while `matchDelayed()`:
   - a joiner whose agent has a body in the world: 0;
   - else a joiner on a team that is owed a body (point 2): one more, stopping at `k_team_bodiless_live_ticks`;
   - else unchanged.

   "On a team" is: with an agent id, `teamOf(id) != k_spectator_team`; without one, `pending_team` has a value. Nothing else changes the count: not a team request, spectating, a Hello, a map change or a mode change.
2. **Owed a body.** Always, except when the joiner has a `last_spawn_request` and the server would give it no body whatever it asks for:
   - with an agent id: `isEliminated(id)`, or `!shootoutBodyAllowed(match, id)`;
   - with or without one: `spawnRefusalFor(id or nullopt, team, that request's suit)` is `k_no_lives`.

   A full suit is no exception: the player can pick another one. Without a `last_spawn_request` there is no exception, so waiting for a shootout turn without ever having asked for a body does not count as waiting.
3. **The rule.** In `joinerDelayed`, a joiner on a team is delayed exactly when `matchDelayed()` and `bodiless_ticks >= k_team_bodiless_live_ticks`. Everything else in the function stays. The existing switches do the rest: a body sets the count to 0 in the tick after it appears, and the joiner turns live at the end of that tick.
4. **The client's team.** `sendDelayState`, for a joiner that is `delayed` and on a team, also calls `sendTeamAssigned(joiner, {team, false})` after the state. `start_delay` puts the client on `k_spectator_team`, and this message puts it back, so its spawn screen, colours and filter are its team's. A delayed client gets no stats row, so the host also answers every team request it takes from a delayed joiner, spectate included, with `k_team_assigned{the team it now has, false}`; coming last, it also settles a request made while the two messages above were under way. In `client_session.cpp`, a delayed client on a team is `k_owed` in a shootout too: its match state always says live, so it cannot know whether a round runs.
5. **Chat.** `DelayedSpool::publish` for a viewer that is not watching merges only the stream's lines of `ChatScope::k_all`. A player on a team would otherwise read the other team's chat, one delay late.
6. A delayed player on a team is refused commands and votes like any delayed joiner (`spectatorDelayed`); that is accepted.

### Public API sketch

`src/unbound/server/game_host.hpp`:

```cpp
/// \brief How long a joiner on a team may be without a body and still get the live match, in
///   ticks, while a spectator delay runs (60 s).
inline constexpr std::int64_t k_team_bodiless_live_ticks = 60'000'000'000 / k_physics_tick_ns;
```

`joinerDelayed`'s `\detail` becomes:

```cpp
    /// \detail False when matchDelayed() is false for a joiner without an agent id, when
    ///   spectatorDelay() is 0, the joiner is held as admin, or no joiner is on `peer`. Otherwise:
    ///   - with an agent id on k_spectator_team: true, unless the id is a queue entrant
    ///     (GameServer::isQueueEntrant);
    ///   - without an agent id and without a pending team pick: true;
    ///   - on a team (its agent's, or its pending pick): true once it has been without a body for
    ///     k_team_bodiless_live_ticks in total while matchDelayed() and owed a body, counted by
    ///     tick(). A body in the world sets that time back to 0; a team request, spectating, a Hello
    ///     or a map or mode change does not. It is not owed one while its last spawn request (none
    ///     since the last map or mode change: always owed) could give it none: eliminated, waiting
    ///     in a running shootout round, or its team out of lives. A full suit does not count.
    ///   Read at every call; what the joiner is sent follows on the next tick() (see "Delay switch").
```

The class entry "Delay switch" gains: "To a delayed joiner on a team, k_team_assigned{its team, forced false} follows every k_delay_state{true}."

`src/unbound/session/delayed_spool.hpp`, `publish`: "Both: chat is mergedChat(stream, live)" becomes "chat is mergedChat(stream, live), for a viewer that is not watching with the stream's k_all lines only".

`client_session.hpp`, paragraph "Delayed": "A client with an agent id, or one watching by its own choice, is then on k_spectator_team" gains ", until a k_team_assigned names its team".

### Blast radius

`bazel query 'rdeps(//..., <target>)' | wc -l` at b97486f55: `//src/unbound/server:game_host` 100, `//src/unbound/session:delayed_spool` 27. Files: `game_host.hpp`, `game_host.cpp`, `server/BUILD.bazel` (dep `//src/unbound/rules:shootout`), `delayed_spool.hpp`, `delayed_spool.cpp`, `client_session.hpp`. About 40 coder turns.

### Derived data

None: no wire, config or snapshot change.

## Acceptance criteria

1. With a delay in ctf or tdm, a joiner that picks a team and never asks for a body is live for `k_team_bodiless_live_ticks` ticks and delayed after them, with and without an agent id.
2. Once delayed that way, it turns live within three ticks of getting a body, and has the full time again after losing it.
3. Alternating team picks, spectating or a new Hello do not lengthen the time.
4. A shootout player that asked for a body and waits for its turn, and a player of a team without lives that asked for one, are not delayed however long the round lasts.
5. With delay 0, for an admin, and in duel and slice wars, nothing changes.
6. A client delayed on team 1 publishes its local team as 1 and its bodiless kind as `k_owed`, and its chat holds no team line of the stream.
7. `bazel test //...` is green.

## Test contract

Use a delay of 1 or 2 s; the limit itself is the named constant.

- **`joinerDelayed`:** one tick before and one after the limit, for a pending pick, for an agent id that went from spectators to a team, and for a player that died after a map change without asking again. The count runs on through: spectate and pick again; a Hello with a new nonce; a plain map change. It starts over with a body.
- **Exceptions:** criterion 4, and the same two cases without any spawn request (delayed after the limit). A suit refusal is no exception.
- **Never:** criterion 5, past the limit.
- **Switches:** the joiner gets `k_delay_state{true}`, then `k_team_assigned{team, false}`; after its spawn the live sequence. A spectator without a team gets no `k_team_assigned`.
- **`DelayedSpool`:** stream lines of both scopes: a watching viewer has all, one that is not watching only the `k_all` ones; live lines of both scopes stay for both.
- **Smoke:** a `GameHost` with delay 1 s and one client thread: it picks team 1 and waits past the limit (criterion 6, and the published world is late), then asks for a body and publishes itself live with it.
- **Must not be tested:** the private count, or 60 s as a number.

## Playtest steps

None: everything is asserted above.

## Sequencing

1. The constant, the count, the rule. Test `//src/unbound/server/...`.
2. `k_team_assigned` after the state, and the class text. Test `//src/unbound/server/...`.
3. The chat in `DelayedSpool::publish` and the Doxygen in `client_session.hpp`. Test `//src/unbound/session/...`.
4. `bazel test //...`.

Each step builds on its own. It may run beside `PLAN-spectating-last-fixes.md` (no shared file), not beside `PLAN-spectating-cleanup.md`.

## Open questions

None.

## Ready checklist (planner)

- [x] Every new declaration has `\brief`.
- [x] Numbers: 60 s is the developer's (D22); 6000 ticks at 10 ms.
- [x] Every "Current state" claim is cited from code read at b97486f55.
- [x] No probe needed.
- [x] No playtest step.
- [x] New edge `//src/unbound/server:game_host` to `//src/unbound/rules:shootout`; `:game_server` has it already.
- [x] Blast radius filled.
- [x] No sim change.
- [x] Acceptance criteria and test contract cover every In line.
- [x] Open questions empty.
