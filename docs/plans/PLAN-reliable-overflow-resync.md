# PLAN-reliable-overflow-resync: a joiner whose reliable outbox overflows gets its lost state back, or is released

Status: ready
Pair: normal
Backlog source: the 16v16 netcode audit, `docs/reports/2026-12-10-netcode-16v16-audit.md` issue #24 ("a joiner whose outbox overflows is only counted and logged") and issue #4 ("no cap or backoff on resends per drain"). The developer signed off on the resync design and decided four points: release after 5 s, restate the lost stateful messages, cap resends at 64 per drain, keep one "network hiccup" line.
Concept sources: none (netcode robustness).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

A full reliable outbox refuses new messages today, and the host only counts and logs that.
The stream itself never breaks: a refused message gets no seq number, so once the client acks again the queued backlog arrives in order.
What is lost are the refused messages.
Some of them are state the client keeps for good: loadouts, its team assignment and the end-of-match summary.

This plan does three things:
- It restates that state once the outbox has room again, and tells the player in one private line that messages were lost.
- It releases a joiner whose oldest unacked reliable payload has waited 5 s, exactly like the silence timeout does.
- It caps the resends one drain sends, so a peer that never acks cannot draw about 20k datagrams/s for those 5 s.

The audit finds that an honest 16v16 client never fills the 1024-slot outbox (audit, "refuted" list).
So the restate protects larger sessions (up to `k_max_players_limit` = 128) and brief client stalls.
The release and the cap bound what a stuck or abusive client costs.

## Scope

- In:
  - `ReliableStream` records when each payload was first sent and exposes the oldest unacked one's first-send tick and the free outbox room.
  - `ReliableStream::drainOutgoing` sends at most `max_resends_per_drain` (64) resends per call, oldest first. First sends and the ack are never capped.
  - `GameHost` releases a joiner whose oldest unacked reliable payload was first sent more than `k_client_timeout_ticks` (500) host ticks ago. The release is the timeout's release: `k_player_left`, `releaseJoiner`, slot erased, roster dirty. It prints one line.
  - `GameHost` remembers what a refusal lost at the stateful send sites (loadouts, team assignment, match summaries) and restates it when the outbox has `k_reliable_restate_room` (16) free slots. The restate is followed by one private server line, `network hiccup: some messages were lost`. Any refusal makes that line owed, including at sites that ignore `send`'s result.
  - A restate counter, `GameHost::reliableRestates()`, and one stdout line per restate. These replace the "[host] reliable outbox full" line.
  - The existing tests the stuck release breaks (measured, see Blast radius) get an acking client stream.
- Out (non-goals and follow-ups):
  - Any wire, message or game-version change. Any client-side change (`client_session.cpp`, the stress client).
  - Re-basing the stream, resetting seq numbers, or touching `events_from`, `last_poll`, snapshot baselines or `ticks_without_traffic`.
  - Restating one-shot messages: chat, kill feed and match events, hit confirms, damage taken, voice lines, action verdicts, game events. They stay lost; the hiccup line covers them.
  - Restating the map-change `k_session_info`/`k_welcome` pair (deferred; the orchestrator files it as an issue). `changeMap` sends both plainly and on the reliable stream (`game_host.cpp:978-981`). If both reliable copies are refused and both plain copies are lost, a client that resumes acking within 3 s stays on the old map while datagrams keep arriving: its map-wait re-Hello only starts once `k_session_info` has arrived. The developer's decision 2 named loadouts, team and summary only.
  - Bounding the restate under sustained near-full traffic (accepted). A joiner that keeps acking while honest traffic holds its outbox within `k_reliable_restate_room` of full gets no restate, and while `loadouts_owed` is set its per-tick loadout changes stay withheld. The stuck release does not fire either, since the front payload keeps getting acked. Holding about 1000 payloads in flight while the front is acked within 5 s needs a sustained host send rate the audit did not find even at 128 players; the case is named, not bounded.
  - The client-to-host stream (the cap applies to it through the shared default, nothing else changes).
  - New stress-harness options (outbox cap, ack withholding) and a per-joiner RTT or adaptive resend interval (audit plan candidate A).
  - A test-only outbox-cap knob on `GameHost`: tests fill the 1024-slot outbox through `postLocalChat`, as `GameHostAbuseTest.AFullReliableOutboxIsCounted` already does.

## Current state

- `src/unbound/net/reliable_stream.hpp` / `.cpp` (target `//src/unbound/net:reliable_stream`):
  - `send` refuses without minting a seq when the outbox holds `max_outbox` (1024) payloads and counts the refusal in `refusedSends()` (`reliable_stream.cpp:9-20`; config field `reliable_stream.hpp:43`).
  - `Pending` holds `seq`, `payload` and `last_sent_tick` (`reliable_stream.hpp:114-119`).
  - `drainOutgoing` (`reliable_stream.cpp:71-85`) sends every payload that has never gone out or whose `last_sent_tick` is `resend_interval_ticks` old, front to back, with no cap, then the ack when one is due.
  - `reset` (`reliable_stream.cpp:87-94`) clears the outbox and seqs and keeps `m_refused_sends`.
  - `ReliableStreamConfig` is built positionally in one test (`reliable_stream_test.cc:228`, `{20, 2}`), so a new field must go last.
- `src/unbound/server/game_host.cpp` / `.hpp` (target `//src/unbound/server:game_host`):
  - Each joiner's stream is built in `onHello` with `resend_interval_ticks = m_snapshot_period_ticks` (`game_host.cpp:1246-1247`). That is 5 ticks in every session (`session/session_tuning.hpp:19`, `k_snapshot_period_ticks`).
  - `tick()` drains every joiner's stream once per tick (`game_host.cpp:2133-2145`). The same loop prints the first refusal per slot (`refusal_logged`, `game_host.hpp:1067-1068`). The class doc describes this at `game_host.hpp:317-320`.
  - The liveness loop at the top of `tick()` (`game_host.cpp:1865-1880`) releases a joiner silent for more than `k_client_timeout_ticks` (`game_host.hpp:59`, `inline constexpr int`, 500 ticks = 5 s). Its `k_player_left` goes into `host_events`, which `:1911` appends to this same tick's `m_match_events`. It runs before `++m_ticks_since_start` (`:1884`). The drain uses the incremented value, cast as `static_cast<std::int64_t>(m_ticks_since_start)` (`:2137`; the member is `std::uint64_t`, `game_host.hpp:1237`).
  - Stateful reliable send sites, none of which checks `send`'s result:
    - loadouts: `queueAllLoadouts` (`game_host.cpp:1219-1230`, send at `:1226`), called from `onHello` (`:1265`) and `changeMap` (`:982`); the per-tick loadout changes (`:1890-1899`, send at `:1898`);
    - team: `forceTeam` (`:830`, `forced = true`), `forceSpectate` (`:843`, `forced = true`), the `k_auto_team` handling in `handleDatagram` (`:1500` for an id-less joiner, `:1504` for one with an id, both `forced = false`);
    - team changes that send no `k_team_assigned`: an explicit `k_join_team`/`k_spectate` request (`:1509` sets `pending_team` for an id-less joiner, `:1520` `assignSpectator`, `:1522` `assignTeam`), the pending team applied at first spawn (`:1411`), and `resetTeamsForNewMode` (`:865` `assignSpectator`, `:867` drops a pending team). The host reads a joiner's team as `agent_id ? m_server.teamOf(*agent_id) : pending_team.value_or(0)` (`:138-139`, `:1308-1309`);
    - match summary: `summary_datagrams` built at `:1933-1937`, sent to every joiner at `:1965-1967`.
  - `k_poll_state` already checks `send` and retries next tick (`:1999-2002`).
  - `onHello` resets the stream (`:1261`) and re-queues all loadouts (`:1265`). `changeMap` re-queues all loadouts after the reliable Welcome (`:980-982`).
  - `releaseJoiner` (`:1655-1662`) adds the stream's refusals to `m_released_reliable_refusals` (`game_host.hpp:1362-1363`) and removes the body. `reliableSendsRefused()` (`game_host.hpp:873-876`, `game_host.cpp:1649-1653`) sums them.
  - `sendServerLines(Joiner&, lines)` (`game_host.cpp:742-747`) sends private server chat lines on a joiner's stream.
- Match summaries: in a round-based ladder the deciding set's tick emits `k_match_end` and then, through `recordMatchEnd` → `endMap`, `k_map_end` (`rules/match.cpp:669-685`, `:708-727`). `GameServer` builds one summary per such event in event order (`game_server.cpp:1109-1124`), so that tick carries a `k_match` summary followed by a `k_map` summary. The fixture `GameHostSmokeTest.ADuelMapEndsAfterTwoSetsWithAForfeitBetween` (`game_host_test.cc:5676`) plays such a map.
- Client (unchanged, relied on):
  - `k_team_assigned` sets the session team. A `forced` one increments the forced-move counter once per message (`client_session.cpp:913-924`). The session team drives the bodiless view and the duel spawn intent (`:1084`, `:1289`); a joiner with an id also learns its team from its stats row (`:774`).
  - `k_agent_loadouts` rows merge into the loadout cache (`:926-932`). `k_match_summary` replaces the shown summary (`:847-849`).
  - With no server datagram for 3 s the client enters outage mode (`:587`, `:1030-1034`). It stops input traffic and re-Hellos every 1 s (`:588`, `:1044-1050`). A Hello outside `k_hello_repeat_min_ticks` (25) empties the host outbox through `reset()`.
  - While awaiting a map-change Welcome it re-Hellos every 500 ms (`:1013-1020`).
  - The stress client (`tests/stress/stress_client.cpp:212`, `:364`) unwraps and drains its own `ReliableStream`, so it acks and the stuck release does not touch stress runs.
- STATUS: `docs/status/network.md` bullet "One reliable stream per joiner" (line 8) describes the refusal count and the log line.
- Issues: none open for this. `low-26-11-04-15` (loadout cache seam, reconnect order) is related but not touched.
- Tests: `src/unbound/net/reliable_stream_test.cc` (317 lines), `src/unbound/server/game_host_test.cc` (7468 lines; `AbuseRig` at `:633`, `handshake` with an optional caller-owned `ReliableStream` at `:139`, the refusal test at `:777-784`; `TestClient` with its own acking stream at `:2815`).

## Design

Modules touched: `net` (`reliable_stream`) and `server` (`game_host`), plus the test fixes in `net_session_test.cc` (package `net`, test only). No new library targets, no new dependency edges, no wire change.

### ReliableStream

- `ReliableStreamConfig` gains a last field, `std::size_t max_resends_per_drain = 64;`. That is the developer's decision.
  - Volume: the host drains every tick and resends after 5 ticks. A peer that never acks with a full 1024 outbox draws about 1024 / 5 ≈ 205 resends per tick (about 20k datagrams/s) uncapped. Capped, it draws at most 64 per tick (6.4k datagrams/s).
  - An honest host outbox at 16v16 holds far fewer than 64 due payloads per tick, so the cap does not touch it.
- `Pending` gains `std::optional<std::int64_t> first_sent_tick` as its last member. `drainOutgoing` sets it on a payload's first send and never changes it on a resend.
- `drainOutgoing(now_ticks)` walks the outbox front to back:
  - a never-sent payload always goes out, uncounted;
  - a due resend goes out while fewer than `max_resends_per_drain` resends went out in this call, and is otherwise skipped with `last_sent_tick` unchanged, so it stays due for the next call;
  - the ack goes out when due.

  Oldest first, intended: the front payloads are the ones that block cumulative delivery. A payload the cap skips gets its turn once the front is acked.
- New `oldestUnackedFirstSent()`: the front payload's `first_sent_tick`. It is nullopt when the outbox is empty or its front has not gone out yet. Payloads go out in order, so when the front has not gone out, nothing has.
- New `outboxRoom()`: `max_outbox - unackedCount()`.
- `reset()` needs no change: the outbox is cleared, so `oldestUnackedFirstSent()` becomes nullopt.

### GameHost: the backstop release

- In the liveness loop (`game_host.cpp:1865-1880`), let `now = static_cast<std::int64_t>(m_ticks_since_start)` at that point (before its increment), cast the way the drain casts it (`:2137`), so the subtraction is signed and never wraps.
- A joiner is released when it is silent (`ticks_without_traffic > k_client_timeout_ticks`, as today), or when `oldestUnackedFirstSent()` holds a value and `now - *value > k_client_timeout_ticks`. A first-send tick is always at most `now`, so the difference is never negative.
- Both cases take the same release path: `k_player_left` into `host_events` when it has an id (so it lands in this same tick's `matchEvents()`), `releaseJoiner`, erase, `m_roster_dirty = true`.
- The stuck case (stuck and not silent) also prints `[host] peer <peer> released: reliable messages unacked for 5 s` (peer as `unsigned long long`, like the existing line).
- Threshold source: decision 1. It equals the silence timeout and is 2 s above the client's 3 s outage re-Hello, so an honest client with a dead downlink re-Hellos and empties the outbox before it fires.
- A fully silent client can meet the stuck test up to about one RTT before the silence test (its oldest unacked payload can predate its last datagram by up to an RTT). The release is identical either way, so this is accepted.
- Measured (probe `overflow-stuck-1`, see Blast radius): an `AbuseRig` joiner that sends inputs every tick and never acks is released on the 500th pump after its handshake.

### GameHost: remembering what was lost

New `Joiner` fields, replacing `refusal_logged` (`game_host.hpp:1067-1068`):

```cpp
// All agents' loadouts must be queued again: a k_agent_loadouts message to this joiner was
// refused and no full set has been queued since.
bool loadouts_owed = false;
// A k_team_assigned to this joiner was refused (or deferred behind a refused one): the next
// restate sends the joiner's team as the host has it then.
bool team_owed = false;
// The restated k_team_assigned is forced: one of the refused or deferred ones was.
bool team_owed_forced = false;
// k_match_summary datagrams refused (or deferred), in order.
std::vector<std::vector<std::byte>> owed_summaries;
// reliable.refusedSends() when the last hiccup line was queued (or at the last Hello): a higher
// count owes the line.
std::uint64_t refusals_at_restate = 0;
```

Rules at the send sites, with "while something of that kind is owed, a new message of that kind joins the owed state instead of being sent", so the client receives each kind in order:
- **Loadouts.**
  - `queueAllLoadouts(Joiner&)` sets `joiner.loadouts_owed` to "one of its messages was refused". A full set queued whole satisfies anything owed. This covers `onHello`, `changeMap` and the restate.
  - The per-tick loadout changes (`:1898`) are not sent to a joiner with `loadouts_owed` set, because the restated full set carries them. A refused one sets `loadouts_owed`. `feedRecord` is unchanged.
- **Team.** A new private helper `void sendTeamAssigned(Joiner& joiner, TeamAssignedData data)` replaces the four `encodeTeamAssigned` sends (`:830`, `:843`, `:1500`, `:1504`):
  - if `team_owed` is set, `team_owed_forced |= data.forced` and nothing is sent;
  - otherwise `data` is sent, and a refusal sets `team_owed = true`, `team_owed_forced = data.forced`.

  Only the forced flag is remembered, never a team id. The restate reads the team from the current state through a new private `std::uint8_t joinerTeam(Joiner const&) const`: `agent_id ? m_server.teamOf(*agent_id) : pending_team.value_or(0)`, the rule the host already applies at `:138-139` and `:1308-1309` (those two sites may call the helper). So a team change after the refusal that sends no `k_team_assigned` (an explicit `k_join_team` or `k_spectate`, a pending team applied at spawn, a mode change) is what the client gets, not the stale refused team. Those silent sites stay unchanged. The forced flag reaches the client exactly once, so its forced-move counter is neither lost nor counted twice. Several lost forced moves fold into one.
- **Summaries.** At `:1965-1967`, each datagram is appended to `owed_summaries` when that vector is non-empty or when `send` refuses it.
- **Hello** (`onHello`, after `reliable.reset()`): `team_owed = team_owed_forced = false`, `owed_summaries.clear()`, `refusals_at_restate = reliable.refusedSends()`. `loadouts_owed` follows from the `queueAllLoadouts` call there. The Welcome, roster and recent chat restate the rest, as for any reconnect today.
- `changeMap` keeps `team_owed`, `team_owed_forced` and `owed_summaries`. `loadouts_owed` follows from its `queueAllLoadouts` call.

### GameHost: the restate

New private `void restateLostState(Joiner& joiner)`, called for every joiner in the drain loop (`game_host.cpp:2135-2145`) just before that joiner's `drainOutgoing`. So a restate queued this tick leaves this tick, after the backlog.

```
owed = loadouts_owed || team_owed || !owed_summaries.empty()
       || reliable.refusedSends() > refusals_at_restate
if !owed or reliable.outboxRoom() < k_reliable_restate_room: return
if loadouts_owed: queueAllLoadouts(joiner)
if team_owed:
    if reliable.send(encodeTeamAssigned({joinerTeam(joiner), team_owed_forced})):
        team_owed = team_owed_forced = false
send the owed_summaries front to back; erase the ones that went in; stop at the first refusal
if reliable.send(<the hiccup line as a private server chat line>) then refusals_at_restate = reliable.refusedSends()
++m_reliable_restates
print "[host] peer <peer>: reliable outbox overflowed, owed messages queued again"
```

- A restate counts and prints even when only the hiccup line was owed (only one-shot messages were refused): it is the tick the owed messages, line included, were queued again. The counter and line wording say that.
- The hiccup line is `ChatLine{k_server_chat_agent_id, ChatScope::k_all, std::string(k_network_hiccup_line)}`, encoded like `sendServerLines` does.
- A refusal inside the restate leaves its part owed (the refusal also raises `refusedSends`, so the line stays owed). The next tick with room tries again. The backstop bounds how long that can go on.
- `k_reliable_restate_room` = 16, an engineering choice. A restate is at most one loadout message per 255 agents (one at 128 players plus bots up to 255), one team message, the summaries owed (normally one, two on a ladder's map-deciding tick) and one line. Waiting for 16 free slots means the client is acking again, and the restate fits with room left for the tick's other traffic.
- The listen-host ego has no stream and is untouched. Bots are not joiners.
- The replay record feed is unchanged: refusals affect only per-joiner streams.

### Numbers

| Constant | Value | Source | Lives in |
|---|---|---|---|
| `max_resends_per_drain` | 64 | developer decision 3 | `ReliableStreamConfig`, `reliable_stream.hpp` |
| release threshold | `k_client_timeout_ticks` (500 ticks, 5 s) | developer decision 1 | existing, `game_host.hpp:59` |
| `k_reliable_restate_room` | 16 | engineering choice above | new `inline constexpr std::size_t` in `game_host.hpp`, next to `k_client_timeout_ticks` |
| `k_network_hiccup_line` | `"network hiccup: some messages were lost"` | developer decision 4 | new `inline constexpr std::string_view` in `game_host.hpp`, next to `k_forfeit_refused_line` |

### Public API sketch

`src/unbound/net/reliable_stream.hpp`:

```cpp
struct ReliableStreamConfig {
    // ... existing fields unchanged, in order ...
    /// \brief The most resends one drainOutgoing call sends.
    /// \detail Resends go oldest first; a due payload past the cap stays due for the next call.
    ///   First sends and the ack never count against it, so a new payload is never held back.
    /// \pre At least 1. At 0 nothing is ever resent, so one lost datagram stalls the stream.
    std::size_t max_resends_per_drain = 64;
};

/// \brief The datagrams to hand to Channel::send this tick: every first send, resends of
///   payloads unacked for resend_interval_ticks (oldest first, at most max_resends_per_drain of
///   them), and the cumulative ack when one is owed.
/// \detail `now_ticks` is the caller's monotonic tick count. A payload's first send records
///   `now_ticks` as its first-send tick (see oldestUnackedFirstSent); resends do not change it.
[[nodiscard]] std::vector<std::vector<std::byte>> drainOutgoing(std::int64_t now_ticks);

/// \brief The tick (as passed to drainOutgoing) the oldest unacked payload first went out.
/// \detail nullopt when the outbox is empty or its oldest payload has not been drained yet.
///   Advances when an ack retires that payload; resends never change it; reset() makes it nullopt.
[[nodiscard]] std::optional<std::int64_t> oldestUnackedFirstSent() const;

/// \brief How many more payloads send would accept now: max_outbox - unackedCount().
[[nodiscard]] std::size_t outboxRoom() const;
```

`src/unbound/server/game_host.hpp`:

```cpp
/// \brief Free reliable-outbox slots a joiner's stream needs before GameHost restates the state a
///   full outbox lost (see GameHost, "Reliable outbox").
inline constexpr std::size_t k_reliable_restate_room = 16;

/// \brief The private line a joiner gets after a restate: some reliable messages to it were
///   refused by its full outbox and are gone.
inline constexpr std::string_view k_network_hiccup_line = "network hiccup: some messages were lost";

/// \brief Restates since construction: ticks on which a joiner's owed messages (see the class doc,
///   "Reliable outbox": state, the hiccup line, or only the line) were queued again, released
///   joiners included.
[[nodiscard]] std::uint64_t reliableRestates() const;
```

The class-doc bullet "Reliable outbox" (`game_host.hpp:317-320`) is replaced by:

```
///   - Reliable outbox: a message a joiner's full reliable outbox refuses is counted
///     (reliableSendsRefused()). Refused state is restated: all agents' loadouts, one
///     k_team_assigned with the joiner's team at restate time (forced when any refused one was;
///     sent once) and the refused k_match_summary messages, in that order, once the joiner's
///     outbox has k_reliable_restate_room free slots, followed by the private line
///     k_network_hiccup_line, which any refusal owes. While a kind is owed, new messages of that
///     kind join it rather than being sent. Each restate (also one that owes only the line)
///     counts in reliableRestates() and prints "[host] peer <peer>: reliable outbox overflowed,
///     owed messages queued again". Other refused messages are lost. A Hello clears what is
///     owed. A k_poll_state the outbox refused does not count as sent, so the next tick() tries
///     it again.
///   - Stuck release: a joiner whose oldest unacked reliable payload went out more than
///     k_client_timeout_ticks host ticks ago is released exactly as a timed-out one (its
///     k_player_left included) and "[host] peer <peer> released: reliable messages unacked for
///     5 s" is printed.
```

`k_client_timeout_ticks`'s `\detail` gains: "The same threshold releases a joiner whose oldest unacked reliable payload is this old (see GameHost, Stuck release)."

### Blast radius

| Header | Target | Dependents (`bazel query 'rdeps(//..., T)' \| wc -l`, at `68dc6bb`) |
|---|---|---|
| `net/reliable_stream.hpp` | `//src/unbound/net:reliable_stream` | 64 |
| `server/game_host.hpp` | `//src/unbound/server:game_host` | 60 |

Neither header is included by the whole tree. The ReliableStream step is its own commit before the GameHost steps.

Measured fallout of the stuck release (probe `probes/overflow-stuck-1/`, `BASE` `68dc6bb`; all 41 test targets that depend on `game_host` run with only the stuck condition added; sanity lines passed: the 41-target count, `reliable_stream_test` and `AFullReliableOutboxIsCounted` green, the probe joiner released on pump 500): 39 targets pass, 2 fail, every failure in a test whose log shows the stuck release.
- `src/unbound/net/net_session_test.cc`: `NetSessionTest.HostAnnouncesAJoinersConnectAndDisconnectToAnotherClient` (`:1507`) and the 16 `AtTakeover_*` / `BeforeTakeover_*` cases of `NetSessionRestartMatrixTest.RestartedClientOwnsExactlyOnePresentRowWithItsOldStats` (`:2135`); the 8 `AfterTimeout_*` cases pass.
- `src/unbound/server/game_host_test.cc`: `GameHostTest.BothDuelJoinersGetBodiesAndTheRoundGoesLive` (`:3973`) and `GameHostTest.DuelLoserRespawnsOnceAndTheRoundDoesNotLoop` (`:4018`).

Each of these keeps a client sending for more than 500 ticks without acking the host's reliable payloads. The fix is the test-side ack, never a weaker release: route that client's received datagrams through its own `ReliableStream::unwrap` and send that stream's `drainOutgoing` output each loop iteration. The duel tests already own `stream_a`/`stream_b` and `HostAnnounces…` owns `observer_stream`; a client with no stream gets one. Two files fail, under the split threshold of six, so the release stays in this plan.

Size: about 8 files (`reliable_stream.hpp/.cpp`, `game_host.hpp/.cpp`, `game_host_test.cc` and `net_session_test.cc` for the fixes above, the new `src/unbound/server/game_host_resync_test.cc` and its `BUILD.bazel` entry, the latter two written by the tester), 2 modules, about 100 production lines, about 60 to 90 coder turns.

### Derived data

| Item | Effect |
|---|---|
| Wire format, game version, snapshot format, kernel hash, maps | None. |
| `docs/status/network.md` line 8 | The orchestrator rewrites the refusal sentence: restate, hiccup line, stuck release, resend cap, `reliableRestates`. |
| MAP | None (no new edge or header). |
| Audit report | Issues #4 (cap part) and #24 are done; the orchestrator notes it where it tracks the audit. |

## Acceptance criteria

1. `drainOutgoing` sends at most `max_resends_per_drain` resends per call, oldest first. It sends every first send and the owed ack regardless.
2. `oldestUnackedFirstSent` and `outboxRoom` behave as their Doxygen states. `reset()` leaves `oldestUnackedFirstSent()` nullopt.
3. A joiner that keeps sending datagrams but never acks is released by the first `tick()` whose liveness check finds its oldest unacked payload more than 500 host ticks old. The release includes `k_player_left` in that tick's `matchEvents()` and the roster update; the release `printf` is in `game_host.cpp` (reviewer reads it; stdout is not tested).
4. A joiner that acks normally is never released by the stuck check while the host keeps its outbox busy, however long that lasts. A silent joiner is released by the silence timeout as before.
5. A Hello (outside `k_hello_repeat_min_ticks`) empties the outbox and so resets the stuck age. It also clears what is owed: no restate and no hiccup line follow it.
6. After refusals and once the outbox has 16 free slots, the joiner receives, after every message queued before the restate:
   - all loadouts when a loadout message was refused;
   - exactly one `k_team_assigned` carrying the joiner's team as the host has it at restate time when a team message was refused, with `forced` true if any refused one was forced;
   - the refused summaries in order;
   - then exactly one `k_network_hiccup_line` chat line.
7. A team assignment that was delivered is never restated. With nothing refused, no restate happens and no hiccup line is sent.
8. `reliableRestates()` counts restates. The "[host] reliable outbox full" line and `refusal_logged` are gone (`grep` finds neither in `src/`).
9. No client, wire or stress-client file changes. `ReliableStreamConfig{20, 2}` still compiles.
10. The five existing tests named in Blast radius pass unchanged in what they assert; only their client loops gained an ack.
11. `tools/run_tests.sh`, `python3 scripts/unused_deps.py --check`, `scripts/dependency-graph.sh --check` and `python3 scripts/check_docs_refs.py --check` pass.

## Test contract

`reliable_stream_test.cc` (stream behaviour, no clock):
- `oldestUnackedFirstSent`:
  - nullopt on a fresh stream, and with payloads queued but not drained;
  - equals the drain tick after the first drain;
  - unchanged by later drains that resend;
  - advances to the next payload's first-send tick when an ack retires the front;
  - nullopt once every payload is acked, and after `reset()`.
- `outboxRoom`: `max_outbox` on a fresh stream, falls by one per accepted send, is 0 when `send` refuses, and rises when an ack retires payloads.
- Resend cap (small cap, e.g. `max_resends_per_drain = 3`, `resend_interval_ticks = 1`):
  - with 10 payloads due for resend, one drain returns 3 resends, the 3 oldest seqs;
  - the next drain returns the next due ones;
  - payloads queued after the first drain all go out on the next drain alongside the capped resends;
  - the ack is present whenever one is owed.
- Precondition: `max_resends_per_drain = 0` is undefined behaviour by contract (`\pre`); not tested.
- Delivery under loss with the default cap still delivers every payload exactly once, in order (the existing loss tests keep passing unchanged).

`game_host_resync_test.cc` (new; BUILD deps as `game_host_test`'s, trimmed to what it uses). The test client owns a `ReliableStream` and acks only when the test drains it. It fills the host outbox with `postLocalChat` (more than 1024 lines) while withholding acks, in a mode with two teams where team moves are tested. Acks are withheld for less than 500 ticks in every case except the stuck-release ones.
- **Team, forced:** while full, `forceTeam(joiner, other_team)` is refused. After acks resume, the client receives exactly one `k_team_assigned{other_team, forced = true}`, after the last chat line queued before it, then exactly one `k_network_hiccup_line`. `reliableRestates()` is 1.
- **Team, unforced:** the same with the client's `k_auto_team` request. The restated message has `forced = false`.
- **Team folding:** a refused forced move, then an unforced auto-team, gives one `k_team_assigned` with the auto team and `forced = true`.
- **Team changed silently after the refusal:** while full, `forceTeam(joiner, B)` is refused; then the client's `k_join_team` for team A is accepted (`teamOf` reads A; no `k_team_assigned` is sent for it). After acks resume, the one restated `k_team_assigned` carries A with `forced = true`, never B.
- **Delivered team not restated:** a team assignment sent while the outbox has room, followed by an overflow of chat only, yields the hiccup line and no second `k_team_assigned`.
- **Loadouts:** a loadout message refused (e.g. `changeMap` while full, or a loadout change while full) is followed after resumption by a `k_agent_loadouts` set holding every agent of the server state.
- **Loadout changes held back while owed:** after a refused loadout message, a further loadout change made while the outbox still lacks restate room reaches the client only inside the restated full set (no `k_agent_loadouts` arrives between the last pre-overflow message and the restate). A loadout change after the restate goes out on its own again.
- **Summary:** a match ended while full (any way the existing tests produce a `k_match_summary`) is restated once after resumption.
- **Summaries in order:** in a round-based ladder (the setup of `GameHostSmokeTest.ADuelMapEndsAfterTwoSetsWithAForfeitBetween`, `game_host_test.cc:5676`, or the same with `match_limit = 1`), the map-deciding tick carries a `k_match` summary then a `k_map` summary. With the joiner's outbox filled just before that tick, after resumption the client receives both, `k_match` first, each once.
- **No refusal, no restate:** a normally acking client under ordinary traffic never receives `k_network_hiccup_line`, and `reliableRestates()` stays 0.
- **Stuck release:**
  - a client that sends inputs every tick but never acks is still connected after 500 ticks since its first unacked payload went out, and released within a few ticks after;
  - its agent is gone, `joinerCount()` dropped, and the release tick's own `matchEvents()` carry its `k_player_left` (the liveness loop's events join that same tick's batch).
- **No false release:** a client that acks every tick while the host posts chat every tick for 1000+ ticks stays connected.
- **Hello resets the age:** a non-acking client that re-Hellos every 100 ticks (past `k_hello_repeat_min_ticks`) for 1000 ticks is not released by the stuck check.
- **Hello clears what is owed:** after refusals (a refused `forceTeam` among them), the client re-Hellos and then acks normally. It receives no `k_network_hiccup_line` and no forced `k_team_assigned` from a restate, and `reliableRestates()` stays 0.
- **Smoke, through the app's entry points:** one test runs the full sequence over `LoopbackLink` with `poll()`/`tick()` only. A spawned joiner acks, withholds acks for 200 ticks while the host overflows, and resumes. It is not released, it receives the restate and the hiccup line, and afterwards new reliable messages (a fresh chat line) arrive and are delivered normally (assert on delivery; the joiner's stream is private).

Must not be tested: the values 64 and 16, the exact stdout text, the exact tick of release beyond "not before 500, within a few ticks after", and internal `Joiner` fields.

## Playtest steps

None. The overflow needs a stalled or abusive client, which a playtest cannot produce on purpose. The tests and the existing stress harness runs cover it.

## Sequencing

1. **ReliableStream:** `first_sent_tick`, the cap, `oldestUnackedFirstSent`, `outboxRoom`, Doxygen. Run `bazel test //src/unbound/net/...`, commit.
2. **Stuck release** in the liveness loop, its class-doc bullet and the `k_client_timeout_ticks` doc. Give the five tests named in Blast radius an acking client stream (the loop change described there, nothing else in those tests). Run `bazel test //src/unbound/net:net_session_test //src/unbound/server:game_host_test`, then `tools/run_tests.sh`; commit.
3. **Owed state and restate:** `Joiner` fields, `sendTeamAssigned`, `joinerTeam`, the `queueAllLoadouts` result, the loadout-change and summary sites, `onHello`, `restateLostState`, `reliableRestates`, the two constants, the "Reliable outbox" class-doc bullet. Remove `refusal_logged` and the old log line. Run `tools/run_tests.sh` and the gates, commit.

Runs in parallel with plans that do not edit `game_host.cpp`, `game_host.hpp`, `reliable_stream.*`, `game_host_test.cc` or `net_session_test.cc`. It conflicts with any plan from audit candidate A (adaptive resend) on `reliable_stream.cpp`'s `drainOutgoing`; whichever lands second merges.

## Open questions

None. The map-change pair is deferred (Out of scope).

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Premises carry a probe result: the stuck release's test fallout and release tick (`probes/overflow-stuck-1/`, `BASE` `68dc6bb`, sanity lines passed); derived data is listed.
- [x] Playtest and issue IDs are free or exist: none used; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (no sim change).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
