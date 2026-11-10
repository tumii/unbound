# PLAN-poll-wire: vote and ready state on the wire, ballots and ready as their own message

Status: ready
Pair: normal
Backlog source: docs/backlog/update-hud.md ("voting: add hud path -> in vgs menu": "add stats (2 for, 2 against, 5 not voted ...)", "key-combos vy/vn vote yes/no", "also add vr for readying up/unreadying")
Concept sources: guidance/unbound - gameplay.csv row "voicecommands (vgs),"especially in order to make public play more enjoyable, use the tribes-typical voice-command system"". No deviation or under-playtest file applies.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

A client can know that a vote is running, what it asks, how it stands, how the warmup's ready count stands and what its own ballot and ready state are, and can cast a ballot or toggle ready without typing a chat command.
This is the first of three plans for the draft's voting block: PLAN-poll-session carries the state to the shell, PLAN-vote-hud draws it and adds the V-menu entries.

## Scope

- In:
  - Data leaf `unbound/game/poll_state.hpp`: `PollState`, `PollAction`.
  - `GameHost`: `pollStateFor`, `localPollAction`, sending `k_poll_state` to each joiner when its state changes, accepting `k_poll_action`.
  - `net/messages`: both codecs.
- Out:
  - Session threads, shell, ui, app (the two follow-up plans). After this plan a joined client ignores `k_poll_state`.
  - Any change to the vote rule (`server/vote.hpp`), the ready rule (`rules/match.hpp`), the chat commands or their chat lines: `/y`, `/n`, `/ready` and every broadcast line stay.
  - Recording `k_poll_state` in replays (it is per viewer and transient): `replay/stream_memory`'s list is unchanged.
  - Local play (no `GameHost`): no poll state.

## Current state

- `src/unbound/server/game_host.hpp` / `.cpp`: a vote lives in `m_vote` (`RunningVote {caller, proposal, question, ballots}`, line 881); `handleVoteCommand` (line 400) and `settleVote` (line 436) are private; eligible voters are `voteEligible(commandPlayers())` (ids without `is_bot`); counts by `countVote` (`server/vote.hpp`: `VoteCount {yes, no, eligible, needed}`, `k_vote_idle_close_ns` 30 s after `ballots.last_ballot_ns`). Time is `m_ticks_since_start * k_physics_tick_ns`. `voteRunning()` is the only public read.
- Ready: `GameHost::toggleReady(agent)` (public, line 738) refuses outside warmup and for players off a team, each with a private line, else broadcasts "<name> is ready (<tally>)". `GameServer::isReady`, `readyTally()` (`rules/match.hpp` `ReadyTally {team_id, humans, ready}`, a team passes with `2 * ready > humans`), `readyCounts`.
- A joiner's `k_chat` line passes the chat flood cooldown before any command runs (`game_host.cpp` line 1055, ISSUE 26-11-03-17), so a ballot typed as `/y` can be held back. The host's own ego uses `postLocalChat`, not rate-limited.
- `src/unbound/net/messages.hpp`: `MessageType` (reliable inner messages such as `k_chat`, `k_match_event`, `k_voice_call`), helper style `putU64le` / `getShortString(…, k_max_chat_text_bytes)`, decoders throw `std::runtime_error("net message: …")`.
- Vote lines are clamped to `k_max_chat_text_bytes`; the question is part of them.

## Design

Modules: `game` (new leaf), `net`, `server`. New edges: `net:messages` -> `//unbound/game:poll_state`, `server` -> the same; both allowed (`game <- net, server`).

- `PollState` is per viewer (own ballot, own ready). `GameHost` computes `pollStateFor(agent)` for every joiner with an agent id once per `tick()`, after `settleVote()`, and sends `k_poll_state` on that joiner's reliable stream when it differs from the last one sent to it, compared with `idle_remaining_ms` left out. A joiner that never got one is treated as last sent the empty state, so an empty state is never the first message. The memory is per `Joiner` and is reset wherever its reliable stream restarts (Hello, reconnect, release).
- `k_poll_action` (client -> server, reliable, one payload byte): `k_vote_yes` / `k_vote_no` run `handleVoteCommand(CastVoteCommand{agent, yes})`; `k_toggle_ready` runs `toggleReady(agent)`. Two guards, both silent (no line): a vote action equal to the voter's standing ballot is dropped; a joiner's action within `k_poll_action_min_interval_ns` of its last accepted one is dropped. The chat flood cooldown does not apply. A joiner without an agent id is ignored.
- `localPollAction` does the same for the host's ego (agent 0) with only the first guard.
- Numbers: `k_poll_action_min_interval_ns = 1'000'000'000` (engineering choice: one action a second is enough for a human and bounds the broadcast lines a ballot or ready toggle causes), in `game_host.hpp`. Counts are saturated at 255 on the wire.
- Message values: the next two unused `MessageType` values after the enum's last entry; never reuse a retired one.

### Public API sketch

```cpp
// unbound/game/poll_state.hpp   (target //unbound/game:poll_state, deps: none beyond std)

/// \brief A viewer's own ballot on the running vote.
enum class PollBallot : std::uint8_t { k_none, k_yes, k_no };

/// \brief The running vote as one viewer sees it.
struct VotePoll {
    std::string question;                   ///< as in the vote's chat lines
    std::uint8_t yes = 0;                   ///< countVote's yes, saturated at 255
    std::uint8_t no = 0;                    ///< countVote's no, saturated
    std::uint8_t eligible = 0;              ///< countVote's eligible, saturated
    std::uint8_t needed = 0;                ///< countVote's needed, saturated
    PollBallot own = PollBallot::k_none;    ///< the viewer's standing ballot
    /// ms until the vote closes for lack of ballots, at the moment the state was made:
    /// k_vote_idle_close_ns minus the time since the last ballot, floored at 0, in whole ms.
    std::uint32_t idle_remaining_ms = 0;
    [[nodiscard]] bool operator==(VotePoll const&) const = default;
};

/// \brief One counted team's ready standing (rules/match.hpp ReadyTally, saturated at 255).
struct ReadyPollRow {
    std::uint8_t team_id = 0;
    std::uint8_t humans = 0;
    std::uint8_t ready = 0;
    [[nodiscard]] bool operator==(ReadyPollRow const&) const = default;
};

/// \brief The warmup's ready standing as one viewer sees it.
struct ReadyPoll {
    std::vector<ReadyPollRow> rows;  ///< readyTally's rows, ascending team id, never empty
    bool own_ready = false;          ///< isReady(viewer)
    bool own_counts = false;         ///< readyCounts(viewer): the viewer may ready up
    [[nodiscard]] bool operator==(ReadyPoll const&) const = default;
};

/// \brief What a client shows of votes and ready; both absent = nothing to show.
struct PollState {
    std::optional<VotePoll> vote;    ///< set while a vote runs
    std::optional<ReadyPoll> ready;  ///< set in warmup while readyTally has a row
    [[nodiscard]] bool operator==(PollState const&) const = default;
};

/// \brief Whether two states are the same apart from the vote's idle_remaining_ms. Pure.
[[nodiscard]] bool samePollStanding(PollState const& a, PollState const& b);

/// \brief What a player can do about the poll without typing.
enum class PollAction : std::uint8_t { k_vote_yes, k_vote_no, k_toggle_ready };
```

```cpp
// src/unbound/server/game_host.hpp

/// \brief A joiner's poll actions closer together than this are dropped.
inline constexpr std::int64_t k_poll_action_min_interval_ns = 1'000'000'000;

/// \brief The poll state `agent` sees now (0 = the host's own ego).
/// \detail `vote` is set iff voteRunning(): the question, countVote over the eligible voters
///   (commandPlayers() ids without is_bot) saturated at 255 each, `own` the agent's ballot
///   (k_none without one or for an id that is not eligible), `idle_remaining_ms` from the
///   host's tick time. `ready` is set iff the match is in warmup and readyTally() is not
///   empty: its rows, isReady(agent), readyCounts(agent). An unknown agent gets the same
///   counts with own = k_none, own_ready = own_counts = false.
[[nodiscard]] PollState pollStateFor(std::uint64_t agent) const;

/// \brief The host's own ego acts on the poll.
/// \detail k_vote_yes / k_vote_no: as its `/y` or `/n` line (ballot, broadcast line, verdict),
///   except that an action equal to its standing ballot does nothing and "no vote is running"
///   is still answered privately when none runs. k_toggle_ready: toggleReady(0). Never rate
///   limited.
void localPollAction(PollAction action);
```

`GameHost`'s class Doxygen gains a "Poll" bullet with the send rule and the `k_poll_action` handling of Design, word for word (when a `k_poll_state` is sent, the two silent guards, that the chat cooldown does not apply), and `tick()`'s Doxygen names the send after the vote verdict.

```cpp
// src/unbound/net/messages.hpp

/// \brief k_poll_state (server -> client, reliable): the recipient's PollState.
/// \detail Payload: one flags byte (bit 0 vote present, bit 1 ready present; other bits must
///   be 0). Vote: question as a short string of at most k_max_chat_text_bytes, then yes, no,
///   eligible, needed, own (0..2) as bytes, idle_remaining_ms as u32 LE. Ready: own_ready and
///   own_counts as bytes (0 or 1), a row count byte (1..k_max_teams + 1), then per row
///   team_id (<= k_max_teams), humans, ready (<= humans).
[[nodiscard]] std::vector<std::byte> encodePollState(PollState const& state);
/// \brief Decodes k_poll_state.
/// \detail Throws std::runtime_error("net message: …") on a wrong type, a truncated payload, a
///   flags byte with unknown bits, own > 2, a bool byte above 1, a row count of 0 or above
///   k_max_teams + 1, a team id above k_max_teams, ready > humans, or idle_remaining_ms above
///   k_vote_idle_close_ns in ms.
[[nodiscard]] PollState decodePollState(std::vector<std::byte> const& datagram);

/// \brief k_poll_action (client -> server, reliable): one byte, the PollAction.
[[nodiscard]] std::vector<std::byte> encodePollAction(PollAction action);
/// \brief Decodes k_poll_action; throws std::runtime_error on a wrong type, a missing byte or
///   a byte that is no PollAction.
[[nodiscard]] PollAction decodePollAction(std::vector<std::byte> const& datagram);
```

`decodePollState` needs the idle bound: `net:messages` may not depend on `server`, so move `k_vote_idle_close_ns` into `poll_state.hpp` and have `server/vote.hpp` include it from there (one definition).

### Blast radius

| Header | Target | Dependents |
|---|---|---|
| `net/messages.hpp` | `//src/unbound/net:messages` | 134 |
| `server/game_host.hpp` | `//src/unbound/server:game_host` | 37 |
| `server/vote.hpp` (include moved constant) | `//src/unbound/server:vote` | 39 |
| `unbound/game/poll_state.hpp` (new) | new leaf | net, server |

`messages.hpp` is the widely included one: step 2, declarations only, done once.
Size: 8 files (`poll_state.hpp` and BUILD entry, `vote.hpp`, `messages.hpp`/`.cpp`, `game_host.hpp`/`.cpp`, net and server BUILD deps), three modules, about 80 coder turns.

### Derived data

- No snapshot, kernel, replay-format or map change. `replay/stream_memory`'s recorded message list is unchanged (its test's expected set stays).
- Every `switch` over `MessageType` needs the two new cases (`grep -rn 'case MessageType::k_voice_call' src tests tools`): host, client session (ignore `k_poll_state` for now), stress client, stream memory (not recorded), traffic tally.

## Acceptance criteria

- A joiner connected to a `GameHost` receives one `k_poll_state` after another player calls a vote, one after each ballot that changes a count, and one with no vote after the verdict or a map change; none while nothing changes (a vote idling for several seconds sends nothing).
- Its `own` is `k_yes` for the caller and `k_none` for everyone else until they vote.
- In warmup with a counting human, a joiner receives a state with `ready` rows equal to `readyTally()`; going live sends one without `ready`.
- A `k_poll_action` ballot changes the count exactly as `/y` or `/n` does and is not held by the chat cooldown: a joiner that just sent a chat line can still vote.
- A repeated equal ballot produces no broadcast line and does not move `idle_remaining_ms`' base; two actions within one second: the second is dropped.
- `k_toggle_ready` from a joiner outside warmup yields the same private line as `/ready`.
- `decodePollState(encodePollState(s)) == s` for vote only, ready only, both, neither.
- `/y`, `/n`, `/ready`, `/vote` and all their chat lines behave as before.

## Test contract

- `samePollStanding`: equal states; differing only in `idle_remaining_ms` (true); differing in any other field of vote or ready, or in presence (false).
- Codecs: round trips for the four presence classes; counts 0 and 255; question empty and of `k_max_chat_text_bytes`; `idle_remaining_ms` 0, the bound, bound + 1 (throws); each rejection listed in the Doxygen once; `PollAction` each value, an out-of-range byte, an empty payload.
- `pollStateFor`: no vote and live (empty); vote with ballots from an eligible voter, a non-eligible id, the caller; saturation is not constructed (would need 256 players) and is not tested; warmup with and without counting humans; an agent that counts and one that does not (spectator); `idle_remaining_ms` decreasing with ticks and reset by a new ballot, relation to `k_vote_idle_close_ns`, not a literal.
- `GameHost` over a loopback link (the `net_session_test` pattern): the send rule (sent on change, not on idle, first message never empty, re-sent after a reconnect when non-empty); `k_poll_action` for each action; both silent guards at one tick inside and outside `k_poll_action_min_interval_ns`; an action from a joiner without an id.
- `localPollAction`: each action; equal ballot ignored; no vote running.
- Smoke: host plus two joiners; A calls `/vote` for a map; B gets a state with one yes and its own `k_none`; B sends `k_vote_yes`; with three humans the vote passes and both get a state without a vote.
- Must not be tested: the two message type numbers, the byte layout beyond what the Doxygen states, the value of `k_poll_action_min_interval_ns`.

## Playtest steps

None of its own; PLAN-vote-hud's P-HUD-41 covers the visible result.

## Sequencing

1. `unbound/game/poll_state.hpp` with its target; move `k_vote_idle_close_ns` there, `server/vote.hpp` includes it. Green.
2. `net/messages.hpp` / `.cpp`: the two `MessageType` values, the four functions, and the new cases in every `MessageType` switch (ignore or count them). Green.
3. `server/game_host.hpp` / `.cpp`: `pollStateFor`, `localPollAction`, per-joiner last-sent state, the send in `tick()`, the `k_poll_action` case.

Parallel with the HUD and event-log plans (disjoint files, except that PLAN-event-distances also edits `net/messages.cpp`: run them one after the other).

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`; preconditions are stated as thrown errors.
- [x] Every number has a source.
- [x] Current state cited from code read for this plan.
- [x] No probe needed.
- [x] No playtest ID claimed; issue 26-11-03-17 exists and stays open (the chat path is unchanged); no "with tests".
- [x] New edges allowed by MAP; `net` does not reach `server` (the constant moves to `game`).
- [x] Blast radius filled in; the shared header is a step of its own.
- [x] No sim change.
- [x] Criteria and test contract cover every "In" line.
- [x] Open questions empty.
