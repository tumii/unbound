# PLAN-spectating-delay-role: the server knows which spectators are delayed, and they cannot command or vote

Status: ready
Branch: feature/spectating
Pair: low
Backlog source: docs/backlog/improve-spectating.md: "pure spectators: shall get all the information, BUT have a configurable spectator delay (default: 0s, competitive server config: 60s)"
Concept sources: guidance/unbound - spectating.csv rows "in-game: connect with usual client, get server data like usual client, just fly around as \"ghost\"; e.g. for admins" and "out-of-game: use demo player to access server-side stream, has certain delay, cannot interact with players ; e.g. for casters"; runway `PLAN-RUNWAY-spectating.md` decisions D2, D3, D11.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

The delayed-spectator series needs one server predicate that says who is delayed (runway D3), and a delayed spectator must not act on the live match through commands or votes (D2).
This plan adds the predicate, the setter that carries the configured delay into `GameHost`, and the refusals.
With the delay at 0 (the only value until L1b wires the config), nothing changes.

## Scope

- In:
  - `GameServer::isQueueEntrant`.
  - `GameHost::setSpectatorDelay`, `GameHost::spectatorDelay`, `GameHost::spectatorDelayed`.
  - `k_delayed_spectator_command_line`.
  - A delayed spectator's chat command is refused with that private line, unless its verb is `admin`. That covers every command: `/vote`, `/y`, `/n`, `/force`, `/list`, `/help` and the rest.
  - A delayed spectator's `k_poll_action` is dropped silently.
- Out:
  - The config key and preset file (L1b, `PLAN-spectating-delay-config.md`); nothing calls `setSpectatorDelay` in a binary yet.
  - Any change to what a delayed spectator receives (L2).
  - Plain chat: a delayed spectator's non-command chat is routed as today.
  - Voice lines: `canSay` already refuses every spectator (`GameServer::canSay`: "false while teamOf(speaker) is k_spectator_team").

## Current state

- `src/unbound/server/game_host.hpp` (`//src/unbound/server:game_host`, 92 dependents):
  - `isAdmin(agent_id)` (line 995): "a joiner currently held as admin. False for the host's ego (it has host rights, not admin), bots, unknown ids and a joiner after its next Hello that restarts its stream."
  - `setRespawnDelay` (line 678) is the pattern for a value "captured once at host start".
  - `k_forfeit_refused_line` and `k_pick_team_first_line` (lines 107, 115) are the pattern for a private line constant.
- `src/unbound/server/game_host.cpp`:
  - `routeChatOrCommand` (line 595): first the mute check (a muted sender's non-command line gets "you are muted"); then, for a joiner (`from_agent != k_ego_agent_id`), an `isChatCommand(sanitizeChatText(text))` line whose `parseChatCommand(...).name == "admin"` with arguments goes through `admitAdminAttempt`; then rights and `handleChatOrCommand`. Every command path, ballots `/y` and `/n` included (`castChatBallot`), passes through it.
  - The `k_poll_action` case of the joiner datagram switch (line 1982): ignores a joiner without an agent id, applies the `k_poll_action_min_interval_ns` gate, then `applyPollAction`.
  - The host's own `localPollAction` and `postLocalChat` use `k_ego_agent_id`.
- `src/unbound/server/game_server.hpp` (`//src/unbound/server:game_server`, 155 dependents):
  - `teamOf(agent_id)` (line 578);
  - `isDuelist(agent_id)` (line 644; implementation `game_server.cpp:384`: `ladderRounds(m_match)` then the first `team_count` ladder entries);
  - `queue()` (the ladder, front first).
  - `joinQueue` is called by `GameHost` for every joiner when its id is assigned (`game_host.cpp:1670`) and for the ego (`:226`); `leaveQueue` only at release (`:2118`). `assignSpectator` does not leave the ladder (`rules/match.cpp:262`).
- `unbound/game/game_mode.hpp:114`: `k_spectator_team = 255`. `src/unbound/rules/match.hpp:460`: `ladderRounds(MatchState const&)`.

## Design

- `GameServer::isQueueEntrant(id)`: `ladderRounds(m_match)` and `id` is in `m_match.queue`. Duelists are entrants too; they are on numbered teams, so the delay predicate never asks about them.
- `GameHost` holds `int m_spectator_delay_s = 0`, set by `setSpectatorDelay` and read by `spectatorDelay()`. `spectatorDelayed(id)` holds exactly when all of these do (runway D3):
  - `m_spectator_delay_s > 0`;
  - `id != k_ego_agent_id`;
  - `m_server.teamOf(id) == k_spectator_team`;
  - `!isAdmin(id)`;
  - `!m_server.isQueueEntrant(id)`.
- Refusal in `routeChatOrCommand`: after the mute check and before the admin-attempt check, a line from a joiner with `spectatorDelayed(from_agent)` whose sanitized text `isChatCommand` and whose `parseChatCommand(...).name != "admin"` gets `deliverPrivateChat(from_agent, {k_delayed_spectator_command_line})` and goes no further. Nothing is stored, routed, run or cooled down. `/admin` takes the usual path, attempt limit included.
- Poll action: in the `k_poll_action` case, after the agent-id check, `spectatorDelayed(*joiner->agent_id)` drops the datagram before the interval gate. A dropped action does not spend the interval.
- Line text: `k_delayed_spectator_command_line = "delayed spectators cannot use commands or vote"`.
- No wire, config or sim change.

### Public API sketch

`src/unbound/server/game_server.hpp`:

```cpp
/// \brief Whether `agent_id` is on the ladder of a ladder mode (ladderRounds: duel, slice wars),
///   duelists included; false in every other mode, shootout included, and for an id not on the
///   ladder.
/// \detail Every joiner of a ladder mode is on the ladder from its id's assignment until its
///   release (GameHost joinQueue / leaveQueue); assignSpectator keeps its place.
[[nodiscard]] bool isQueueEntrant(std::uint64_t agent_id) const;
```

`src/unbound/server/game_host.hpp`:

```cpp
/// \brief The private line a delayed spectator's refused command answers with.
inline constexpr std::string_view k_delayed_spectator_command_line =
    "delayed spectators cannot use commands or vote";

/// \brief The spectator delay in whole seconds (GameConfig::spectator_delay_s), captured once at
///   host start like setRespawnDelay; 0 (the default) turns the delay off.
/// \pre `seconds >= 0`.
void setSpectatorDelay(int seconds);
/// \brief The value setSpectatorDelay stored; 0 before any call.
[[nodiscard]] int spectatorDelay() const;

/// \brief Whether `agent_id` watches the match delayed (runway D3).
/// \detail True exactly when spectatorDelay() > 0, `agent_id != k_ego_agent_id`,
///   `GameServer::teamOf(agent_id) == k_spectator_team`, `!isAdmin(agent_id)` and
///   `!GameServer::isQueueEntrant(agent_id)`. False for an unknown id (teamOf is not the spectator
///   team). Read at every call: a spectator that logs in as admin, joins a team or is queued
///   stops being delayed at once.
[[nodiscard]] bool spectatorDelayed(std::uint64_t agent_id) const;
```

The class `\detail` of `GameHost` gains these bullets (beside "Mute"):

```text
///   - Delayed spectators (spectatorDelayed): a chat line from such a joiner that isChatCommand
///     accepts on the sanitized text, and whose parsed verb is not `admin`, is neither stored,
///     routed nor run; the joiner alone gets the private line k_delayed_spectator_command_line.
///     The mute check comes first. `/admin` is handled as for anyone. A k_poll_action from such a
///     joiner is dropped silently and does not count against k_poll_action_min_interval_ns.
///     Plain chat lines are routed as usual. The host's own ego is never delayed.
```

### Blast radius

- `game_server.hpp` (`//src/unbound/server:game_server`): 155 dependents; one added const member function.
- `game_host.hpp` (`//src/unbound/server:game_host`): 92 dependents; additions only (constant, three members, doc bullet).
- Size: 4 files (`game_server.hpp/.cpp`, `game_host.hpp/.cpp`), one module (`server`), about 20 to 30 coder turns.

### Derived data

None (no wire, config, sim or format change).

## Acceptance criteria

- `GameServer::isQueueEntrant`, `GameHost::setSpectatorDelay`, `spectatorDelay`, `spectatorDelayed` and `k_delayed_spectator_command_line` exist as sketched.
- In `routeChatOrCommand` the delayed check sits after the mute check and before the admin-attempt check (read the diff).
- The `k_poll_action` case drops a delayed spectator's action before the interval gate (read the diff).
- No file outside `src/unbound/server/` changes.

## Test contract

Tests through `GameHost` over a `LoopbackLink` with joiners, as the existing `game_host` tests do; the tester picks the fixtures from `src/unbound/server/*_test.cc`.

- `isQueueEntrant`:
  - duel with three humans: the two duelists and the third → true;
  - after the third disconnects (released) → false for it;
  - tdm, ctf, shootout and roam → false for every id;
  - an id never seen → false.
- `spectatorDelay`: 0 before any call; the stored value after `setSpectatorDelay(60)`; 0 again after `setSpectatorDelay(0)`.
- `spectatorDelayed`, tdm with delay 60, one variable per case:
  - a joiner moved to spectators → true;
  - the same joiner after a successful `/admin <password>` → false;
  - after it picks team 1 → false;
  - the host's ego spectating (`spectateLocal`) → false;
  - a bot → false;
  - an unknown id → false;
  - delay 0 and a spectating joiner → false;
  - duel with delay 60 and a third joiner spectating → false (queue entrant).
- Refusal (tdm, delay 60, a spectating joiner J and a team player P):
  - J's `/vote restart` → J receives exactly one private line equal to `k_delayed_spectator_command_line`; `voteRunning()` stays false; no chat line reaches P;
  - J's `/y` while P's vote runs → the line; P's vote count is unchanged;
  - J's `/list players` → the line, and no listing;
  - J's `/admin <right password>` → J is admin, no refusal line; then J's `/vote restart` opens the vote;
  - J's `/admin <wrong password>` → the usual wrong-password reply, not the refusal line, and the attempt counts against the admin login limit;
  - J's plain line "hello" with all scope → delivered as today;
  - a muted J's plain line → "you are muted" (mute first);
  - J's `k_poll_action` `k_vote_yes` while P's vote runs → no ballot is counted and no line is sent; the next accepted action of J after it stops being delayed is not held back by the interval gate;
  - the host ego spectating with delay 60 → `postLocalChat("/vote restart")` opens the vote (never delayed).
- Smoke: tdm host with delay 60 and two joiners. One plays and calls `/vote restart`; the other spectates, gets the refusal on `/y`, logs in with `/admin <password>`, and then its `/y` is counted.
- Not to be tested: the wording of other lines, the delay value's range (L1b), anything about what a delayed spectator receives (L2).

## Playtest steps

None: with no config key yet, every binary runs with delay 0; L1b and L2 add the human-visible part.

## Sequencing

1. `GameServer::isQueueEntrant` (header and `.cpp`).
2. `GameHost`: the constant, `setSpectatorDelay`, `spectatorDelay`, `spectatorDelayed`, the class doc bullet.
3. `GameHost::routeChatOrCommand` refusal and the `k_poll_action` drop.

Each step builds alone. Disjoint from H1 and K2; L1b needs this plan merged.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim is cited from code read for this plan.
- [x] No geometric premise; no probe needed.
- [x] Playtest and issue IDs: none taken.
- [x] No new dependency edge; no include cycle.
- [x] Blast radius filled in; additions only; fits the low size.
- [x] Simulation invariants hold (no sim change).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
