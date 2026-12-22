# PLAN-spectating-delay-resend: a delayed joiner's stream goes out once, not twice

Status: ready
Branch: feature/spectating
Pair: normal
Backlog source: docs/backlog/improve-spectating.md (untracked, deleted since; quoted here): "pure spectators: shall get all the information, BUT have a configurable spectator delay (default: 0s, competitive server config: 60s)". Closes ISSUE 26-12-12-06.
Concept sources: guidance/unbound - spectating.csv row "out-of-game: use demo player to access server-side stream, has certain delay, cannot interact with players ; e.g. for casters". Runway `PLAN-RUNWAY-spectating.md` decision D17.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask.

## Goal

A delayed joiner gets no snapshots, so the host gets no snapshot acks from it and never measures its round trip. On a link above 50 ms every reliable seq is then resent before its ack comes, and the 60 to 78 KB/s of batches go out about twice. After this plan the host's stream finds the round trip by itself, up to about 350 ms, and sends each seq once on a link that loses nothing.

## Scope

- In: one setting of `ReliableStream`, off by default, and the host's joiner streams switching it on.
- Out:
  - The clients' own streams: they measure the round trip with pings, so they do not have the problem, and their early-copy schedule was tuned with today's backoff.
  - Round trips of 40 ticks (400 ms) and more without any sample: the backoff stops at 8 times 5 ticks, so those links still get copies.
  - Any wire change.

## Current state (read at c78145e15 on `feature/spectating`)

All in `src/unbound/net/reliable_stream.cpp` and `.hpp`:

- `drainOutgoing`: a seq is due when its last copy is `min(rtoTicks() << m_backoff_shift, max_rto_ticks)` old. A call in which the front seq was due raises the shift by one, at most to `k_reliable_max_backoff_shift` (3).
- `applyAck`: an ack that retires any seq sets the shift to 0. It holds a round-trip sample only when every seq it retires went out exactly once (Karn's rule). The next clocked call feeds the sample before it computes the timeout.
- `rtoTicks()` is `initial_rto_ticks` until the first sample.
- So with a round trip above the initial timeout and no other source of samples, every seq gets a second copy, no ack is clean, and each ack undoes the backoff that would have ended it.

`src/unbound/server/game_host.cpp`: `hostJoinerStreamConfig()` gives every joiner's stream an initial timeout of 5 ticks, 3 to 100 after a sample, and no early copies. The only `addRttSample` of the host is in the `k_snapshot_ack` case. The config carries the link comment `// ISSUE 26-12-12-06 ...`.

## Design

1. `ReliableStreamConfig` gains `bool hold_backoff = false`.
2. `Pending` gains `bool timed_out = false`, set when a copy goes out because its own timeout was due (rule 4 (a)). A first send, an early copy, a fast retransmit and a pure ride-along copy leave it alone.
3. In `applyAck`, an ack that retires at least one seq resets the shift to 0, except: with `hold_backoff` and at least one retired seq with `timed_out`, the shift stays as it is. Everything else in `applyAck` is unchanged.
4. `hostJoinerStreamConfig()` sets `hold_backoff = true`. Its link comment to the issue goes; the orchestrator deletes the issue file at the merge.

Why this ends the doubling: the shift now climbs 5, 10, 20, 40 ticks across acks. As soon as the timeout is above the round trip, a seq is acked without a timeout copy. That ack takes the first sample and clears the shift together, so no call sees the short timeout again. Worked example with a round trip of 35 ticks and one seq every 5 ticks: the seqs sent at ticks 0, 5, 10 and 15 get timeout copies; the one sent at tick 20 is acked clean at tick 55, and the timeout is then 100 ticks and falls towards 37.

On a joiner with samples, a lost seq that needed a timeout copy now leaves the doubled timeout in force until the next ack that retires no such seq, usually one round trip later. That is what RFC 6298 asks for (section 5.7 with Karn's algorithm).

### Public API sketch

`src/unbound/net/reliable_stream.hpp`:

```cpp
    /// \brief Whether an ack that retires a seq which had needed a timeout resend leaves the
    ///   backoff as it is.
    /// \detail False: every ack that retires a seq resets the backoff shift to 0. True: only one
    ///   that retires at least one seq, none of which ever went out again because its own timeout
    ///   was due (drainOutgoing rule 4 (a)), does. For an end that gets no round-trip sample from
    ///   outside the stream: the timeout climbs past the round trip and stays there until a seq is
    ///   acked without a timeout resend, which on a stream without early_resend_offsets also gives
    ///   the first sample.
    bool hold_backoff = false;
```

`onBundle`'s line "One that retires at least one seq resets the backoff shift to 0 at once." gains: "unless hold_backoff keeps it (see ReliableStreamConfig)". `hostJoinerStreamConfig`'s brief gains: "and a backoff held across acks of resent seqs, since a delayed joiner acks no snapshot". `GameHost`'s class text "times its resends from the joiner's measured round trip" gains: "(from snapshot acks, or from the stream itself when it sends none)".

### Blast radius

`bazel query 'rdeps(//..., <target>)' | wc -l` at c78145e15: `//src/unbound/net:reliable_stream` 103, `//src/unbound/server:game_host` 97. Files: `reliable_stream.hpp`, `reliable_stream.cpp`, `game_host.hpp`, `game_host.cpp`. About 20 coder turns.

### Derived data

None: no wire, config or snapshot change.

## Acceptance criteria

1. With `hold_backoff` false, every stream behaves as before; the existing tests of `reliable_stream_test.cc` pass unchanged.
2. A stream with the host's timeouts (initial 5, min 3, max 100, no early copies), `hold_backoff` true and no outside sample, over a lossless link with a constant round trip of 1 to 35 ticks and one payload every 5 ticks: no seq first sent 100 ticks or more after the start goes out more than once, and `rttEstimate()` then has a value.
3. The same with one lost seq after the 100 ticks: every payload still arrives in order, once.
4. `//src/unbound/server/...` and `bazel test //...` are green.

## Test contract

- **`hold_backoff` true:** an ack that retires a timed-out seq keeps the next interval doubled; one that retires a clean seq resets it; one that retires a clean and a timed-out seq together keeps it; an ack that retires nothing changes nothing; a seq with only a fast retransmit counts as not timed out; `reset()` clears the backoff.
- **`hold_backoff` false:** an ack that retires a timed-out seq resets the interval, as today.
- **Lossless link (criterion 2):** round trips 1, 5, 6, 12, 20 and 35 ticks. State the round trip as the ticks between a first send and the call that sees its ack.
- **Loss (criterion 3):** round trip 12, one bundle dropped; then random loss of 10 % with a fixed seed, everything delivered in order.
- **Smoke:** through `GameHost`: a joiner that never acks a snapshot and acks its reliable stream 12 ticks late gets a private line every 5 ticks; those first sent after 100 ticks each arrive once.
- **Must not be tested:** the value of the shift, the estimate's numbers, or the behaviour at round trips of 40 ticks and more.

## Playtest steps

None: everything is asserted above.

## Sequencing

1. The setting, `Pending::timed_out` and `applyAck`. Test `//src/unbound/net/...`.
2. `hostJoinerStreamConfig()`, its comment and the class text. Test `//src/unbound/server/...`.
3. `bazel test //...`.

Each step builds on its own. It runs after L2b merged (same file `game_host.cpp`) and may run beside L3, which touches neither file.

## Out of scope / follow-ups

- Links of 400 ms and more without a snapshot ack: a longer backoff limit, or a round trip the client reports. Only if a playtest shows it.

## Open questions

None.

## Ready checklist (planner)

- [x] The new setting has `\brief` and `\detail`.
- [x] Numbers: the worked example is stepped by hand through `drainOutgoing`'s rules; 35 lies below 40 = 5 << 3. No build or probe was run; criterion 2 measures the claim.
- [x] Every "Current state" claim is cited from code read at c78145e15.
- [x] No geometric premise.
- [x] No playtest step.
- [x] No new dependency edge.
- [x] Blast radius filled.
- [x] No sim change.
- [x] Acceptance criteria and test contract cover every In line.
- [x] Open questions empty.
