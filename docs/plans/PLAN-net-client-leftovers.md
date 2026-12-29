# PLAN-net-client-leftovers: the Welcome names its map; one disc helper; applySnapshot without `full`

Status: ready
Branch: feature/net-leftovers
Pair: normal
Source: docs/issues 26-12-24-02, 26-12-24-07 (session half), 26-12-24-05

Three steps, one commit each, in the order of "Sequencing". Paths without a directory are under `src/unbound/session/`.

## Goal

A joined client flies other agents' rounds itself, from the server's fire events. When a map change's Welcome overtakes the session info that names the map, it flies the new world's rounds through the old map's walls. Step 1 ends that: the Welcome names its map. Steps 2 and 3 remove a duplicated test helper and a parameter whose `false` no server sends.

Binding: simulation results, kernel hashes, recordings, snapshot format 90 and game version 2653A stay. The Welcome's layout is the one wire change. Host and client must both be built with it: an older build of 2653A cannot read the new Welcome.

## Scope

- In: the three issues above.
- Out: the rest of 26-12-22-25, a map change inside the handshake (step 1 fixes its other half and narrows the issue file); a map change's info or Welcome lost to a full outbox (26-12-11-06); the stress client, which loads no announced map; the net half of 26-12-24-07 (`src/unbound/net/host_tag_session_test.cc:86`), which another plan owns.
- No edit in the predict loop of `client_session.cpp` (from line 1639): another branch changes it.
- `PLAN-net-host-hardening.md` also edits `decodeWelcomeWorld` (a tick range) and the order of the handshake's Welcome (`client_session.cpp:433-438`: decode first, then write). Whichever lands second keeps both; the map name is then one more value decoded first.

## Current state

- `GameHost::changeMap` (`server/game_host.cpp:1425-1437`) sends each live joiner a plain session info, a plain Welcome, then both again through the reliable stream. The plain session info repeats every 200 ticks (2943, 3003; `k_roster_rebroadcast_ticks`). Every Welcome comes from `GameHost::welcomeFor`. The session info's map name is `m_server_info_base.map_name`.
- A session info names a map, a Welcome only a map generation. `encodeWelcome`: `net/messages.cpp:110-133`, `net/messages.hpp:380-400`; its decoders: `messages.cpp:217-254`, `messages.hpp:771-781`.
- The Welcome is in no recording (`replay/stream_memory.cpp`, `isRecordedMessage`). The session info is, and the replay decodes it (`session_feed.cpp:42, 294`).
- Client, main loop: the `k_welcome` case (877-1037) loads the last *announced* map (932) and builds the client on it. `adopt_session_info` (341-391) drops the client and waits for another Welcome when the session info names a map other than the loaded one. The handshake's Welcome (428-453) builds on whatever map is loaded.
- `remote_reconstructor.step` runs at 1639 and 1719 only, both after `if (!client) ... continue` (1399-1422). So a round meets the wrong map only through a client built on the wrong map.
- Event batches of a newer generation already wait for their Welcome (`HeldGameEvents`).
- `applySnapshot` (`client/game_client.hpp:293-422`, `game_client.cpp:488-748`): `full` false with `complete` true ("lean") is what no host sends: a joined client's snapshots always carry `k_projectiles` (`sync/snapshot_groups.hpp:24-25`), and the local server always sends `k_full` (`local_session.cpp:732`). `complete` false already forces `full` false (`game_client.cpp:490`).

## Design

### Step 1: the Welcome names the map of its world

| Design | Verdict |
|---|---|
| The Welcome carries the map name; the client loads that map before it builds on it | **Picked.** Held world and loaded map never differ, so nothing is held back, released late or sounded twice |
| The session info carries the map generation; remote rounds (or their events) wait until it matches | Rejected. Four bytes instead of about 35, but the gap stays and needs a treatment. A restarted host counts from generation 0 again, so an equal number can mean another map. The session info is recorded, so its decoder would need a second form for old files |

**The invariant:** while `client` exists, the loaded map is the one its Welcome named. Only two places load a map. A Welcome loads its own just before it builds the client. A session info that names another map than the loaded one drops the client first.

**The orders of arrival:**
- Session info, then Welcome (usual): as today.
- Welcome first: the client loads the new map and plays on. The session info then names the loaded map and drops nothing, and the stream's second Welcome is a stale copy. Today the client is dropped there and waits for that second Welcome.
- A late Welcome of the old world after the new map's session info: `awaiting_map_welcome` lets it in, as today. The client loads the old map again and the old rounds go on there, until the new world's Welcome loads the new map.
- A late session info of the old map after the new Welcome: the client is dropped and loads the old map. The stream's copies bring it back, or a Hello after 500 ms.
- A restarted host on another map under the same generation: the name decides.

No map generation is compared for this, so its wrap does not matter. The existing comparisons stay as they are.

**What the player sees and hears** when the Welcome comes first: the new world's agents, rounds, blasts and sounds at once and in the right places, and his own movement on the right map. Only the picture of the terrain and structures is still the old map's, since the app draws the map of `SessionView::session.map_name`. That ends with the session info: normally in the same tick or with the stream's resend, at the latest with the next repeat (2 s, and 2 s more for each repeat lost).

**Not covered:** a client that cannot load the named file, or has another map under that name. It keeps the map it had, or plays on its own file, as today: its whole session, its own movement included, is then on the wrong map.

**Edits:**

1. `net/messages.{hpp,cpp}`: the sketch below. The name goes between the seq floor and the world, through `putShortString` / `getShortString` with `k_max_map_name_bytes` (549-567; move them above their first use). `decodeWelcomeWorld` skips the name.
2. `server/game_host.cpp`, `welcomeFor`: pass `m_server_info_base.map_name`. A delayed joiner's Welcome names it too, as its session info already does.
3. `client_session.cpp`, main loop, `k_welcome`:
   - Decode `std::string const world_map` right after the world, before `adoptWelcome`, so a malformed one changes nothing.
   - Line 932 becomes `reload_map_for(world_map)`.
   - Before `delayed_onto_new_map` (915): `if (!was_delayed) begin_replay_map(world_map);`. Without it the new world is recorded into a file of the old map. The session info that then begins the right file would also leave `replay_map_begun_since_welcome` set, and the next restart of the map would start no new file.
4. `client_session.cpp`, handshake Welcome: decode the name before the link is written. Before `client.emplace`: `reload_map_for(world_map); begin_replay_map(world_map);`.
5. No other code changes. `reload_map_for` and `begin_replay_map` already ignore an empty name and the one they have; `world_goes_on`, `HeldGameEvents` and `adopt_session_info` stay.
6. Comments of `client_session.cpp` that become untrue:
   - 318-320: called with the map of a session info and of a Welcome; a no-op for the loaded one.
   - 335-337: `last_announced_map_name` tells whether a session info names a new map, and what the recording owes after a delay.
   - 928-931: loads the map the Welcome names, whichever of it and the session info came first.
   - 1001-1004: the same world also goes on at a late Welcome of the held world, adopted while an announced map change waits for its own.
   - 1007-1008: remove the issue link.
   - 430-431: "ISSUE 26-12-22-25 A join can hang when the map changes during the handshake".
7. `client_session.hpp`, the sentences that become untrue:
   - Map change (98-103): every k_welcome names its world's map; the thread loads it and builds on it, whatever session info came before. A k_session_info that names a map other than the loaded one drops the client until the next k_welcome.
   - Recording (146-156): an adopted k_welcome begins its map as a k_session_info does, unless it is the last begun one or the Welcome was adopted while delayed; so does the handshake's. The clause "a new-name Welcome adopted before its k_session_info restarts under the old stem, and that k_session_info then begins the new one" goes.
   - Delay (206-207): "the map name a later Welcome loads" becomes "the map name the recording owes when the delay ends".
   - Poll (266): "a k_session_info naming a new map" becomes "a k_session_info that drops the client".
8. `docs/status/network.md:7`: the sentence "A Welcome carries only the recipient's own agent (...) and the flags plus the head fields" gains "and names its world's map, which the client loads before it builds on it, so it never plays a world on another world's map, whichever of Welcome and session info comes first".
9. Issues. Delete 26-12-24-02. Rewrite `low-26-12-22-25-join-can-hang-on-reordered-welcome.md` to what is left, keeping file name and ID. Title: "A join can hang when the map changes during the handshake". Text: the handshake takes a Welcome and, in the same batch, the session info of a map change after it; `adopt_session_info` drops the client, the Hello goes on with the nonce that is now the stream epoch, and `welcomeRestartsStream` rejects every further Welcome. "Done when a client-thread test with a map change in that batch connects."

### Public API sketch (step 1, `net/messages.hpp`)

```cpp
/// \brief The Welcome: the type byte, `u64 agent_id`, `u32 map_generation`, `u32 stream_epoch`,
///   `varint action_seq_floor`, short-string `map_name`, then the reduced world.
/// \detail (the existing text, and:)
///   `map_name` is the map of `world`, in the form of SessionInfoData::map_name: a u8 length, then
///   its bytes, cut to the first 64. Empty: the host names no map. The Welcome is one datagram (at
///   most k_max_whole_payload_bytes) for any world with at most 4 flags, for every agent id, map
///   generation, stream epoch, floor and map name.
std::vector<std::byte> encodeWelcome(std::uint64_t agent_id, WorldState const& world,
                                     std::uint32_t map_generation = 0,
                                     std::uint32_t stream_epoch = 0,
                                     std::uint64_t action_seq_floor = 1,
                                     std::string const& map_name = {});

/// \brief The map name of a Welcome (see encodeWelcome); empty when the host names none.
/// \throws std::runtime_error on a type other than k_welcome, a datagram that ends before the
///   name does, a malformed floor varint, or a name length above 64.
[[nodiscard]] std::string decodeWelcomeMapName(std::vector<std::byte> const& datagram);
```

`decodeWelcomeWorld` throws in the same cases.

The one-datagram bound goes from 5 flags to 4. From the serializer's fixed widths: head 78, six section counts 24, the owner's record with every optional field 527 (`sync/agent_fields.hpp`), 100 per flag, Welcome header at most 27, name at most 65. That is 1121 of 1192 bytes with 4 flags and up to 1221 with 5. A bigger Welcome still arrives: the channel fragments it.

### Step 2: one helper

New `src/unbound/testing/meeting_discs.hpp`, target `:meeting_discs` (testonly, public like its neighbours):

```cpp
/// \brief The owner of the discs addMeetingDiscs adds: an agent no test world holds.
inline constexpr std::uint64_t k_meeting_discs_owner = 99;

/// \brief Adds two discs of an absent agent, high up, that meet `ticks` ticks from now. No client
///   foresees their end, since it flies each round by itself.
/// \pre `ticks` is above 0, and no round of `world` has k_meeting_discs_owner's id at an index at
///   or above the current number of rounds.
/// \detail Ids are `(k_meeting_discs_owner << 32) | <index in world.projectiles>`.
inline void addMeetingDiscs(WorldState& world, std::int64_t ticks);
```

The body is the one of `round_listing_smoke_test.cc:70-86` (same numbers), with `k_test_tick_ns` (`testing/net_test_util.hpp:27`) for `k_physics_tick_ns`, so `testing` gains no edge to `kinematics`. `client_map_wait_test.cc:843-864` and `round_listing_smoke_test.cc:52, 67-86` drop their copies; the fixture calls `addMeetingDiscs(m_start_world, ticks)`. Remove includes and BUILD deps nothing uses any more, and the link at `round_listing_smoke_test.cc:69`.

The issue file: if the net pair is still there, cut the file down to that pair; if it is already gone, delete the file.

### Step 3: applySnapshot

```cpp
/// \param complete Whether `authoritative` was decoded from every part of its snapshot
///   (ReceivedSnapshot::complete). true: a round or an agent it lacks is gone. false: it says
///   nothing about rounds, nor about the agents it lacks.
void applySnapshot(WorldState const& authoritative, bool complete = true,
                   std::uint64_t actions_received = k_every_action_received);
```

`complete` takes the second place on purpose. An old `(w, true, seq)` keeps its meaning and an old four-argument call no longer compiles; with `actions_received` second, an old `(w, true)` would compile as seq 1.

`game_client.cpp`: drop line 490 and read `complete` wherever `full` is read (500, 526, 527, 614, 727, 745). Nothing else changes there.

**Header docs** (`game_client.hpp` 38-45, 152-153, 191-198, 255, 271, 293-419): "full and complete" becomes "complete", "lean or incomplete" becomes "incomplete", "a full snapshot" becomes "a complete snapshot". The equivalence paragraph (378-385) reads: for an incomplete call, any subset of the prediction's agents in its order, and `authoritative`'s projectiles and explosions have no effect. Remove the `\todo` (419).

**Production callers.**

| Where | Becomes |
|---|---|
| `client_session.cpp:681-688` | `(…, received.complete, received.actions_received)`; the `hasSection` line goes |
| `local_session.cpp:663-673` | `(snapshot, true, decodeSnapshotActionsReceived(datagram))`; `sections` goes |
| `tests/stress/stress_client.cpp:324-329` | `(…, received.complete, received.actions_received)`; `has_rounds` goes |

**Tests that passed the sections** now pass `got->complete, got->actions_received`: `server/game_host_beam_count_test.cc:132`, `server/snapshot_viewer_rounds_test.cc:181`, `server/snapshot_delta_test.cc:880`, `server/snapshot_parts_test.cc:314`, `server/action_outbox_smoke_test.cc:156`, `net/moving_fire_smoke_test.cc:189`, `net/client_actions_smoke_test.cc:98-101`, `net/controls_batch_smoke_test.cc:144-148`, `round_listing_smoke_test.cc:167`, `client_resend_smoke_test.cc:165`. `snapshot_parts_test.cc:338` becomes `(partial->world, false, partial->actions_received)`.

**Tests that passed `full` false with `complete` true.** None is deleted. Where every agent is in the snapshot, an incomplete one takes the same path as a lean one did, so the expectations stay as they are. If one changes, the snapshot lacks an agent: fix the test's world, not the expectation.

| File | Lines | Becomes |
|---|---|---|
| `client/game_client_test.cc` | 502, 656, 701, 736, 784 | incomplete; names and comments say "Incomplete" for "Lean", "Complete" for "Full" (also the comment at 632) |
| | 1235, 1259, 1489 (the complete twin of an incomplete call) | complete: `applySnapshot(auth)`; those worlds hold no rounds |
| | 1303 | `(auth, complete)`; the test's name loses "Full" |
| | 1432 (empties the history) | incomplete |
| | 1076, 1233, 1257, 1280, 1327, 1352, 1407, 1446, 1468, 1488 (four arguments) | `(…, false)` |
| `client/own_reconcile_test.cc` | 237, 249, 289, 305, 325, 335, 391, 395, 400, 453, 484, 599 | incomplete; the helper `lean` becomes `withoutRounds` |
| | 370-376, 548-555 (loops over `full`) | loops over `complete` |
| | 263, 348 (four arguments) | `(…, false)` and `(…, false, up.fire.seq - 1)` |
| `client/remote_thrown_flag_test.cc` | 102, 137, 161, 165, 178, 204 | incomplete, renamed |
| `client/remote_round_feed_test.cc` | 147 helper `lean`; 308-325 `Apply`, 347, 630 | `withoutRounds`; `k_lean` becomes `k_without_rounds` (incomplete, every agent), `k_full` becomes `k_complete`, `k_incomplete` keeps its name (an agent is missing too) and calls `(w, false)` |
| | 418-429, 519-532 | loops over `complete` |
| | 492-509 (product of `full` and `complete`) | the `full` loop goes. Its rows lean-and-complete are the only ones dropped, because no host sends them; full-and-incomplete was already the same call as lean-and-incomplete |
| | 623 (four arguments), 764, 881 | incomplete |
| `client/client_actions_test.cc` | 319, 336, 354 | incomplete; "FullAndLean" (307) becomes "CompleteAndIncomplete" |
| `client/carried_remote_test.cc` | 295 | `(partial, false)` |
| `net/net_session_test.cc` | 626-691 | `CompleteAndIncompleteAppliesAreNoOpsForAnOwnDiscJumper`, `(snap, complete)`; the comment at 375 says "next snapshot" |

Calls with one argument or `(w, true[, seq])` stay; drop `/*full=*/` comments and a redundant `true`.

**Comments only:** `client/BUILD.bazel:157, 343`; `client/loadout_race_smoke_test.cc:24`; `server/game_host_test.cc:347`; `docs/issues/low-26-12-11-09-*.md` ("A lean or full replay" becomes "A replay"). In `sync/`, a snapshot with fewer sections is a real encoding, so only the word goes, in the three files the issue names: `serialization_test.cc` (308-310, 465-486, 1555-1565, 2384-2386, 3198, 3278-3279), `record_delta_test.cc` (542, 611-632, 949) and `deployed_at_wire_test.cc:61` say "without rounds" or "agents only", in names, constants and comments. Other `sync/` tests keep their local `k_lean`.

Remove includes and BUILD deps that nothing uses any more.

### Blast radius

Counted by text search, not by `bazel query`. Step 1: `net/messages.hpp` is included by about 168 files, so it rebuilds most of the tree once; the code change itself is in `messages.{hpp,cpp}`, `game_host.cpp` and `client_session.cpp`. Step 2: one new test header, two tests, two BUILD files. Step 3: `client/game_client.hpp` is included by 36 files; about 177 `applySnapshot(` lines in 28 files, of which most stay. Step 3 is over the usual file limit but mechanical, and comes last for that reason. No new edge between production targets.

### Derived data

None. The Welcome is in no recording, and no kernel, map or layout changes. The snapshot format and the session info stay byte for byte.

### Docs left to the orchestrator

`docs/MAP.md:280`: add `meeting_discs.hpp` to the list of `src/unbound/testing`.

## Acceptance criteria

1. Every `client.emplace` in a Welcome path of `client_session.cpp` comes after `reload_map_for` with that Welcome's own map name.
2. The predict loop, both `remote_reconstructor.step` calls, `held_game_events.*`, `joiner_link.*` and `adopt_session_info` are unchanged in code.
3. `k_game_version`, `k_snapshot_format_version` and the session info's encoder and decoder are unchanged.
4. `addMeetingDiscs` is defined once in the tree.
5. `applySnapshot` has three parameters; `grep -rn "full=" src tests` finds no `applySnapshot` call; `game_client.hpp` contains neither "lean" nor "full snapshot".
6. The files of issues 26-12-24-02 and 26-12-24-05 and every link to them are gone; 26-12-24-07 no longer names the session pair; 26-12-22-25 and its link describe only the map change inside the handshake.
7. `tools/merge_gate.sh --config=quiet` passes, with every existing test of `client_map_wait_test`, `client_delay_test`, `client_session_test` and `held_game_events_test` unchanged in what it asserts.

## Test contract

New tests are for step 1. Steps 2 and 3 are covered by the existing tests, edited as listed.

**Codec** (`net/messages_test.cc`):
- `decodeWelcomeMapName` round-trips an empty name, an ordinary one and one of 64 bytes; one of 65 comes back as its first 64. The other decoders and the world read the same whatever the name.
- A Welcome cut anywhere inside the name, and one whose length byte is 65, make `decodeWelcomeMapName` and `decodeWelcomeWorld` throw. Another message type throws.
- The two one-datagram tests (275, 285) move to the documented bound: up to 4 flags, a 64-byte name.

**Host** (`server/`): every Welcome names the map of the session info the host announces: at the join, for a spawn, after `changeMap` to another map, after one to the same map, and to a delayed joiner. A host without `configureServerInfo` names none.

**Client thread** (`client_map_wait_test.cc`). Two saved maps: "open", big enough for a long flight, and "walled", the same with a box across the line of fire (as `flatFloorWithWall` in `testing/map_fixtures.hpp`). The start map "flat" has no file, so go to a saved map first. The channel's `broadcast` must obey `loses` too, or the repeated session info gets through. A client that flies a round into a wall sounds a `k_explosion` with the round's id. Each test fails today:
- **Smoke, the Welcome overtakes.** On "walled", the host changes to "open"; every session info and the bundled Welcome are lost, the plain Welcome arrives. A bot's disc flies through where the wall was. While the host has it, no blast of it sounds, and the client shows it beyond the wall. Then the session info arrives: the view names "open", the round is still shown and no Hello went out.
- **The old Welcome comes late.** On "open", a disc flies towards where "walled" has its wall. The channel holds the plain Welcome that answers a spawn request. The host changes to "walled" with its Welcomes held too. Only the old Welcome is released, less than 400 ms after the change (at 500 ms the client's Hello makes it stale), and every later session info is lost until the rest is released. Until the disc is past the wall's place no blast of it sounds, and the client still shows it. Once the rest is released, the client is on "walled" and the disc is gone.
- **Recording** (`RecordedClientMapWaitTest`): session infos and the bundled Welcome are lost, the plain Welcome arrives, a bot fires. There is one file per map (`files()` asserts it), and the k_fire is once in the new map's file and not in the old one's. Today it is in a second file of the old map.
- **Handshake.** The host is on a saved map the client did not start with (`m_before_the_join`). The channel swaps the first session info and the Welcome behind it, so the client meets the Welcome first. It gets a body on that map, and all its Hellos carry one nonce.

`AnEndBeforeASecondWelcomeOfTheSameMapStillEndsItsRound` (584) keeps its assertions. Its name and comment say that the client waits for a second Welcome, which it no longer does: rename it to `AnEndThatOvertakesItsShotOnANewMapStillEndsTheRound`.

Do not test: exact Welcome sizes, the number of map loads, how long the picture lags the world.

## Sequencing

1. **26-12-24-02.** (a) `messages.{hpp,cpp}`. (b) `welcomeFor`; `expectBareWelcome` in `server/game_host_delay_stream_test.cc:358-368` passes `decodeWelcomeMapName(welcome)` as the last argument. (c) `client_session.cpp` with its comments, `client_session.hpp`, `docs/status/network.md`. (d) The issue files and links, the renamed test. One commit.
2. **26-12-24-07, session half.** Helper and target, then both tests, then the issue file. One commit.
3. **26-12-24-05.** Signature and `game_client.cpp`, all callers, header docs, comments, unused deps, the issue file. It builds only as a whole. One commit.

The coder makes the test edits named in this section and in steps 2 and 3, since the tree does not build or pass without them; the tests of the contract are the tester's. Code comments name no plan, date or commit.

## Playtest steps

None. The client-thread tests cover the change; it shows only when a packet is lost or reordered at a map change.

## Not established

No build, test or probe ran for this plan. The arrival orders and the statement that each new test fails today are from reading the code. The Welcome's size is counted by hand from the field widths. The expectations in the step 3 tables are reasoned, not run.

## Additions from the plan check (binding; they win over the text above)

The game version is not the coder's: the orchestrator appends the row when the branch lands. Within the branch it stays as it is.

- Where: PLAN-net-client-leftovers.md step 1, edit 3 (`if (!was_delayed) begin_replay_map(world_map);`) and edit 6 (last_announced_map_name gives 'what the recording owes after a delay'); code: src/unbound/session/client_session.cpp:908-926 and 1753-1764
  Fault: The recording defect that edit 3 is meant to end stays for a client that was delayed. Case: a watcher of a delayed match loses its host. The host comes back on another map without a delay (or the client is live there), and the Welcome arrives before the session info. The Welcome handler sets was_delayed = true and clears the delay, so the plan's line is skipped. `delayed_onto_new_map` compares replay_map_name with last_announced_map_name, which is still the old map, so it is false. With equal generations (0 after a restart) was_map_change is false too. Nothing is begun or owed, and the new map's world goes into the old map's file. The later session info then begins the right file and leaves replay_map_begun_since_welcome set, which is the side effect the plan names as the reason for the edit. With differing generations owed_replay_map becomes last_announced_map_name, the old name, so a second file of the old map is opened for the new world. The same assignment has a second problem: if owed_replay_map is still set when a live Welcome comes, begin_replay_map(world_map) stores the new name there and line 920 overwrites it with the old one. Today's code has the first defect as well, so this is a gap in the fix, not a regression.
  Do: Have the plan use the Welcome's own name in this block. `delayed_onto_new_map` compares replay_map_name with world_map (false when world_map is empty), and owed_replay_map is set to world_map, falling back to last_announced_map_name only when the Welcome names no map. Correct the comments at 335-337 and 913-914 and the 'Delay (206-207)' header sentence to match. Add a case to DelayedClientRecordingTest: reconnect to a host without a delay on another map, with the session infos lost until a world has been recorded; expect one readable file per map.
- Where: PLAN-net-client-leftovers.md step 1, edits 2 and 6 to 8; src/unbound/server/game_host.cpp:1858-1862, src/unbound/server/game_host.hpp:311 and 1033-1047, src/unbound/session/client_session.cpp:195-196
  Fault: The list of sentences to change is incomplete. (a) game_host.cpp:1860 says the session info goes before the Welcome because 'the joiner needs the map name to load the correct map before building its GameClient'. That is no longer the reason. (b) client_session.cpp:195-196 says a recorded map begins when the server announces it through adopt_session_info. After the change a Welcome begins one too. (c) No edit touches game_host.hpp, although the test contract asks for host tests that every Welcome names the announced map and that a host without configureServerInfo names none. The tester works from public headers only, and game_host.hpp documents what a Welcome names (line 311, the action seq floor) without the map.
  Do: Add these to the edit list: the comment at game_host.cpp:1858-1862, the comment at client_session.cpp:194-196, and one Doxygen sentence beside game_host.hpp:311: every Welcome names the map of the session info the host announces, for delayed joiners too, and an empty name without configureServerInfo.
- Where: PLAN-net-client-leftovers.md 'The orders of arrival', third bullet (late Welcome of the old world); src/unbound/session/client_session.cpp:211-222; src/unbound/replay/reader.cpp:89
  Fault: The plan does not say what this order does to a recording, and the result is new. The session info of the new map begins the new map's file and drops the client, so no world is recorded. The late old Welcome then calls begin_replay_map with the old name. That closes the new map's file without a world, which ReplayReader refuses, and opens a second file of the old map. The new Welcome opens a second file of the new map. Today the old world lands in the first new-map file, which is wrong but readable. The order is rare, and the outcome is the class of defect in ISSUE 26-12-22-16, but that issue names only map changes in quick succession.
  Do: Either state this outcome in the plan and add the order to ISSUE 26-12-22-16, or delay the file begun by a session info until the first world, as that issue proposes. The first is enough for this step.
- Where: PLAN-net-client-leftovers.md 'Not covered' and 'The invariant'; src/unbound/session/client_session.cpp:321-334 and 367-385
  Fault: The description of a client that cannot load the named file is wrong. A failed load leaves loaded_map_name unchanged, so every repeated session info (every 200 ticks) again names 'another' map. Each one drops the client, which waits, sends a Hello after 500 ms and is rebuilt on the old map. The session is therefore interrupted about every 2 s; it does not simply play on with the map it had. The invariant 'while client exists, the loaded map is the one its Welcome named' does not hold in this case either. The behaviour is the same today, so only the text is wrong.
  Do: Correct the 'Not covered' paragraph: after a failed load the client is dropped at every repeated session info and joins again, as today. Limit the invariant to a map that loads.
- Where: PLAN-net-client-leftovers.md 'What the player sees and hears'; src/unbound/app/main.cpp:1700-1726
  Fault: The plan says only the picture of the terrain and structures is still the old map's until the session info arrives. The app replaces its map, the overview used by the spawn picker, the overview structures and the flag stand objectives together, and only when the session info's name changes. So a player who lost his body in the map change can also be choosing a spawn on the old map's overview in that time. Today's code has the same window.
  Do: Extend the sentence to the spawn picker's map and the objectives, which also follow the session info.
- Where: PLAN-net-client-leftovers.md 'Test contract', Client thread
  Fault: Two results the design claims have no test. (1) 'A restarted host on another map under the same generation: the name decides' is the main argument against the rejected design, but no client-thread test reconnects to a restarted host on another map with the Welcome first. (2) Beginning the map at the Welcome is justified by the next restart of the same map starting its own file. The recording test stops before such a restart, and the handshake test does not record, so leaving begin_replay_map out of the handshake would go unnoticed. By reading, the four listed client-thread tests do fail on today's code for the reasons the plan gives.
  Do: Add a reconnect test with a restarted host on another saved map, generation 0 on both sides and the session infos lost: a bot's round must fly by the new map's walls. Add a recorded handshake with the Welcome first, followed by a restart of the same map, and expect a second file of that map.
- Where: src/unbound/session/client_session.cpp, joined loop, `reliable.reset(epoch)` after `decodeWelcomeStreamEpoch` (added to step 1, edit 3)
  Fault: While a restart is pending, a Welcome resets the reliable stream on its epoch alone. A Welcome that `decodeWelcomeWorld` or `decodeWelcomeMapName` later refuses therefore still resets it; bundles behind it may be delivered and acked, and the real Welcome then resets the stream again.
  Do: Reset the stream, clear the held events and end the pending restart only for a Welcome whose world, action seq floor and map name decode. The tester adds a client-thread case if the existing fixtures can send such a Welcome: the refused one changes nothing, the real one behind it connects.
