# PLAN-net-adaptive-resend-c: the joined client resends on a late-window schedule, then on its measured round trip

Status: ready
Pair: high
Backlog source: docs/reports/2026-12-10-netcode-16v16-audit.md (findings #3, #4, #23, plan A step 1) plus the netcode feels-local work; analysis items #3 and "#3 (own actions)", #23 part (a), and the missed items "stress client identical config" and "stale comment about map changes". The developer's standing rule: "local feel must be ping independent: shots fired fire exactly when and where I press them; late external forces are fine and may be blended toward the truth. Anything fixable losslessly is auto-go. Resends must adapt to the RTT (more latency only for lost packets, no flooding)."
Concept sources: guidance/unbound - netcode.csv row `(user),local filter gets updated continuously with local input and as often as possible by server data`. No deviation file touches it.
Depends on: `PLAN-net-adaptive-resend-a.md` merged first (`ReliableStreamConfig::early_resend_offsets`, the timeout fields, `addRttSample`, uncapped early copies, the four `drainOutgoing` rules). Independent of part b.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

The joined client resends every unacked reliable payload every 10 ms until the ack returns: about RTT / 10 + 2 copies of every action (12 at 100 ms, 22 at 200 ms), and thousands of datagrams per second at a host that stopped answering. A plain round-trip timeout would break the feels-local promise: a lost action copy resent after RTT + margin lands past the 20-tick late window at 200 ms and the predicted shot vanishes. This part gives every client payload a fixed early schedule, then falls back to a ping-fed timeout with backoff. The schedule keeps today's acceptance boundary for every effective lead margin from 1 to 4 ticks: any loss burst accepted late today is still accepted late. A ride-along rule in `ReliableStream`, under today's per-drain cap of 64 on the client, keeps it for actions queued behind older ones that have used their schedule, so a long blackout while firing loses no more shots than today (Design, "What the schedule keeps", states the bound). It also stops the client resending stale sequence numbers into a host stream that is about to restart, and gives the stress client the identical stream so its measurements describe the real client.

## Scope

- In:
  - `ReliableStreamConfig::ride_along_expired` (default false) and its rule in `ReliableStream::drainOutgoing` (`net/reliable_stream`), on top of part a.
  - `k_joined_client_early_resend_offsets = {1, 2, 3, 5, 8, 12, 16, 19, 20, 21, 22, 23}` with two `static_assert`s (the last equals `k_action_late_window_ticks + k_lead_margin_ticks + 1`; the tail from `k_action_late_window_ticks - 1` to the last is contiguous), and `joinedClientReliableConfig()` (offsets, ride-along on, initial 20, min 10, max 100, `max_resends_per_drain` 64: today's per-drain cap), in `session/joiner_link`.
  - `pingRttTicks(sample_ns)` and `awaitsReliableRestart(link)` in `session/joiner_link`.
  - `client_session.cpp`: the config, ping samples into the stream, `reliable_restart_pending` from the helper, the post-receive drain suppressed while a reliable restart is pending, and the stale comments fixed.
  - Stress client: the identical config, ping samples, and a monotonic stream clock.
- Out (non-goals and follow-ups):
  - Host-side samples, ack flush and telemetry: part b. The host stream keeps `ride_along_expired` false (it has no offsets, so the flag would do nothing).
  - A Hello nonce or stream epoch (#23 (b)); issue 26-11-04-15 (b) stays open.
  - Carrying actions in `k_inputs` (#3b), envelope bundling (#27), per-lane delivery (#28): wire changes, not here.
  - Back-dating late impulses (issue 26-10-19-13).
  - Any change to the input lead, the late window or the server's acceptance rule.
  - Any change to the default `max_resends_per_drain` (16, part a): the host and every other stream keep it. Only the joined client's config sets 64, and timeout resends and ride-along copies share that one cap.
  - Drain suppression in the stress client (it has no outage handling).

## Current state

- `ReliableStream` after part a (`PLAN-net-adaptive-resend-a.md`, Design "drainOutgoing order" and the API sketch): in a clocked call each unacked payload, in seq order, gets at most one datagram by the first rule that applies: 1 first send (uncapped); 2 early copy when the next offset's age is reached (uncapped); 3 fast retransmit of the front (uncapped); 4 timeout resend when `now - last_sent >= min(rtoTicks() << shift, max_rto_ticks)`, at most `max_resends_per_drain` per call, oldest first, a due payload past the cap staying due. A call whose timeout resends include the front raises the backoff shift. A payload past its last offset goes out only by rules 3 and 4. On main today the stream still has the fixed `resend_interval_ticks` rule (`src/unbound/net/reliable_stream.hpp:39`, `reliable_stream.cpp:71-92`).
- `src/unbound/session/client_session.cpp:471-476`: `ReliableStream reliable{ReliableStreamConfig{.resend_interval_ticks = 1}}` (part a migrates it to the equivalent pinned 1-tick config); the comment explains every-iteration resends.
- `client_session.cpp:600` `++reliable_now_ticks` at the top of each loop; the loop is paced at 10 ms (`:1023-1024`, `:1327-1328`).
- `client_session.cpp:607-628`: `reliable_restart_pending = joiner_link.connection_lost || joiner_link.map_wait_hello_sent` (`:613-614`); while pending, raw `k_reliable` envelopes are skipped and a raw `k_welcome` resets `reliable` before it is unwrapped (`:618-624`).
- `client_session.cpp:877-889` `k_pong`: `sample_ns` from the echoed stamp; when `>= 0` it feeds `nextRttEwmaNs` and the lead. Pings go out every 500 ms (`:459`, `:1054-1058`).
- `client_session.cpp:989-995`: snapshot acks, then `reliable.drainOutgoing(reliable_now_ticks)` (`:993`). This drain also runs while `connection_lost` (outage) and while `map_wait_hello_sent` (no `client`), resending old seqs every loop.
- `client_session.cpp:1027-1033`: `connection_lost` is declared after 3 s of silence (`k_server_timeout`, `:587`); until then the client keeps predicting and authoring actions.
- `client_session.cpp:1200-1203`: one `k_actions` payload per predicted tick that acted; `:1212` the second drain, inside the `else` of `connection_lost` (`:1042`), reached only with a `client` (so never while `map_wait_hello_sent`, which is set only while `!client`, `:1013-1020`).
- Stale comments: `client_session.cpp:210-214` says the map-change Welcome "resets the reliable stream ... in lockstep with the host's own GameHost::changeMap (a fresh reliable stream and event backlog per joiner)", and `:710-726` says the host's stream "only resets on Hello or a map change" and "the reset above covers exactly the reconnect and map-change cases". `GameHost::changeMap` (`src/unbound/server/game_host.cpp:931-990`) clears `joiner.sent` and `events_from` but keeps `joiner.reliable`, sending the new session info and Welcome through it; the client resets its stream only when a reliable restart is pending at the raw Welcome. `:215-218` says `GameHost::onHello` resets the joiner's stream "unconditionally"; it does so unless a Hello was answered for that peer within `k_hello_repeat_min_ticks` (`game_host.cpp:1311-1313`).
- Late window and lead: `unbound/state/controls.hpp:278` `k_action_late_window_ticks = 20`; the server rejects `k_too_late` when lateness `L >= 20` (`src/unbound/server/game_server.cpp:855`, `:881`). `src/unbound/client/input_lead.hpp:16` `k_lead_margin_ticks = 2`, `:20` `k_lead_cap_ticks = 20`: a first send reaches the host about 2 ticks before its tick, so a copy sent k ticks after the first lands at `L ≈ k - 2`, independent of the RTT below the lead cap.
- Effective margin: `src/unbound/client/input_lead.cpp:16-29` rounds each half of the round trip up to whole ticks, so `stampTicksAfterSnapshot - RTT` lies in [2, 4); the floor-only lead clamp (`client_session.cpp:575-579`) can only raise the lead, up to `k_max_lead_ticks`; host poll quantization can take about 1 tick off.
- `src/unbound/session/joiner_link.hpp` holds the joined client's link rules, "shared by the session's joining client and the stress client"; target `//src/unbound/session:joiner_link`, deps `//src/unbound/net:messages` only (`src/unbound/session/BUILD.bazel:1441-1447`).
- Stress client: `tests/stress/stress_client.hpp:155-157` the same every-tick stream; `tests/stress/stress_client.cpp:163` `++m_tick` only while playing, and `:463` resets `m_tick = 0` at every spawn, yet `:212` and `:409` pass `m_tick` to `drainOutgoing`. `:537-550` `k_pong` feeds only the lead's EWMA.
- STATUS: `docs/status/network.md` line 7 (reconnect skip and reset) and line 8 (reliable stream). Issues: 26-11-04-15 (b) is narrowed, not closed.

## Design

Modules: `net` (`reliable_stream.hpp/.cpp`), `session` (`joiner_link.hpp/.cpp`, `BUILD.bazel`, `client_session.cpp`) and `tests/stress` (`stress_client.hpp/.cpp`). New BUILD edges for `//src/unbound/session:joiner_link`: `//src/unbound/net:reliable_stream`, `//src/unbound/client:input_lead`, `//unbound/state:controls`, `//unbound/kinematics:tuning`. All are allowed by `scripts/dependency_rules.txt` (`session -> net`, `session -> client`, `session -> state`, `session -> kinematics`), and `client_session` and `stress_client` already depend on each. No include cycle: none of the four includes anything from `session`. The `net` change adds no edge.

### The ride-along rule (ReliableStream)

`ReliableStreamConfig` gains `bool ride_along_expired = false`, declared last (after `max_resends_per_drain`, so designated initialisers keep declaration order). Rule 4 of `drainOutgoing` gains a second trigger:

4. A payload with no offsets left that got no datagram from rules 1-3 in this call goes out when (a) its timeout is due (part a's timeout resend), or (b) `ride_along_expired` is set and some payload with a higher seq sends an early copy (rule 2) in this call (a ride-along copy). Rule-4 copies of both kinds share `max_resends_per_drain` and are taken in seq order, oldest first. A due payload past the cap stays due; a ride-along candidate past the cap simply misses this call.

Details:
- Rule 2 depends only on each payload's own first-send tick and offset index, so the coder may find the highest seq that sends an early copy in a first pass, then run the seq-order pass with rule 4 (b) applying to every lower seq. The returned payload datagrams stay in seq order; the ack comes last.
- A ride-along copy sets `last_sent = now` and counts as a send (Karn's rule drops a sample from its ack), as every datagram does.
- Backoff: only a front copy whose timeout was due (a) raises the shift. A ride-along copy of a payload whose timeout is not due leaves the shift alone, like the fast retransmit.
- With an empty `early_resend_offsets` no call sends an early copy, so the flag has no effect.
- A payload becomes a ride-along candidate only after its last offset. On a peer that acks every payload before its age exceeds the last offset, no ride-along copy is ever sent. For the client that is every lossless link whose ack age, about RTT / 10 + 2 ticks, stays below 24: every RTT below 200 ms, with margin.

Why: the stream is ordered (`reliable_stream.cpp:37-45`), so an action whose own copy reaches the host in time still waits in the host's gap buffer for every older seq. Without this rule an older action past its last offset is resent only by its timeout (at least 10 ticks later, longer once the shift rises), and that holds back every younger action. Today's every-tick resend sends them all together. The rule restores exactly that whenever a fresh payload is still on its schedule, and only then. About 20 lines plus tests.

### The early schedule

Offsets `{1, 2, 3, 5, 8, 12, 16, 19, 20, 21, 22, 23}`, applied to every client payload (actions, chat, team, suicide, spawn release, voice call, ballot): the stream is ordered, so a lost chat line ahead of an action holds that action back, and the other payloads are rare.

Why these numbers. A copy at age k lands at `L ≈ k - m`, where m is the effective lead margin, nominally `k_lead_margin_ticks` = 2 and in practice between 1 and 4 (Current state). The host accepts it while `L <= k_action_late_window_ticks - 1` = 19, so the latest acceptable age is 19 + m.
- Today, after a burst of b lost ticks, the copy at age b is accepted iff `b <= 19 + m`. The schedule keeps that boundary iff for every m it serves and every `b <= 19 + m` some offset lies in `[b, 19 + m]`. For m from 1 to 4 that holds: offset 19 covers every `b <= 19`, and the contiguous tail 20, 21, 22, 23 covers b from 20 to 19 + m. So for one action the rejection boundary is identical to today's for every effective margin from 1 to 4 (and at m = 0, by offset 19 itself).
- Two `static_assert`s pin this to the constants so a change to the window or the margin cannot silently break it:
  - the last offset equals `k_action_late_window_ticks + k_lead_margin_ticks + 1` = 23 (19 + m at m = `k_lead_margin_ticks` + 2 = 4);
  - the tail from `k_action_late_window_ticks - 1` = 19 to the last is contiguous (19, 20, 21, 22, 23).
- Up to 3 consecutive lost copies: identical to today (offsets 1, 2, 3). Bursts of 19 to 23 ticks: identical too (the tail). Other bursts land at most 3 ticks later than today (b = 9 and b = 13), at an age of at most 19, inside the window: extra latency only for lost packets.
- Copies before the ack returns at about RTT / 10 + 2 ticks (one first send plus the offsets below that age): 6-7 at 100 ms (today 12), 11-12 at 200 ms (today 22), 13 from about 220 ms on (today 24 and more).
- Early copies are never capped (part a), so a backlog of timeout or ride-along copies cannot starve a fresh action's offset-1 and offset-2 copies, the only ones that can still land before its tick.

### What the schedule keeps

1. **Effective margin from 1 to 4: kept.** The real margin is `stampTicksAfterSnapshot - RTT`, in [2, 4) from the rounded halves, raised by the floor-only clamp, about 1 lower after host poll quantization. Through the contiguous tail every margin from 1 to 4 keeps today's boundary exactly (Why these numbers), and m = 0 keeps it through offset 19. A margin above 4 (the clamp holding the lead well above a round trip that just fell) or below 0 (a lead held at `k_lead_cap_ticks`, RTT above about 360 ms) is the broken-link regime, out of scope; there a band of bursts accepted today can be refused.
2. **Actions behind expired ones: kept.** After a burst of b >= 24 lost ticks while firing every tick, the actions authored in the burst's first b - 23 ticks have used all their offsets. At the first tick after the burst, the action authored one tick earlier sends its offset-1 copy, so every expired action rides along at once (rule 4 (b)), oldest first. The younger actions are on their own schedules. So action j, of age a at that tick, is delivered together with every older seq at an age of at most 19 when `a <= 19` (its own next offset is at most 19, and every older action's copy leaves no later than its own age 19 or at that tick), and at age a when a is 20 to 23 (its own offset and every older one's copy leave at that tick). That is today's set: accepted iff `a <= 19 + m`.
   - Worked example, 100 ms RTT, uplink blackout of 300 ms (30 ticks): today keeps the last 21 ticks of actions (m = 2), accepted late. With the rule the same 21 are kept. The 7 actions from the first 7 ticks ride along at the first tick after the blackout. The actions of ages 20 to 23 send their own offsets at that tick. The actions of age 19 or less are delivered at an age of at most 19.
   - Two-way blackout, same numbers: the acks of about one round trip of payloads sent before the blackout (about 10 at 100 ms RTT) were lost too. Those payloads also ride along at the first tick after it, oldest first: about 17 rule-4 copies, well under the client's cap of 64, so the same 21 are kept.
   - Bound: the cap. All the expired payloads ride along in one call while they number at most the client's `max_resends_per_drain`, 64 (`k_joined_client_max_resends_per_drain`, today's per-drain cap). For an uplink blackout that is `b - 23 <= 64`, i.e. up to 23 + 64 = 87 ticks (870 ms). When the downlink was dark too, the about RTT / 10 payloads whose acks were lost also count: up to about 87 - RTT / 10 ticks, at least 67 ticks (670 ms) for every RTT up to 200 ms. Past the bound, the oldest 64 ride along on every tick that triggers, until the acks of their copies retire them one round trip later; the actions behind them wait that round trip, and those whose window closes meanwhile are refused. Today's every-tick resend hits its cap of 64 earlier, at 64 unacked payloads in all (younger ones included), so the client keeps at least today's set for every blackout length.

After the last offset a payload with no ride-along trigger follows the timeout: `initial_rto_ticks` 20 until the first sample, then `clamp(ceil(srtt + max(2, 4 rttvar)), 10, 100)` with backoff. By then an action is past its window; the timeout only keeps the ordered stream alive.

Against a silent host (the 3 s before `connection_lost`), each drain sends at most one first send, 12 early copies (one per offset) and 64 rule-4 copies (timeout resends and ride-along copies together): 1 + 12 + 64 = 77 datagrams, against today's 1 + 64 = 65 (one first send and up to 64 every-tick resends). While the player keeps authoring, newer payloads keep sending early copies, so up to 64 of the oldest expired payloads ride along every tick, the same rule-4 volume as today's resends, for at most 3 s until `connection_lost` suppresses the drain. The 12 extra early copies per drain are the price of the schedule against a dead host; on a live link the schedule sends far fewer copies than today (Why these numbers). From 23 ticks after the last authored payload no early copy remains, and the timeout resends thin out geometrically: rto 20, then 40, 80, then every 100 ticks.

### Round-trip samples

Karn's rule discards almost every client ack sample (the offset-1 copy leaves before any ack above 10 ms can return), so the client feeds its pings: in the `k_pong` case, inside `if (sample_ns >= 0)`, `reliable.addRttSample(pingRttTicks(sample_ns))`. `pingRttTicks` rounds up to whole ticks (`ceil(sample_ns / k_physics_tick_ns)`), so the estimate never undershoots. Same in the stress client.

### Drain suppression while a reliable restart is pending (#23 (a))

`awaitsReliableRestart(link)` is `link.connection_lost || link.map_wait_hello_sent` (not `awaiting_map_welcome` alone: a map change keeps the host's stream). It replaces the expression at `:613-614` and guards the `:993` drain: `if (!awaitsReliableRestart(joiner_link)) { ...drainOutgoing... }`. The guard reads the link after the receive loop has dispatched, so a Welcome adopted in this batch (which clears both flags) re-enables the drain in the same loop. Nothing is lost: everything in the outbox at that point is discarded by the reset at the raw Welcome (`:621-622`), and no ack is owed because envelopes are skipped while pending. It stops old seqs landing in the host's freshly reset stream, where they would sit in the gap buffer and be delivered in place of the new payloads with the same seqs (an old chat line re-broadcast, new actions silently lost), and stops a stale cumulative ack being earned for them. The `:1212` drain needs no guard (see Current state).

### Stress client

- `m_reliable{joinedClientReliableConfig()}`, comment updated.
- New member `std::int64_t m_reliable_now_ticks = 0;`, incremented once per `run()` iteration right after `next_tick += k_tick_period;` (before `processDatagrams()`), and passed to both `drainOutgoing` calls (`:212`, `:409`) instead of `m_tick`. `m_tick` restarts at every spawn (`:463`), which would move the stream's clock backwards (part a's precondition).
- `k_pong`: also `m_reliable.addRttSample(pingRttTicks(sample_ns))` when `sample_ns >= 0`.

### Comment fixes in client_session.cpp (describe the present, no history)

- `:207-218`: awaiting_map_welcome is consumed by the next Welcome, which bypasses the staleness guard and rebuilds the reconstructor and explosion feed; the reliable stream continues, since `GameHost::changeMap` keeps each joiner's stream and sends the new session info and Welcome through it. map_wait_hello_sent: a re-Hello went out; `GameHost::onHello` restarts that joiner's stream (unless it answered a Hello within `k_hello_repeat_min_ticks`), so the eventual Welcome resets ours, as for a reconnect.
- `:471-475`: the stream's clock is the loop count; every payload follows the joined client's early schedule, payloads past it ride along with a fresh payload's early copies, then the ping-fed timeout.
- `:710-726`: the host's stream resets only on a Hello (reconnect or map-wait re-Hello), never on a respawn or a map change; the receive loop's reset covers exactly those two cases.
- `:1201-1202`: "resent on the early schedule until acked".
- `:991-992`: say why the drain is skipped while a reliable restart is pending.

### Numbers

| Value | Where | Source |
|---|---|---|
| offsets `{1, 2, 3, 5, 8, 12, 16, 19, 20, 21, 22, 23}` | `joiner_link.hpp` | developer decision (analysis #3, verifier fix; tail extended so every margin 1-4 keeps the boundary) |
| last offset = `k_action_late_window_ticks + k_lead_margin_ticks + 1` = 23 | `static_assert` | latest acceptable age at margin 4 |
| contiguous tail from `k_action_late_window_ticks - 1` = 19 | `static_assert` | an offset in `[b, 19 + m]` for every `b <= 19 + m`, m 1-4 |
| `ride_along_expired` true for the joined client, false by default | `joiner_link.hpp`, `ReliableStreamConfig` | developer decision (long blackouts keep today's set) |
| client initial / min / max timeout 20 / 10 / 100 ticks | `joiner_link.hpp` | developer decision |
| `max_resends_per_drain` default 16 (host and every other stream) | `ReliableStreamConfig` | developer decision (part a) |
| `k_joined_client_max_resends_per_drain` = 64, shared by timeout resends and ride-along copies | `joiner_link.hpp` | developer decision: today's client cap, so a two-way blackout keeps as many expired payloads as today |
| at most 1 + 12 + 64 = 77 datagrams per drain with one payload per tick (today 1 + 64 = 65) | derived | first send, one early copy per offset, capped rule-4 copies |
| ping every 500 ms | `client_session.cpp:459` | unchanged |

### Public API sketch

```cpp
// src/unbound/net/reliable_stream.hpp: one new ReliableStreamConfig field, declared after
// max_resends_per_drain, and the drainOutgoing rule 4 of part a's sketch replaced.

struct ReliableStreamConfig {
    // ... part a's fields unchanged ...

    /// \brief Whether a payload past its last early_resend_offsets entry rides along with a
    ///   younger payload's early copy.
    /// \detail True: in a clocked call in which some payload sends an early-schedule copy
    ///   (drainOutgoing rule 2), every older unacked payload that has used all its offsets and
    ///   gets no other datagram in this call goes out too (rule 4 (b)), oldest first, sharing
    ///   max_resends_per_drain with the timeout resends. False: such a payload goes out only by
    ///   the fast retransmit or its timeout. With an empty early_resend_offsets the flag has no
    ///   effect.
    bool ride_along_expired = false;
};

class ReliableStream {
   public:
    /// \brief The datagrams to hand to Channel::send this tick.
    /// \pre `now_ticks` is at least the value of every earlier drainOutgoing or drainAck call on
    ///   this stream since construction or reset(). A smaller value is a programming error: no
    ///   throw, negative ages count as not due, samples clamp to 0.
    /// \detail First, every ack ingested since the previous clocked call takes `now_ticks` as its
    ///   arrival tick, and a held Karn sample is fed. Then each unacked payload, in seq order,
    ///   gets at most one datagram, by the first rule that applies:
    ///   1. never sent: its first send; `now_ticks` becomes its first-send tick (see
    ///      oldestUnackedFirstSent). Uncapped.
    ///   2. early_resend_offsets left and its age `now_ticks - first-send tick` has reached the
    ///      next one: one copy, and every offset not above the age is used up. Uncapped.
    ///   3. it is the front (lowest unacked seq), it went out exactly once, it was never fast
    ///      retransmitted, rttEstimate() has a value, the payload right after it went out at tick
    ///      t and some ack arrived at a tick above t, and its age exceeds
    ///      `srtt + max(k_reliable_rto_granularity_ticks, rttvar)`: one fast retransmit. At most
    ///      once per payload. Uncapped; leaves the backoff shift alone. Checked before rule 4, so
    ///      when both apply in one call the copy is the fast retransmit.
    ///   4. no offsets left, and either (a) `now_ticks - last send >= min(rtoTicks() << shift,
    ///      max_rto_ticks)` (a timeout resend), or (b) ride_along_expired is set and a payload
    ///      with a higher seq sends a rule-2 copy in this call (a ride-along copy): one copy,
    ///      while fewer than max_resends_per_drain rule-4 copies went out in this call, taken in
    ///      seq order. A due payload past the cap stays due; a ride-along candidate past it
    ///      misses this call. A call whose rule-4 copies include the front payload with its
    ///      timeout due raises the shift by one, up to k_reliable_max_backoff_shift, effective
    ///      from the next call (every payload in this call is judged with the shift the call
    ///      started with); a ride-along copy of a payload whose timeout is not due leaves the
    ///      shift alone.
    ///   Every datagram sets the payload's last-send tick to `now_ticks` and counts as a send for
    ///   Karn's rule. The payload datagrams come in seq order; last comes the cumulative ack when
    ///   one is owed (uncapped).
    ///   On a peer that acks every payload within rtoTicks() of its first send and an empty
    ///   early_resend_offsets, every payload goes out exactly once. With ride_along_expired, on a
    ///   peer that acks every payload before its age exceeds the last offset, no ride-along copy
    ///   is ever sent.
    [[nodiscard]] std::vector<std::vector<std::byte>> drainOutgoing(std::int64_t now_ticks);
};
```

```cpp
// src/unbound/session/joiner_link.hpp (adds <array>, <cstddef>, client/input_lead.hpp, net/reliable_stream.hpp,
// unbound/state/controls.hpp)

/// \brief Ages after its first send, in ticks, at which a joined client sends an unacked reliable
///   payload again, whatever its round-trip timeout.
/// \detail A copy sent k ticks after the first reaches the host at lateness about `k - m`, m the
///   effective lead margin (nominally k_lead_margin_ticks, in practice 1 to
///   k_lead_margin_ticks + 2), and the host accepts an action up to lateness
///   `k_action_late_window_ticks - 1`. The tail from `k_action_late_window_ticks - 1` to the last
///   offset `k_action_late_window_ticks + k_lead_margin_ticks + 1` is contiguous, so for every
///   such m and every burst of b lost ticks with `b <= k_action_late_window_ticks - 1 + m` some
///   offset lies in `[b, k_action_late_window_ticks - 1 + m]`: the copy that is accepted late
///   after such a burst today still is. Strictly increasing, all at least 1.
inline constexpr std::array<std::int64_t, 12> k_joined_client_early_resend_offsets{
    1, 2, 3, 5, 8, 12, 16, 19, 20, 21, 22, 23};
static_assert(k_joined_client_early_resend_offsets.back() ==
              k_action_late_window_ticks + k_lead_margin_ticks + 1);
static_assert(
    [] {
        // Contiguous from k_action_late_window_ticks - 1 to the last offset.
        std::int64_t expected = k_action_late_window_ticks - 1;
        bool in_tail = false;
        for (std::int64_t const offset : k_joined_client_early_resend_offsets) {
            if (offset == expected) in_tail = true;
            if (!in_tail) continue;
            if (offset != expected) return false;
            ++expected;
        }
        return in_tail;
    }(),
    "the early-resend tail must be contiguous from the late window's last accepted age");

/// \brief A joined client's retransmission timeout before its first round-trip sample, ticks.
inline constexpr std::int64_t k_joined_client_initial_rto_ticks = 20;
/// \brief Floor of a joined client's computed timeout, ticks.
inline constexpr std::int64_t k_joined_client_min_rto_ticks = 10;
/// \brief Ceiling of a joined client's computed and backed-off timeout, ticks.
inline constexpr std::int64_t k_joined_client_max_rto_ticks = 100;
/// \brief The most rule-4 copies (timeout resends and ride-along copies together) one drain of a
///   joined client's stream sends: the every-tick resend's former cap, so a blackout's expired
///   payloads all ride along in one drain while they number at most this many.
inline constexpr std::size_t k_joined_client_max_resends_per_drain = 64;

/// \brief The reliable-stream configuration of every joined client: the session's and the
///   stress client's.
/// \detail early_resend_offsets = k_joined_client_early_resend_offsets, ride_along_expired true,
///   initial_rto_ticks, min_rto_ticks and max_rto_ticks the three k_joined_client_*_rto_ticks
///   values, max_resends_per_drain = k_joined_client_max_resends_per_drain (64, not the default
///   16), every other field (max_outbox, receive_window, max_reorder_bytes) the
///   ReliableStreamConfig default. Pure.
[[nodiscard]] ReliableStreamConfig joinedClientReliableConfig();

/// \brief A ping round trip in whole ticks, rounded up: `ceil(sample_ns / k_physics_tick_ns)`.
/// \pre `sample_ns >= 0`.
/// \detail 0 gives 0; 1 ns gives 1; exactly one tick gives 1; one tick plus 1 ns gives 2. Pure.
[[nodiscard]] std::int64_t pingRttTicks(std::int64_t sample_ns);

/// \brief Whether the host's reliable stream for this client is about to restart:
///   `link.connection_lost || link.map_wait_hello_sent`. Pure.
/// \detail True after a declared outage or a re-Hello sent while awaiting a map-change Welcome:
///   the host resets its stream for us on that Hello, and the client resets its own at the
///   Welcome. While true the client neither unwraps k_reliable envelopes nor drains its reliable
///   stream. `awaiting_map_welcome` alone gives false: a map change keeps the stream.
[[nodiscard]] bool awaitsReliableRestart(JoinerLink const& link);
```

### Blast radius

- `src/unbound/net/reliable_stream.hpp` (`//src/unbound/net:reliable_stream`): 65 reverse dependencies (`bazel query 'rdeps(//..., //src/unbound/net:reliable_stream)' | wc -l`). The change adds one defaulted field at the end of the config and one rule branch; every existing stream keeps the flag false and so part a's behaviour byte for byte. Step 1, a commit of its own (header, `.cpp`, nothing else).
- `src/unbound/session/joiner_link.hpp` (`//src/unbound/session:joiner_link`): 14 reverse dependencies (`client_session`, its test, `poll_session_smoke_test`, `joiner_link_test`, the stress client, harness and test, the client binaries). Its edit (declarations, constants, `static_assert`s, includes) plus the BUILD deps is step 2, a commit of its own.
- `client_session.cpp` and `stress_client.*` are leaves for this change (no header of theirs changes except `stress_client.hpp`'s private member, 3 rdeps in `tests/stress`).
- Size: 8 files (`reliable_stream.hpp`, `reliable_stream.cpp`, `joiner_link.hpp`, `joiner_link.cpp`, `src/unbound/session/BUILD.bazel`, `client_session.cpp`, `stress_client.hpp`, `stress_client.cpp`); modules `net`, `session`, `tests/stress`. About 60-80 coder turns.

### Derived data

None changes, and each must be shown unchanged:
- Kernel identity: no sim file changes; `bazel test //src/unbound/physics:kernel_identity_test` passes with its hashes untouched.
- Wire: `src/unbound/net/messages.{hpp,cpp}` and `unbound/common/game_version.hpp` are not in the diff; `k_actions`, `k_reliable`, `k_reliable_ack`, `k_ping` and `k_pong` keep their layouts. The ride-along rule only chooses which envelopes go out when.
- Server acceptance: `src/unbound/server/game_server.*` and `unbound/state/controls.hpp` are not in the diff; `k_action_late_window_ticks` and `k_lead_margin_ticks` are only read.
- Host stream: built by `game_host.cpp`'s `hostJoinerStreamConfig()` (part a) with the flag at its default false; `game_host.*` is not in the diff.
- Replays: the client records inner datagrams after unwrap (`client_session.cpp:629`), so resend timing never reaches a replay file.

## Acceptance criteria

- `ReliableStreamConfig` has `ride_along_expired`, default false, declared last, with the Doxygen above; `drainOutgoing`'s Doxygen carries rule 4 (a) and (b) as above.
- With `ride_along_expired` false, every `ReliableStream` behaves as part a specifies; the existing `reliable_stream_test.cc` cases pass unchanged.
- With it true, in a call where a payload sends an early copy, every older payload past its last offset that got no other datagram in the call goes out, oldest first, with timeout resends and ride-along copies together at most `max_resends_per_drain`; the call's payload datagrams are in seq order; a ride-along copy of a payload whose timeout is not due does not raise the backoff shift.
- `joiner_link.hpp` holds the 12 offsets, the two `static_assert`s (last = `k_action_late_window_ticks + k_lead_margin_ticks + 1`; contiguous tail from `k_action_late_window_ticks - 1`), the three timeout constants, `k_joined_client_max_resends_per_drain` = 64, `joinedClientReliableConfig()`, `pingRttTicks()` and `awaitsReliableRestart()`, with the Doxygen above.
- `client_session.cpp` builds its stream from `joinedClientReliableConfig()`, feeds every non-negative ping sample through `pingRttTicks` into `addRttSample`, computes `reliable_restart_pending` with `awaitsReliableRestart`, and skips the post-receive drain while `awaitsReliableRestart(joiner_link)` holds.
- The stress client uses `joinedClientReliableConfig()`, feeds its ping samples the same way, and drives `drainOutgoing` from a clock that increments once per loop iteration and never resets.
- For the client config, a single never-acked payload drained every tick goes out at ages 0, 1, 2, 3, 5, 8, 12, 16, 19, 20, 21, 22, 23 and then only by the timeout, at 43, 83, 163, 263 with no sample (backoff up to the 100-tick ceiling); with one payload authored per tick and no ack, no drain returns more than 77 datagrams (1 + 12 + 64).
- For every margin m from 1 to 4 and every burst length b from 1 to 19 + m, the first copy at an age not below b is at an age of at most 19 + m.
- Over a 5-tick delay each way (100 ms RTT), one payload per tick, an uplink blackout of 30 ticks: for each threshold 20, 21, 22 and 23 ticks, the set of payloads delivered within threshold + 5 ticks of their first send is the same with the client config as with today's every-tick config, and it contains every payload first sent in the last 21 ticks of the blackout. The same holds for a two-way blackout of 30 ticks (the acks that would reach the client during it dropped too).
- Over a lossless link of 9 ticks each way (180 ms RTT) with the client config, no payload goes out at an age other than 0 or an offset (no ride-along copy, no timeout resend).
- In a `GameHost` + `GameClient` rig over a `LoopbackLink` (fixed delay, lead set so a first send lands 2 ticks early) with the client's stream built from `joinedClientReliableConfig()`: an action whose every copy sent in the 21 ticks after its first send is dropped gets `k_applied_late`, never `k_rejected` with `k_too_late`; an action whose first copy alone is dropped is applied in time with no verdict.
- The comment passages listed in Design describe the present code (reviewer reads `client_session.cpp:207-218, :471-475, :710-726, :991-992, :1201-1202`).
- `bazel test //...` passes; `python3 scripts/unused_deps.py --check`, `scripts/dependency-graph.sh --check` and `python3 scripts/check_docs_refs.py --check` pass.

## Test contract

- Ride-along (`src/unbound/net/reliable_stream_test.cc`; offsets `{1, 2, 4}`, timeout pinned at 20 (initial = min = max = 20), never acked unless stated):
  - Off (default): payload A sent at tick 0, B at tick 10, drains every tick: A goes out at 0, 1, 2, 4 and then at 24 (its timeout), not at 11, 12 or 14 when B sends its early copies.
  - On: same scenario: A also goes out at 11, 12 and 14 (B's early copies at ages 1, 2, 4); its next timeout copy is 20 ticks after its last ride-along copy (34).
  - On: a payload with offsets left whose next offset is not due is no candidate: C sent at 8 is not sent at 11 (age 3, next offset 4) although B's offset-1 copy pulls A.
  - On, cap: `max_resends_per_drain = 3`, five payloads past their last offset, none timeout-due, then a fresh payload's early copy: that call sends exactly the three oldest expired payloads plus the early copy, in seq order; the other two miss the call.
  - On, cap shared with timeouts: two of the five expired payloads are timeout-due: still at most 3 rule-4 copies, the oldest first, whatever their kind.
  - On, shift: the front rides along while its timeout is not due, then the fresh payloads stop: the front's next timeout comes `rto` after its last ride-along copy (shift not raised); when the front's timeout is due in a call that also triggers ride-along, the interval after it doubles.
  - On, Karn: a payload that rode along and is then acked feeds no sample.
  - On, empty offsets: identical datagrams to the flag off.
- `joinedClientReliableConfig` (`joiner_link_test.cc`): offsets equal `k_joined_client_early_resend_offsets`; `ride_along_expired` true; the three timeouts equal the constants; `max_resends_per_drain` equals `k_joined_client_max_resends_per_drain` (64); `max_outbox`, `receive_window`, `max_reorder_bytes` equal a default `ReliableStreamConfig{}`'s.
- Schedule property (`joiner_link_test.cc`, a `ReliableStream` built from the config, one payload sent at tick 0, drained every tick to 120, never acked): the ages with a datagram are exactly 0 and the offsets, then the timeout ages; for each m in 1..4 and each b in 1..`k_action_late_window_ticks - 1 + m` the smallest such age `>= b` is `<= k_action_late_window_ticks - 1 + m`; an ack delivered at tick 6 stops every later copy.
- Blackout (`joiner_link_test.cc`): two streams over a 5-tick delay queue each way, sender seeded with `addRttSample(10)`, one payload sent per tick from tick 0 to 200, every datagram the sender emits at ticks 100 to 129 dropped, acks never dropped. Run once with `joinedClientReliableConfig()` and once with today's `{.initial_rto_ticks = 1, .min_rto_ticks = 1, .max_rto_ticks = 1, .max_resends_per_drain = 64}`. For each W in 20..23 the set of seqs whose receiver delivery tick minus first-send tick is at most W + 5 is equal in the two runs; for W = 21 it contains the payloads first sent at ticks 109 to 129.
- Two-way blackout (`joiner_link_test.cc`): the Blackout setup, and in addition every ack that would reach the sender at ticks 100 to 129 dropped (a client-side Wi-Fi outage at 100 ms RTT, 300 ms long). The same two runs; for each W in 20..23 the delivered sets are equal; for W = 21 the set contains the payloads first sent at ticks 109 to 129.
- Quiet link (`joiner_link_test.cc`): the config over a lossless 9-tick delay each way, one payload per tick for 300 ticks: every datagram of every payload leaves at age 0 or at an offset age.
- Flood bound (`joiner_link_test.cc`): the config, one payload sent per tick for 300 ticks, never acked: every drain returns at most `1 + 12 + k_joined_client_max_resends_per_drain` = 77 datagrams (one first send, at most one early copy for each of the 12 offsets, the capped rule-4 copies). Backoff of a single never-acked payload with no sample: after its copy at 23 it is resent at 43, 83, 163, 263 and 363 (intervals 20, 40, 80, then the 100-tick ceiling); an ack that retires it and a second payload sent afterwards and left unacked: that payload's first timeout resend comes 20 ticks after its last offset again (the shift was reset). With continuous authoring the aggregate resend count grows with the outbox, so assert per payload, not per window.
- `pingRttTicks`: 0, 1 ns, one tick, one tick + 1 ns, 37 ms (gives 4). Do not test a negative input (precondition).
- `awaitsReliableRestart`: the eight combinations of the three flags; true exactly when `connection_lost` or `map_wait_hello_sent`.
- Burst smoke (new target, for example `//src/unbound/session:client_resend_smoke_test`; session may depend on `server:game_host`, `client:game_client`, `net`): a `GameHost` and one joined `GameClient` over a `LoopbackLink` with latency 5 ticks each way and no random loss; the test drives the client's stream from `joinedClientReliableConfig()` and filters its outgoing `k_reliable` datagrams itself. Calibrate the lead first: with every copy younger than 3 ticks dropped, the action's verdict is `k_applied_late` with `applied_at` two ticks after the action's tick (lateness 1 under `applied_at = T + L + 1`, so a copy of age k lands at lateness k - 2). Then: (1) copies younger than 21 ticks dropped: `k_applied_late` (the copy at 21 lands at lateness 19), no `k_too_late`; (2) only the first copy dropped: applied in time (no verdict for its seq) and the shot's `FireEvent` appears in the host's events; (3) copies younger than 22 ticks dropped: `k_too_late` (the boundary is today's).
- Do not test: the offset values themselves beyond the properties and the equality with the constant, the timeout numbers' values, the cap's value beyond the equality with its constant, wall-clock pacing of the session loop, `client_session.cpp` internals (the drain guard is reviewed, its predicate tested through `awaitsReliableRestart`).

## Playtest steps

- P-NET-53 Own shots survive loss bursts at ping. Machine A: `./play --host`. Machine B: `./play --connect <A's IP>`, then on B `sudo tc qdisc add dev <iface> root netem delay 50ms loss 10% 25%` (100 ms round trip with bursty loss). Play 2 minutes on B: chaingun bursts, single disc shots, jumps and dashes. Remove with `sudo tc qdisc del dev <iface> root`.
  Correct: every shot leaves the muzzle at the press; own rounds fly their whole path and hit what they hit; jumps and dashes act at the press (a late one may be corrected slightly afterwards, the accepted late-force case); chat lines typed during the run arrive on A once.
  Wrong: own rounds vanish mid-flight several times a minute (refused as too late), or the HUD ping display climbs and stays high while firing (the uplink floods).
  Over-corrected: chat lines or team switches from B appear twice on A, or an action lands visibly late on A even when no loss happened (check with `loss 0%`).
- P-NET-54 Reconnect while holding unacked messages. Same setup without netem. On B type a chat line, press enter and immediately fire; within half a second run `sudo tc qdisc add dev <iface> root netem loss 100%`, wait 5 s (B shows the reconnect state), then `sudo tc qdisc del dev <iface> root`.
  Correct: B reconnects within about 1 s; the pre-cut chat line appears on A at most once and never after the reconnect; after the reconnect B's new chat lines appear on A at once and B's new shots register.
  Wrong: an old chat line from before the cut reappears on A after the reconnect, or B's new chat and shots do nothing until another reconnect.
  Over-corrected: B never leaves the reconnect state although the link is back.

## Merge order

Merged only after PLAN-late-action-backdating-a.md and -b.md (whichever part lands the back-dated late impulse and late-round judgement): before it, an action held 1-3 ticks behind an older lost payload after a 60-180 ms uplink burst is applied late with today's late-action effects (impulse at the produced tick, catch-up without agent hits), where today's every-tick resend lands it in time. Back-dating makes an action applied late act at its own tick, so the hold costs nothing; later, actions carried in the per-tick input datagram remove the ordering itself.

## Sequencing

1. `reliable_stream.hpp/.cpp`: `ride_along_expired` and rule 4 (b), with the Doxygen above. A commit of its own (65 rdeps); every existing stream keeps the flag false, so `bazel test //src/unbound/net/...` passes unchanged after it.
2. `joiner_link.hpp/.cpp` and `src/unbound/session/BUILD.bazel` (the four new deps): constants, `static_assert`s, the three functions. A commit of its own (14 rdeps).
3. `client_session.cpp`: config, ping sample, `awaitsReliableRestart` at `:613-614` and as the `:993` guard, comment fixes.
4. `stress_client.hpp/.cpp`: config, monotonic stream clock, ping sample.
5. `tools/run_tests.sh` and the merge-gate scripts.

Parallel: after part a merges, may run alongside part b (disjoint files: part b edits neither `reliable_stream.*` nor the files above; see part b's Sequencing for the shared `session/BUILD.bazel` case). Not in parallel with another plan that edits `src/unbound/session/client_session.cpp` (the own-shot, own-reconcile and correction-blending plans do): this part's edits there are a few lines each (`:207-218`, `:471-476`, `:613-614`, `:886`, `:991-995`, `:710-726`, `:1201-1202`), so whichever lands second rebases them mechanically; line numbers above are from main at planning time, so the coder locates each by its code, not its number.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim is cited from code read for this plan (part a's rules from its plan).
- [x] No geometric premise; derived data listed (none changes).
- [x] Playtest IDs P-NET-53 and P-NET-54 are free (PLAYTEST.md ends at P-NET-50; part b takes 51-52); no "with tests" in coder steps.
- [x] New dependency edges are allowed by `scripts/dependency_rules.txt`; no include cycle.
- [x] Blast radius filled in; the `reliable_stream.hpp` and `joiner_link.hpp` edits are steps of their own; 8 files, 3 modules.
- [x] Simulation invariants untouched.
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
