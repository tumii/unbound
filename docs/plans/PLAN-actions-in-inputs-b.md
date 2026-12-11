# PLAN-actions-in-inputs-b: the joined and stress clients carry their unacked actions in every `k_inputs`, start at the Welcome's seq floor and send a shorter controls batch

Status: ready
Pair: normal (the host half and its dedupe land in part a; this part is a client-side switch plus two small leaves, every decision written down)
Backlog source: docs/reports/2026-12-11-netcode-feels-local.md §3 S3 ("Actions ride the input datagram: yes"; unacked actions ride the input datagram, the server dedupes by seq, `actions_received` is the ack) and §4 S3; docs/reports/2026-12-10-netcode-16v16-audit.md finding #3 ("later piggyback unacked actions in `k_inputs`") and finding #40 ("upstream input is 130-155 B x 100/s per client (8-deep controls batch) ... send entries after the newest applied tick"), whose client half this part takes (the codec half is part a).
Concept sources: guidance/unbound - netcode.csv row `(user),local filter gets updated continuously with local input and as often as possible by server data`. No deviation or under-playtest file touches it.
Depends on: `PLAN-actions-in-inputs-a.md` merged first (`encodeInputs(controls, actions, map_generation)`, the host's dedupe and watermark ack, `decodeWelcomeActionSeqFloor`); `PLAN-timing-visibility-b` (`RoundTripNs`, `leadMarginTicks`, the session's and stress client's `std::optional<RoundTripNs>` round trip). Series order: timing-visibility-a, timing-visibility-b, wire-snapshot-a, wire-transport-a, -b, -c, -d, wire-snapshot-b, actions-in-inputs-a, this part, actions-in-inputs-c, `PLAN-wire-renumber.md`, `PLAN-lead-shedding.md`; part c has no code dependency on this part and lands after it by that order.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

After part a the host takes actions from `k_inputs` exactly once, but every client still sends them on the ordered reliable stream, where one lost chat line, team pick or ballot holds back every later shot, and every action is a payload of about 110 bytes on the stream (107 plus its bundle entry), resent up to 12 times. This part makes the joined client and the stress client put every action they have not seen acknowledged into each `k_inputs` they send anyway, until a snapshot's `actions_received` or a verdict covers it or the late window closes, and stop sending `k_actions`. A shot then reaches the server on the next input datagram that gets through, independent of everything else on the reliable stream. Both clients also start their seqs at the floor each adopted Welcome names, and carry only the controls that can still reach the host before their tick, so the input datagram gets smaller rather than larger on a clean link.

## Scope

- In:
  - `kinematics/late_window` (new header-only leaf): `actionPastLateWindow`, the one predicate for "this action can no longer be accepted"; `GameServer::queueActions` and `GameClient::applySnapshot`'s log expiry use it (no behaviour change).
  - `client/input_uplink` (new leaf): `ActionOutbox`, the unacked-action list both clients keep, and `inputRedundancyTicks`, how many recent controls each `k_inputs` carries.
  - `session/client_session.cpp`: predicted actions go to the outbox, never to `reliable`; applied snapshots and verdicts acknowledge; applied snapshots expire; a reconnect or map-change Welcome clears it; every `k_inputs` carries `outbox.held()`, `joiner_link.map_generation` and the last `inputRedundancyTicks` controls; every adopted Welcome raises `next_action_seq` to its floor.
  - `tests/stress/stress_client.hpp/.cpp`: the same.
- Out (non-goals and follow-ups):
  - Removing `MessageType::k_actions` or the host's `k_actions` case: `PLAN-wire-renumber.md`.
  - Re-tuning `k_joined_client_early_resend_offsets` (`src/unbound/session/joiner_link.hpp:90-91`) now that actions left the stream: it stays as is for spawn requests, chat, team picks and ballots.
  - Local play with simulated ping (`src/unbound/session/local_session.cpp:600-616`): it keeps `k_actions` over its loss-free `LoopbackLink`.
  - A second copy of each action on the reliable stream: actions ride only the input datagram (feels-local report §3 S3); see Design "Why the reliable copy goes".
  - Faster acks than the snapshot cadence, selective acks, the lead or late window themselves.

## Current state

- Joined client (`src/unbound/session/client_session.cpp`): `next_action_seq` starts at 1 per session thread (`:207`) and is carried into every rebuilt `GameClient` (`:307`, `:362`, `:712`, `:724`); the handshake builds the client from the first Welcome (`:356-362`), the `k_welcome` case rebuilds it at every adopted Welcome after `if (client) next_action_seq = client->nextActionSeq();` (`:712`, `client.emplace` at `:723-724`); `ReliableStream reliable{joinedClientReliableConfig()}` (`:484`), its comment (`:479-483`) says a lost authored action "still lands inside the late window" through it; `k_input_redundancy = 8` and `input_history` (`:500-501`), one entry per predicted step (`:1316`), trimmed to 8 (`:1321`); `apply_authoritative` calls `client->applySnapshot(snapshot, full, received.actions_received, received.complete)`; verdicts `client->applyVerdicts(decodeActionVerdicts(datagram))`; each predicted step's actions are `reliable.send(encodeActions(predicted.actions))` (`:1324`); `link.send(encodeInputs(input_history))` then `reliable.drainOutgoing` (`:1329-1334`). The map generation of the held Welcome is `joiner_link.map_generation` (`src/unbound/session/joiner_link.hpp:26`).
- Stress client (`tests/stress/stress_client.cpp`): `m_reliable.send(encodeActions(predicted.actions))` (`:178-180`), `sendUp(encodeInputs(...m_input_history...))` (`:187-188`), `applySnapshot(..., received.actions_received, ...)` (`:292-295`), the Welcome adoption (`:366-441`, rebuild with `adoption->keepsWorld()`), verdicts (`:509-510`); `m_reliable` "carries the authored actions" (`stress_client.hpp:156-157`), `m_next_action_seq` (`:167`), `m_input_history` (`:187`).
- The late-window rule appears twice: `GameServer::queueActions` refuses `k_too_late` when `tick_ns <= world_ns - k_action_late_window_ticks * k_physics_tick_ns` (`src/unbound/server/game_server.cpp:861-873`); `GameClient::applySnapshot` drops a verdict-less logged action once `toNanos(tick) + k_action_late_window_ticks * k_physics_tick_ns <= snapshot_ns` (`src/unbound/client/game_client.cpp:572-575`). `k_action_late_window_ticks = 20` (`unbound/state/controls.hpp:277`).
- `GameServer::queueControls` drops a control whose tag is at/before the world tick (`game_server.cpp:834-838`): a copy that arrives after its tick was produced is useless.
- `k_every_action_received` (`unbound/state/controls.hpp:265`) marks a snapshot that does not concern an author (no agent id).
- After timing-visibility-b: the stamp is `⌈srtt / tick⌉ + leadMarginTicks` with `leadMarginTicks = clamp(⌈2·rttvar / tick⌉, 2, 6)` (`k_min_lead_margin_ticks`, `k_max_lead_margin_ticks`), so the newest control reaches the host with `stamp − round trip ∈ [margin, margin + 1)` ticks of slack while the actual lead equals the stamp (`PLAN-timing-visibility-b.md`, Design).
- After part a: `encodeInputs(controls, actions, map_generation)` carries the longest prefix of whole tick runs that fits, at least the first; the host dedupes by its per-joiner watermark, reports it as `actions_received`, and names `watermark + 1` in every Welcome (`decodeWelcomeActionSeqFloor`).

## Design

Modules: `kinematics` (new header-only `:late_window`), `server` (`game_server.cpp`, `BUILD.bazel`: one-line adoption), `client` (new `:input_uplink`, `game_client.cpp`, `BUILD.bazel`), `session` (`client_session.cpp`, `BUILD.bazel`), `tests/stress`. New edges: `//src/unbound/server:game_server -> //unbound/kinematics:late_window`, `//src/unbound/client:game_client -> //unbound/kinematics:late_window`, `//src/unbound/client:input_uplink -> //unbound/kinematics:late_window, //src/unbound/client:input_lead, //unbound/state:controls, //unbound/common:units`, `//src/unbound/session:client_session -> //src/unbound/client:input_uplink`, `//tests/stress:stress_client -> //src/unbound/client:input_uplink` (`server -> kinematics`, `client -> kinematics`, `session -> client` are allowed, `scripts/dependency_rules.txt:852` and the existing `client` and `session` deps). `:late_window` deps: `:tuning`, `//unbound/state:controls`, `//unbound/common:units`. No thread change: the outbox lives on the session's network thread like `reliable`.

### One late-window predicate

`actionPastLateWindow(action_tick, world_tick)` is true exactly when `toNanos(action_tick) <= toNanos(world_tick) - k_action_late_window_ticks * k_physics_tick_ns` (the server's form, overflow-free for any action tick because the world tick is non-negative and small). `GameServer::queueActions` replaces its `tick_ns <= oldest_ns` test with it (`oldest_ns` stays for the per-tick tally erase); `GameClient::applySnapshot`'s log expiry uses it with the snapshot tick; the outbox expires with it. So the client stops carrying an action at exactly the snapshot tick from which the server can no longer accept it: a server at world tick W ≥ S (it produced S before sending it) refuses every action the outbox drops at S.

### The outbox

- `add(actions)` after every predicted step, with the step's actions (already seq-ordered, one tick).
- `acknowledge(s)` drops every held action with seq ≤ s. Called with `received.actions_received` of every snapshot `apply_authoritative` applies, and with the highest seq of every `k_action_verdicts` batch (a verdict means the host took the run, so its watermark is at least that seq). `k_every_action_received` drops everything, consistent with `applySnapshot`, which then treats every logged action as received.
- `expire(S)` with the applied snapshot's tick drops every held action past the late window.
- `clear()` at an adopted Welcome that is a reconnect or a map change (`was_reconnect || was_map_change`; the stress client `!adoption->keepsWorld()`). A same-session Welcome (respawn, refusal) keeps the outbox: those actions are still in the host's window and the host judges them, as the reliable stream did.
- Capacity `k_action_outbox_capacity` = 256 held actions; `add` past it drops the oldest. Expiry bounds the list long before that: actions live at most until S ≥ T + 20 ticks, about RTT + 20 ticks of prediction (42 ticks at 200 ms); 16 actions in every one of them (the per-tick cap, `k_max_authored_actions_per_tick`) would be 672, while no input path produces more than a handful per tick. The cap only bounds a host that sends no snapshot for seconds while the client keeps predicting (the client declares the link lost after 3 s).
- `held()` is oldest first. Because acknowledge and expire drop a prefix in practice (seqs and ticks both increase), and `encodeInputs` cuts at whole runs and keeps the first, every datagram carries every lower seq the host can still take: part a's invariant.

### The seq floor

Each client raises its next seq to the floor of every Welcome it adopts, before it builds its `GameClient` from that Welcome: the session sets `next_action_seq = std::max(next_action_seq, decodeWelcomeActionSeqFloor(datagram))` in the handshake (before `client.emplace`, `:361`) and in the `k_welcome` case (after `:712`, before `:723`); the stress client the same with `m_next_action_seq` at its adoption. A session that starts on the address and port of a joiner the host still holds thus starts above that joiner's watermark at its first Welcome (part a, Design "Watermark lifetime and the Welcome seq floor"); within one session the floor never exceeds the next seq (the watermark holds only seqs the session sent), so the max is a no-op there, and a later Welcome repairs the one case where a stale copy pushed the watermark above the session's seqs. Seqs stay small: `actions_received + 1` keeps 1-3 bytes in the part header, and a carried action's absolute seq 1-3 bytes.

### Controls redundancy

A control's copy in a datagram sent j ticks after its first copy reaches the host about j ticks later. The newest control arrives with `stamp − round trip ∈ [margin, margin + 1)` ticks of slack (timing-visibility-b), so a copy with j > margin + 1 arrives after its tick was produced and `queueControls` drops it. `inputRedundancyTicks(round_trip) = leadMarginTicks(*round_trip) + 2` keeps every copy that can arrive in time plus one tick for the half-tick rounding; before the first round-trip sample it is today's 8. With the margin in [2, 6] the result lies in [4, 8]: 4 on a clean link (rttvar ≤ 10 ms), 8 on a link whose round trip swings by about ±30 ms. Both clients keep one control per predicted tick, so the session trims `input_history` to `inputRedundancyTicks(<its round trip>)` entries instead of `k_input_redundancy` (the constant goes), and the stress client its `m_input_history` likewise.

While the actual lead exceeds the stamp (it only ratchets up until `PLAN-lead-shedding`), copies with j up to margin + 1 + that excess would still have arrived in time; dropping them costs one coasted tick only for a control lost in all its carried copies (at 5 % independent loss, 0.05^4 ≈ 6·10^-6 per control on a clean link). A coasted tick is a one-tick input difference that the correction smoothing absorbs; actions (fire edges, jumps) ride the outbox and are unaffected.

Per datagram on a clean link this removes 4 entries of about 10-13 bytes each while moving and turning (1 flag byte, 2-4 view bytes, 6-9 aim bytes): about 40-50 of today's 130-155 bytes.

### Why the reliable copy goes

Each `k_inputs` already leaves every loop (about every tick), so carrying an action in it until acknowledged gives a copy per tick at no datagram cost, strictly more copies inside the late window than the reliable early schedule (`1, 2, 3, 5, 8, 12, 16, 19-23` ticks). A loss burst that the schedule survived is survived here too; a lost chat line delays nothing. A reliable copy on top would only add the stream's copies back and could never arrive first. Actions ride only the input datagram (feels-local report §3 S3).

### Traffic (estimates)

Per `k_actions` copy on the reliable stream (wire-transport-a's `k_reliable` bundles): 1 type + 1 count + 105 action = 107 payload bytes plus its bundle entry (seq varint 1-2 bytes, length varint 2 bytes) ≈ 110 bytes; the copies of one drain share one bundle datagram, which adds about 8 header bytes (type, u32 epoch, ack and count varints) + 8 transport trailer (`fragment.hpp:19`) + 28 UDP/IP ≈ 44 bytes. A chaingun's copies fall into nearly every tick's drain, so they cost about one bundle datagram per tick. In `k_inputs`: about 35-45 bytes per fire, inside the datagram that goes anyway. A copy rides every tick from the first send until an applied snapshot covers it: about RTT + 0-50 ms (the next cadence snapshot) + one tick.

| Chaingun L (25 shots/s, `weapons.hpp:211-222`) | copies per shot | upload for actions | extra datagrams/s |
|---|---|---|---|
| `k_actions` on the stream, 100 ms | 6-7 (ages 0,1,2,3,5,8,(12)) | ≈ 22 KB/s | ≈ 100 |
| this part, 100 ms | ≈ 14 | ≈ 14 KB/s | 0 |
| `k_actions` on the stream, 200 ms | 9-10 (ages up to 19) | ≈ 31 KB/s | ≈ 100 |
| this part, 200 ms | ≈ 24 | ≈ 24 KB/s | 0 |

A disc (one shot a second): on the stream about 6-10 copies per shot, each in a bundle of its own (≈ 154 bytes each, ≈ 0.9-1.5 KB), here 14-24 copies of ≈ 40 bytes (≈ 0.6-1 KB) and no datagram. Every `k_inputs` grows by the held actions (≈ 6 fires ≈ 240 bytes at 200 ms with a chaingun L) and shrinks by the trimmed controls (≈ 40-50 bytes on a clean link): within one datagram.

### Numbers

| Constant | Value | Source |
|---|---|---|
| `k_action_outbox_capacity` | 256 | engineering bound, above any realistic held list (see above) |
| `k_max_input_redundancy_ticks` | 8 | today's `k_input_redundancy` (`client_session.cpp:500`); equals `k_max_lead_margin_ticks` + 2 |
| redundancy | `leadMarginTicks + 2`, in [4, 8] | Design "Controls redundancy"; margin range from timing-visibility-b |
| late window | `k_action_late_window_ticks` (20) | `unbound/state/controls.hpp:277` |

### Public API sketch

`unbound/kinematics/late_window.hpp` (new, header-only, target `//unbound/kinematics:late_window`):

```cpp
/// \brief Whether an authored action tagged `action_tick` can no longer be accepted by a server
///   whose newest produced tick is `world_tick`: `toNanos(action_tick) <= toNanos(world_tick) -
///   k_action_late_window_ticks * k_physics_tick_ns`. The one rule behind the server's
///   k_too_late range check (GameServer::queueActions), the client's action-log expiry
///   (GameClient::applySnapshot) and ActionOutbox::expire. Pure.
/// \pre `0 <= toNanos(world_tick) <= 2^62`. Any action tick is allowed (no overflow).
/// \detail Lateness exactly k_action_late_window_ticks (action at world - 20 ticks) gives true;
///   one tick less late (world - 19 ticks) gives false; any action after world_tick gives false.
[[nodiscard]] constexpr bool actionPastLateWindow(TickPoint action_tick, TickPoint world_tick);
```

`src/unbound/client/input_uplink.hpp` (new, target `//src/unbound/client:input_uplink`):

```cpp
/// \brief How many recent controls a k_inputs datagram carries before the first round-trip
///   sample, and at most.
inline constexpr std::int64_t k_max_input_redundancy_ticks = 8;
static_assert(k_max_lead_margin_ticks + 2 <= k_max_input_redundancy_ticks);

/// \brief How many of the newest stamped controls (one per predicted tick) each k_inputs
///   datagram carries: k_max_input_redundancy_ticks while `round_trip` is empty, otherwise
///   leadMarginTicks(*round_trip) + 2. A copy sent more than margin + 1 ticks after the first
///   arrives after the host produced its tick. Pure.
/// \pre As leadMarginTicks for a present `round_trip`.
/// \detail The result lies in [k_min_lead_margin_ticks + 2, k_max_lead_margin_ticks + 2] = [4, 8]
///   for a present round trip and is non-decreasing in rttvar: rttvar 0 gives 4; 10 ms gives 4;
///   10 ms + 1 ns gives 5; 25 ms + 1 ns gives 8.
[[nodiscard]] std::int64_t inputRedundancyTicks(std::optional<RoundTripNs> round_trip);

/// \brief The most actions an ActionOutbox holds; add() drops the oldest beyond it.
inline constexpr std::size_t k_action_outbox_capacity = 256;

/// \brief A networked client's authored actions the server has not acknowledged, in seq order:
///   what every k_inputs datagram carries (encodeInputs) until a snapshot's actions_received or a
///   verdict covers it, or the late window closes. Shared by the joined client and the stress
///   client. Not thread-safe; one owner.
class ActionOutbox {
   public:
    /// \brief Appends `actions` (one predicted tick's, as GameClient::predict returns them).
    /// \pre Every seq is above every held seq and every tick at/after every held tick (true for
    ///   the actions of successive GameClient::predict calls).
    /// \detail An empty span changes nothing. When the count would exceed
    ///   k_action_outbox_capacity, the oldest held actions are dropped until it does not.
    void add(std::span<AgentAction const> actions);

    /// \brief Drops every held action whose seq is at/below `seq` (k_every_action_received drops
    ///   all). The server took them (a snapshot's actions_received, or the highest seq of a
    ///   verdict batch).
    void acknowledge(std::uint64_t seq);

    /// \brief Drops every held action for which actionPastLateWindow(action.tick,
    ///   `snapshot_tick`) holds: a server that produced `snapshot_tick` can no longer accept it.
    /// \pre `0 <= toNanos(snapshot_tick) <= 2^62`.
    void expire(TickPoint snapshot_tick);

    /// \brief Drops everything (a reconnect or a map change: the actions belong to a world the
    ///   server no longer holds for this client).
    void clear();

    /// \brief The held actions, oldest (lowest seq) first.
    [[nodiscard]] std::span<AgentAction const> held() const;
};
```

No other public declaration changes. `GameServer::queueActions`'s and `GameClient::applySnapshot`'s Doxygen keep their wording (the rule is unchanged).

### Session wiring (`client_session.cpp`; the stress client mirrors it)

0. At every adopted Welcome, before the client is built from it: `next_action_seq = std::max(next_action_seq, decodeWelcomeActionSeqFloor(datagram));` (the handshake before `:361`; the `k_welcome` case after `:712`).
1. `ActionOutbox outbox;` beside `reliable`; the comment at `:479-483` no longer claims actions ride the stream (it names spawn requests, chat, team picks and ballots).
2. In the predict loop, `outbox.add(predicted.actions)` replaces `reliable.send(encodeActions(predicted.actions))` (`:1322-1324`), and `input_history` is trimmed to `inputRedundancyTicks(<the session's round trip>)` (`:1321`); `k_input_redundancy` and its comment (`:495-500`) go, the new comment says what the depth covers.
3. `link.send(encodeInputs(controls, outbox.held(), joiner_link.map_generation))` replaces `:1329-1332`.
4. In `apply_authoritative`, after `client->applySnapshot(...)`: `outbox.acknowledge(received.actions_received); outbox.expire(snapshot.tick);`.
5. In the `k_action_verdicts` case: acknowledge the highest seq of the decoded verdicts (before or after `applyVerdicts`, independent).
6. In the Welcome handler, `if (was_reconnect || was_map_change) outbox.clear();` beside `agent_loadouts.clear()` (`:713`).
7. Stress client: `ActionOutbox m_outbox;` (its `m_reliable` comment updated), steps 0 and 2-6 at `stress_client.cpp:178-188`, `:292-295`, `:509-510`, its Welcome adoption (`:366-441`; clear when `!adoption->keepsWorld()`), with `m_joiner_link.map_generation`, `m_round_trip` and `m_next_action_seq`.

### Blast radius

`bazel query 'rdeps(//..., <target>)' | wc -l` on main: `//src/unbound/server:game_server` 120 and `//src/unbound/client:game_client` 38 (both change only in a `.cpp` and a BUILD dep, so only their own objects and links rebuild), `//src/unbound/session:client_session` 9, `//tests/stress:stress_client` 3; `:late_window` and `:input_uplink` are new leaves. No widely included header changes. Size: 13 files (`late_window.hpp` and `kinematics/BUILD.bazel`; `game_server.cpp`, `server/BUILD.bazel`; `game_client.cpp`, `input_uplink.hpp/.cpp`, `client/BUILD.bazel`; `client_session.cpp`, `session/BUILD.bazel`; `stress_client.hpp/.cpp`, `tests/stress/BUILD.bazel`), 5 packages, of which kinematics and server get a header-only leaf and a one-line adoption (step 1, green alone); about 70 coder turns. The size is accepted above the three-module guide: step 1 (`kinematics:late_window` and its two one-line adoptions in `game_server.cpp` and `game_client.cpp`) is a mechanical commit that is green alone and changes no behaviour, so the plan's real work (steps 2-4) lies in `client`, `session` and `tests/stress`, at about 70 turns.

### Derived data

- Kernel identity hashes: unchanged (`queueActions` keeps its exact comparison; `stepWorld` untouched).
- Snapshot format, replay layout, net message layout: unchanged by this part (part a changed `k_inputs` and the Welcome; the clients now use them).
- `docs/status/network.md` line 8 ("each `k_inputs` datagram carries the client's last few stamped controls") and the joined client's stream description: the orchestrator's, at merge.

## Acceptance criteria

1. `unbound/kinematics/late_window.hpp` declares `actionPastLateWindow` as sketched; `game_server.cpp`'s `k_too_late` range check and `game_client.cpp`'s action-log expiry call it and no longer spell the comparison; `kernel_identity_test` passes unchanged.
2. `src/unbound/client/input_uplink.hpp` declares `k_max_input_redundancy_ticks`, `inputRedundancyTicks`, `k_action_outbox_capacity` and `ActionOutbox` with the Doxygen above.
3. Neither `client_session.cpp` nor `stress_client.cpp` calls `encodeActions`; both pass the outbox's held actions and their link's map generation to every `encodeInputs`, and trim their control history with `inputRedundancyTicks`; `k_input_redundancy` no longer exists.
4. Both clients raise their next action seq to `decodeWelcomeActionSeqFloor` of every Welcome they adopt, before building the client from it; neither assigns its next seq anywhere else except from `nextActionSeq()` of the client it replaces.
5. Both clients acknowledge with every applied snapshot's `actions_received` and every verdict batch's highest seq, expire with every applied snapshot's tick, and clear on a reconnect or map-change Welcome only.
6. `client_session.cpp`'s comment on `reliable` names no authored actions.
7. `tools/run_tests.sh` (including `//:smoke` and the stress test), `scripts/dependency-graph.sh --check`, `python3 scripts/unused_deps.py --check` and `python3 scripts/check_docs_refs.py --check` pass.

## Test contract

`actionPastLateWindow`: world W (whole ticks, W ≥ 20 ticks): action at W − 20 ticks true; at W − 19 ticks false; at W − 21 ticks true; at W false; at W + 5 ticks false; action tick at `INT64_MIN` and `INT64_MAX` ns (no overflow): true and false; world 0 with action at −20 ticks true and at −19 ticks false; an action 1 ns after W − 20 ticks false.

`inputRedundancyTicks`: nullopt → `k_max_input_redundancy_ticks`; rttvar 0, 10 ms → 4; 10 ms + 1 ns → 5; 25 ms + 1 ns and 1e18 → 8; for a present round trip always `leadMarginTicks + 2`, within [4, 8], non-decreasing over a sweep of rttvar; srtt has no effect.

`ActionOutbox`:
- `add` then `held`: order kept across several adds; an empty add changes nothing.
- `acknowledge`: below every seq drops nothing; equal to a middle seq drops it and all lower; `k_every_action_received` empties; acknowledging an older (lower) value after a higher one drops nothing more.
- `expire`: with the predicate's boundary (the action at S − 20 ticks dropped, at S − 19 kept), only matching actions go; mixed ticks drop exactly the past ones.
- `clear` empties; `add` after `clear` accepts any seq above the cleared ones.
- Capacity: adding past `k_action_outbox_capacity` keeps the newest `k_action_outbox_capacity`, oldest dropped.
- Not tested: the capacity's value as such.

Smoke (through the entry points the session uses; `LoopbackLink` with seeded loss, a `GameHost` and a `GameClient` driven like `client_session.cpp`: predict, `outbox.add`, the control history trimmed to `inputRedundancyTicks`, `encodeInputs(controls, outbox.held(), generation)`, snapshot intake, `applySnapshot`, `acknowledge`/`expire`, verdicts, the floor at each adopted Welcome):
- At 20 % loss both ways and a 10-tick one-way delay, 300 ticks of a held chaingun plus a jump every 50 ticks, with a 4-control history: every predicted action is applied exactly once on the host (rounds spawned once, each jump once), no `k_rejected` verdict, and the outbox is empty within 100 ticks after the input stops (the expiry alone empties it once a snapshot of tick T + 20 arrives: about lead + 20 + one-way delay + one cadence ≈ 60 ticks here, plus lost snapshots).
- A chat line sent one tick before a fire, the bundle carrying it dropped by the link, does not delay the fire: the fire applies at its own tick (no verdict).
- A reconnect (the link silent, then a re-Hello and a new Welcome) clears the outbox; the host applies no action of the old connection after the Welcome.
- A second session on the same peer while the first's joiner is still held (a new `GameClient` and outbox whose next seq starts at 1 and is raised to the floor of the Welcome answering its Hello with another nonce, after the first applied actions): its actions are applied; the same session without the floor (seqs from 1) gets none applied until its seqs pass the first's.
- The stress test (`tests/stress`) keeps passing; with this part its client sends no `k_actions` (assert on the client's sent message types if the harness exposes them; otherwise covered by acceptance 3).
- Not tested: traffic numbers, the session thread itself.

## Playtest steps

Fold into P-NET-56 and supersede P-NET-27 (its "single clicks lost, shots from a wrong direction, snaps back after a turn" checks are covered here). Replace P-NET-56's "Loss bursts" sub-step with:

- Loss bursts and stalled reliable messages (folds P-NET-27; machine B joined to A over a link, on B `sudo tc qdisc add dev <iface> root netem delay 50ms loss 10% 25%`, `sudo tc qdisc del dev <iface> root` afterwards; on B, 2 minutes as each suit: chaingun bursts, single disc clicks, a grapple cast, a grenade throw, jumps, dashes, sharp turns while jetting and strafing, and a chat line every 10 s sent while firing). Correct: every shot leaves the muzzle at the press and its round flies its whole path, the shots fired right after a chat line included; each click fires one round on B and one on A; on A, B's rounds leave from where B aimed; jumps and dashes act at the press; B's view and position stay put after turns and jets; each chat line arrives on A once. Wrong: own rounds vanish mid-flight several times a minute (refused as too late), most often right after a chat line; a click that never fires on A; B snaps back after a turn or a jet; the HUD ping climbs and stays high while firing (the uplink floods). Over-corrected: one click shows two rounds or two fire sounds on A; chat lines or team switches from B appear twice on A; an action lands visibly late on A with `loss 0%`.

P-NET-27 is deleted when this lands.

## Sequencing

1. `kinematics:late_window` (header, BUILD target); `game_server.cpp` and `game_client.cpp` call it, BUILD deps added. Green on its own (no behaviour change).
2. `client:input_uplink` (header, `.cpp`, BUILD target).
3. `client_session.cpp` wiring (Design, "Session wiring" 0-6) and its BUILD dep.
4. Stress client wiring (7) and its BUILD dep.

Steps 1-2 can run beside any plan not touching those BUILD files; 3-4 touch `client_session.cpp` and the stress client, which lead-shedding and timing-visibility also touch: one at a time.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises carry a probe result: none; the traffic table is an estimate no rule depends on.
- [x] Playtest steps hold only what a human must see, in absolute terms, and name the steps they supersede.
- [x] Playtest and issue IDs are free or exist; scene shot times are 10 ms multiples; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in with `bazel query` counts.
- [x] Simulation invariants in GUIDELINES.md hold (pure `stepWorld`, fixed-point state, affine time).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
