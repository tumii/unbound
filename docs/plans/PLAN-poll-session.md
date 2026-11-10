# PLAN-poll-session: poll state in the session view, poll actions from the shell

Status: ready (start only after PLAN-poll-wire has landed on `main`)
Pair: low
Backlog source: docs/backlog/update-hud.md ("voting: add hud path -> in vgs menu")
Concept sources: guidance/unbound - gameplay.csv row "voicecommands (vgs),"especially in order to make public play more enjoyable, use the tribes-typical voice-command system"".
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

The main thread can read the poll state of the session it is in and hand a poll action to it, for the listen host and for a joined client alike.
It is pure plumbing along the route `VoiceRequest` already takes, so PLAN-vote-hud can stay inside ui, shell routing and app drawing.

## Scope

- In: `SessionView::poll`; `PollActionRequest`, `ShellRequests::poll`, its `issue` overload; the client and host thread mains reading the request and publishing the state; the buffer in `app/main.cpp`.
- Out: anything that issues the request or draws the state (PLAN-vote-hud); local play and the replay thread publish an empty poll and take no request; the tutorial, bench and scene viewer are untouched.

## Current state

- After PLAN-poll-wire: `unbound/game/poll_state.hpp` (`PollState`, `PollAction`), `encodePollAction`, `decodePollState`, `GameHost::pollStateFor(0)`, `GameHost::localPollAction`; the client session's `MessageType` switch ignores `k_poll_state`.
- The route to copy, `VoiceRequest`: declared in `shell/session_datums.hpp` (line 125, request-id dedup, 0 = never); `ShellRequests::voice` and `issue(RequestState&, ShellRequests&, VoiceRequest)` in `shell/requests.hpp` / `.cpp` (id counter `RequestState::next_voice`); `app/main.cpp` owns `SnapshotBuffer<VoiceRequest> voice_buffer` (line 824), passes its address as the last argument of the three thread mains (lines 918, 932, 944) and publishes `requests.voice` into it (line 980); each thread main takes it through a `RequestCursor` (`client_session.cpp` line 1062, `host_session.cpp` line 315).
- `SessionView` (`shell/session_datums.hpp` line 293) is assembled by `SessionViewBuilder` (`session/session_view.hpp`); one-shot inputs are stamped with the session's receive time (`MatchEventTag::received_at_ns`).
- The client session keeps the latest `k_match_state` sticky (`client_session.cpp` line 388, 729) and clears per-connection state on a reconnect and on a map-change Welcome.

## Design

Modules: `shell` (data and request), `session`, `app` (one buffer). New edges: `shell:session_datums` -> `//unbound/game:poll_state`; allowed (shell depends on game already through other datums).

- `PollView {PollState state; std::int64_t received_at_ns}` in `session_datums.hpp`; `SessionView::poll` defaults to empty.
- `SessionViewBuilder::setPoll(PollState const&, std::int64_t received_at_ns)`; the value is sticky across publishes until set again.
- Client: on `k_poll_state`, `setPoll(decodePollState(d), now)`. On a reconnect and on a map-change Welcome, `setPoll({}, now)`.
- Host: before each publish, `state = host.pollStateFor(0)`; when `!samePollStanding(state, last published)`, `setPoll(state, now)`; otherwise keep the published one (so `received_at_ns` marks when `idle_remaining_ms` was read).
- `PollActionRequest {std::uint64_t request_id = 0; PollAction action}`; client: `reliable.send(encodePollAction(action))`; host: `host.localPollAction(action)`; local play: taken and dropped.
- A new trailing nullable parameter `SnapshotBuffer<PollActionRequest> const* poll_buffer = nullptr` on `runClientThread`, `runHostThread` and `runPhysicsThread`, after `voice_buffer`.

### Public API sketch

```cpp
// src/unbound/shell/session_datums.hpp

/// \brief The session's poll state and when the session got it.
/// \detail `received_at_ns` is on the clock `MatchEventTag::received_at_ns` uses; a reader
///   ages `state.vote->idle_remaining_ms` by the time since then. Default: nothing to show.
struct PollView {
    PollState state;
    std::int64_t received_at_ns = 0;
};

/// \brief Sent from the main thread to the session thread when the player acts on the poll
///   (a ballot, or toggling ready). Same request_id dedup pattern as ChatRequest (0 = never
///   requested). Intent only: the server decides.
struct PollActionRequest {
    std::uint64_t request_id = 0;
    PollAction action = PollAction::k_vote_yes;
};

struct SessionView {
    // ...
    /// The running vote and the warmup's ready standing as this player sees them; empty in
    /// local play, in a replay, and before the first one arrives.
    PollView poll;
};
```

```cpp
// src/unbound/shell/requests.hpp
struct ShellRequests { /* ... */ std::optional<PollActionRequest> poll; };
struct RequestState  { /* ... */ std::uint64_t next_poll = 1; };
/// \brief Issues a poll action on `ids.next_poll` into `out.poll` (see the RespawnRequest
///   overload: the id is assigned here and incremented).
void issue(RequestState& ids, ShellRequests& out, PollActionRequest request);
```

```cpp
// src/unbound/session/session_view.hpp
/// \brief Sets the poll the next publishes carry, until set again.
void SessionViewBuilder::setPoll(PollState const& state, std::int64_t received_at_ns);
```

The three thread mains' Doxygen gains: "`poll_buffer` (nullable: no poll actions) carries the player's PollActionRequests; a new one is sent to the server as k_poll_action (client), applied with GameHost::localPollAction (host), or dropped (local play)", and the client's and host's publish paragraphs the `setPoll` rules of Design.

### Blast radius

| Header | Target | Dependents |
|---|---|---|
| `shell/session_datums.hpp` | `//src/unbound/shell:session_datums` | 85 |
| `shell/requests.hpp` | `//src/unbound/shell:requests` | 19 |
| `session/session_view.hpp` | `//src/unbound/session:session_view` | 32 |

`session_datums.hpp` is the shared one: step 1, with `requests.hpp`, declarations only.
Size: 10 files (`session_datums.hpp`, `requests.hpp`/`.cpp`, `session_view.hpp`/`.cpp`, `client_session.hpp`/`.cpp`, `host_session.hpp`/`.cpp`, `local_session.hpp`/`.cpp` signature only, `main.cpp`), three modules, about 50 coder turns. Every step copies an existing neighbour, hence `Pair: low`.

### Derived data

None (no wire, snapshot or config change). Callers of the three thread mains outside `app/main.cpp` (`grep -rn 'runClientThread\|runHostThread\|runPhysicsThread' src tools tests`) keep compiling through the defaulted parameter.

## Acceptance criteria

- A joined client's published `SessionView::poll.state` equals the last `k_poll_state` it received; it is empty after a reconnect and after a map-change Welcome until the next one.
- The listen host's published poll equals `GameHost::pollStateFor(0)` in standing, and its `received_at_ns` changes only when the standing changes.
- A `PollActionRequest` with a new id published into the buffer reaches the server once: a joiner's as `k_poll_action`, the host's through `localPollAction`; the same id twice acts once.
- Local play and the replay thread publish an empty poll.
- `issue` assigns increasing ids starting at 1.

## Test contract

- `issue(…, PollActionRequest)`: first id 1, then 2; the action is kept; other request slots untouched.
- `SessionViewBuilder::setPoll`: default empty; set then two publishes carry the same value; set again replaces it.
- Client thread through the existing session test harness (host plus client over a loopback link): a vote called on the host appears in the client's published view with `own == k_none`; a `PollActionRequest{k_vote_yes}` changes the host's count; a reconnect empties the view.
- Host thread: `/vote` through `postLocalChat` appears in the host's view with `own == k_yes`; a request with `k_toggle_ready` in warmup flips `own_ready`.
- Smoke: host and one joiner, three humans' worth of eligibility is not needed: host calls a map vote, joiner votes yes through the request, both published views end with no vote.
- Must not be tested: the parameter's position, the buffer type, exact `received_at_ns` values (only "unchanged while the standing is unchanged" and "not before the event").

## Playtest steps

None; covered by PLAN-vote-hud's P-HUD-41.

## Sequencing

1. `session_datums.hpp` (`PollView`, `PollActionRequest`, `SessionView::poll`), `requests.hpp` / `.cpp`. Green.
2. `session_view.hpp` / `.cpp`: `setPoll`.
3. The three thread mains: parameter, cursor, the publish rules; `client_session` handles `k_poll_state`.
4. `app/main.cpp`: the buffer, pass it, publish `requests.poll`.

Parallel with the event-log plans; not with a plan editing `session_datums.hpp`.

## Open questions

None.

## Ready checklist (planner)

- [x] API sketch complete with `\brief`; no real preconditions.
- [x] No numbers.
- [x] Current state cited from code read for this plan (line numbers of the `VoiceRequest` route).
- [x] No probe needed.
- [x] No IDs claimed; no "with tests".
- [x] Edge `shell -> game` exists.
- [x] Blast radius filled in; shared header first.
- [x] No sim change.
- [x] Criteria and test contract cover every "In" line.
- [x] Open questions empty.
