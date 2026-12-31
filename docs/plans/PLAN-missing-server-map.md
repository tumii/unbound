# PLAN-missing-server-map: a client without the server's map leaves and says so

Status: ready
Pair: normal
Backlog source: none; closes `docs/issues/low-26-12-31-03-client-without-the-servers-map-is-stuck.md`
Concept sources: none (no CSV row covers joining)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Not in parallel with `PLAN-rejoin-keeps-team.md`: both edit `session/client_session.{hpp,cpp}`. Either order works.

## Goal

A client that cannot load the server's map is interrupted every 2 s, plays on the wrong map and sees an endless "loading" box. It now leaves the server and names the map on the screen.

Developer decision (2026-12-31): leave with a message; the client does not stay connected to wait for another map.

## Scope

- In: a missing or unreadable map file at the join, at a map change and at a reconnect; the message in the connecting box; the window trying a failed load once per announcement.
- Out: a map file of the same name with other content than the server's (not noticed, a separate question); downloading maps; returning to a menu instead of closing the window; the host's own failed map load; the replay viewer.

## Current state

- `src/unbound/session/client_session.cpp`, `runClientThread`: `reload_map_for(name)` loads the map and on an exception only prints. It is called in `adopt_session_info` (handshake and main loop), in the handshake's Welcome and in the main loop's Welcome case. After a failure `loaded_map_name` stays, so each repeated `k_session_info` drops the client again.
  - `send_leaves` frees the place on the host; it runs only when a stop was requested.
  - The main loop's `k_join_refused` case is the shape of an ended session: set `connect_progress.refusal`, publish the view, return.
  - `begin_replay_map` runs before the load in `adopt_session_info` and in the main loop's Welcome case, so a map that never loads would leave a recording without a world.
- `src/unbound/shell/connect_progress.{hpp,cpp}`: `ConnectRefusal`, `ConnectProgress`, `connectBoxTitle`, `connectHintLines`. `app/main.cpp` draws the connecting box whenever `refusal` is not `k_none`.
- `src/unbound/shell/map_load_notice.hpp` `stepMapLoad`: after a failed load `pending` still equals the announced name and `box_presented` is true, so `load_now` is set in every frame. The caller in `app/main.cpp` prints and resets `load_progress`.
- Tests that rely on today's behaviour, by reading (not run): `client_map_wait_test.cc` `AMapThatFailsToLoadDropsTheClientAtEveryLaterSessionInfo` pins it; `client_session_test.cc` `PollMapSwitchSmokeTest` changes to `ubd_drop`, whose file is not in the test's `data`. The other client-thread tests that change the map have the file in `data` or save it first.

## Design

**Session thread**

- `reload_map_for` returns whether the named map is loaded afterwards: true for an empty name, the loaded map and a successful load; false after a failure, which it still prints with the exception's text.
- New lambda `leave_without_map(name)`: sets `connect_progress.refusal = ConnectRefusal::k_map_missing` and `connect_progress.missing_map = name`, prints `[net] <host>:<port>: left -- <mapMissingText(name)>`, calls `send_leaves`, sets the connect progress on the view, publishes the view and is followed by `return` at each call site. `connect_progress` moves up to where the lambdas can see it.
- Call sites, each right after the failed load, before anything else is built or sent:
  - `adopt_session_info` returns false when the load failed; both callers leave.
  - The handshake's Welcome: before `client.emplace`.
  - The main loop's Welcome case: `reload_map_for(world_map)` moves to right after the adoption check, and the client leaves there. Nothing between the old and the new place reads the loaded map.
- `begin_replay_map` runs after the successful load in `adopt_session_info`; nothing is recorded between the two places.
- A session info received while delayed loads nothing, as today. A Welcome while delayed does load, so a delayed spectator without the new map leaves at the server's map change, before its picture gets there. Accepted.
- `leaveEpochs` names the right epochs in every state: `adoptWelcome` and the handshake set `stream_epoch` before the load.

**Box**

- `ConnectRefusal` gets `k_map_missing`, `ConnectProgress` gets `missing_map`. Title "left <host>:<port>", connected or not; reason line `cannot load the server's map "<stem>"`, then "close the window to quit". The wording covers a missing and a damaged file.
- `//src/unbound/shell:connect_progress` gains the dep `//unbound/common:file_kinds` (`mapStemOfPath`); `* -> common` is allowed.

**Window**

- `MapLoadState` gets `failed`, the announced name whose load failed. The catch block in `app/main.cpp` that handles an uncommitted failure calls `noteMapLoadFailed(map_load_state)`.
- `app/main.cpp` passes an empty announced name to `stepSessionMapLoad` while `view->connect.refusal == ConnectRefusal::k_map_missing`, as it does for a replay, so the loading box does not stand over the message.

No config key, binding, wire or map-format change.

### Public API sketch

```cpp
// src/unbound/shell/connect_progress.hpp
/// \brief Why a connect attempt or a session ended; final once set. k_map_missing: the client left
///   by itself because it cannot load the server's map; every other reason is the host's.
enum class ConnectRefusal : std::uint8_t {
    k_none, k_server_full, k_kicked, k_version_mismatch, k_map_missing
};
// in ConnectProgress:
/// \brief The session map name that did not load ("maps/<stem>.map.ubd"); meaningful only when
///   refusal is k_map_missing (empty otherwise).
std::string missing_map;

/// \brief `cannot load the server's map "<stem>"` with stem = mapStemOfPath(map_name).
/// \detail Also used for the client's console line. Pure.
[[nodiscard]] std::string mapMissingText(std::string_view map_name);

// connectBoxTitle: refusal k_map_missing gives "left <host>:<port>", whatever `connected` is.
// connectHintLines: refusal k_map_missing gives mapMissingText(progress.missing_map), then
//   "close the window to quit".

// src/unbound/shell/map_load_notice.hpp
// in MapLoadState:
std::string failed;  ///< the announced name whose load failed, not tried again; or empty

/// \brief The load of state.pending failed: `failed` becomes the pending name; pending and
///   box_presented clear, loaded_at_ns clears. Nothing happens without a pending name.
inline void noteMapLoadFailed(MapLoadState& state);
```

`stepMapLoad`'s `\detail` gains:

- `announced` non-empty, different from `current` and equal to `failed`: nothing is loaded and no box is drawn; pending stays empty.
- `failed` clears when `announced` is empty, equals `current` or is another name, so a later announcement of the same name is tried once more.

`stepSessionMapLoad`: a frame with a non-empty `loading` different from `current` clears `failed`, since a session that loads the map again announces it anew.

`runClientThread`'s Doxygen, under "Map change", replaces "unless that map failed to load ... until the next k_welcome":

> A map that does not load, named by a k_session_info or a k_welcome, in the handshake or later, ends the thread: it sends the k_leave copies as for a requested stop, publishes ConnectProgress with refusal k_map_missing and the map's name, and returns. It never plays on another map than the one its Welcome named. While delayed only a k_welcome does that; a k_session_info then loads nothing.

The sentence on which ends send a k_leave names this end too.

### Blast radius

- `//src/unbound/shell:connect_progress`: 163 dependents, 103 tests. `//src/unbound/shell:map_load_notice`: 165 dependents, 104 tests. Both headers change in one step of their own, first.
- `//src/unbound/session:client_session`: 31 dependents, 22 tests.
- Expected size: `connect_progress.{hpp,cpp}`, `map_load_notice.hpp`, `shell/BUILD.bazel`, `client_session.{hpp,cpp}`, `app/main.cpp`, the issue file, four test files and `session/BUILD.bazel`: 12 files, under 90 coder turns.

### Derived data

None.

## Acceptance criteria

- A client whose host names a map it cannot load ends its thread and publishes `k_map_missing` with that name: at the join, at a map change and at a reconnect.
- The host releases that client without waiting for its timeout.
- No recording file is begun for the map that did not load.
- `connectBoxTitle` and `connectHintLines` give the texts above; the other refusals' texts are unchanged.
- `stepMapLoad` sets `load_now` at most once per announcement when `noteMapLoadFailed` follows it.
- `app/main.cpp` calls `noteMapLoadFailed` in the uncommitted failure branch and hides the loading box while the refusal is `k_map_missing`.
- The issue file and the `ISSUE 26-12-31-03` line are gone; the Doxygen reads as above.

## Test contract

- `connect_progress_test`: `mapMissingText` for a path and a bare stem; title and exactly two lines for `k_map_missing`, connected and not.
- `map_load_notice_test`:
  - announced, presented, load, `noteMapLoadFailed`: many further frames with the same name neither load nor draw;
  - `failed` clears by an empty name, by `current` and by another name; the first name then loads once more;
  - a `loading` of the failed name, then its announcement, loads once;
  - `noteMapLoadFailed` without a pending name changes nothing.
- `client_map_wait_test`, real client thread:
  - replaces `AMapThatFailsToLoadDropsTheClientAtEveryLaterSessionInfo`: a map change to a map without a file ends in `k_map_missing` with that name, and `GameHost::joinerCount()` is 0 well before `k_client_timeout_ticks`;
  - the host is on such a map before the client joins, session info first and Welcome first: the same;
  - a file that exists but does not decode: the same;
  - a host that restarts on such a map: the same after the outage.
- `client_session_test` `PollMapSwitchSmokeTest`: add `//maps:ubd_drop` to the target's `data`, so the client can load the map it is sent to.
- Smoke: the map-change case.
- Must not be tested: the console lines, the time until the client leaves beyond "before the host's timeout", the box's layout.

## Playtest steps

- P-NET-92 The server's map is missing: on machine A only, after `bazel build //...`, run `cp -L bazel-bin/maps/ubd_drop.map.ubd bazel-bin/src/unbound/app/main.runfiles/_main/maps/ubd_only_here.map.ubd` (the folder the host lists its maps from), then `./play --host`. Machine B, another checkout without that file, joins with `./play --connect <A's IP>` and spawns; then A types `/force map ubd_only_here`.
  - Correct: B shows a centred box "left <A's IP>:7777", `cannot load the server's map "ubd_only_here"`, "close the window to quit", readable at 1280x720 and 1920x1080; no loading box stays; A sees B's "left" line at once; closing B's window quits. Joining again while A is on that map gives the same box within about a second.
  - Wrong: the picture jumping every 2 s, a loading box that stays, or B playing on the old map.
  - Remove the copied file from A afterwards.

Supersedes no step.

## Sequencing

1. `connect_progress` and `map_load_notice` with their BUILD dep.
2. `client_session.{cpp,hpp}`: the load result, leaving, the replay order, the Doxygen.
3. `app/main.cpp`: `noteMapLoadFailed` and the hidden loading box.
4. Delete the issue file and its link.

Each step builds; after step 2 the two tests named in "Current state" fail until the tester's change. `PLAN-spectator-spawn-marker.md` can run at the same time (disjoint files).

## Open questions

None.
