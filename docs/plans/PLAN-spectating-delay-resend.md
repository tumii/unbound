# PLAN-spectating-delay-resend: a delayed joiner's stream goes out once, not several times

Status: ready
Branch: feature/spectating
Pair: normal
Backlog source: docs/backlog/improve-spectating.md (untracked, deleted since; quoted here): "pure spectators: shall get all the information, BUT have a configurable spectator delay (default: 0s, competitive server config: 60s)". Closes ISSUE 26-12-12-06.
Concept sources: guidance/unbound - spectating.csv row "out-of-game: use demo player to access server-side stream, has certain delay, cannot interact with players ; e.g. for casters". Runway `PLAN-RUNWAY-spectating.md` decision D17.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask.

**This version replaces the `hold_backoff` design.** Start from the branch without the parked commits 659f9212a and 759c1b498; nothing of them is kept, the changed waits in `game_host_test.cc` included.

## Goal

A delayed joiner gets no snapshots, so the host gets no snapshot acks from it and never measures its round trip. Above 50 ms every reliable seq is then resent before its ack comes: 2 copies at 100 ms, 4 at 200 ms (129 and 258 KB/s instead of 65, measured by the coder through `GameHost`). After this plan the host's stream finds the round trip by itself, at any round trip up to 990 ms and again when it rises later, and sends each seq once on a link that loses nothing. Live joiners' streams behave as before.

## Scope

- In: one setting of `ReliableStream`, off by default, and the host's joiner streams switching it on.
- Out:
  - The backoff: unchanged.
  - The clients' own streams: pings give them samples.
  - Any wire change.
  - The delayed picture's buffer (`k_delay_playout_ns`), which L3's plan sets.

## Current state (read at 86b274232 on `feature/spectating`)

`src/unbound/net/reliable_stream.cpp` and `.hpp`:

- `applyAck` holds a round-trip sample (`m_karn_first_sent`) only when every seq the ack retires went out exactly once (Karn's rule). The next clocked call feeds it through `addRttSample` before it computes the timeout.
- `rtoTicks()` is `initial_rto_ticks` until the first sample.
- So once the timeout is below the round trip, every seq is resent before its ack, no ack is clean, and no sample ever corrects the timeout. That happens without any sample, and also when the round trip rises after the first one, because fast retransmits make the acks unclean too.

`src/unbound/server/game_host.cpp`: `hostJoinerStreamConfig()` gives every joiner's stream an initial timeout of 5 ticks, 3 to 100 after a sample, and no early copies. A live joiner's samples come from its snapshot acks (`k_snapshot_ack`). The config carries the link comment `// ISSUE 26-12-12-06 ...`.

## Design

1. `ReliableStreamConfig` gains `int resent_sample_after_acks = 0`.
2. The stream counts the acks in a row that retired a seq and gave no sample (`m_unsampled_acks`). In `applyAck`, in place of the last line:

```cpp
    if (all_clean) {
        m_karn_first_sent = newest_first_sent;
        m_unsampled_acks = 0;
    } else if (m_config.resent_sample_after_acks > 0 && newest_first_sent &&
               ++m_unsampled_acks >= m_config.resent_sample_after_acks) {
        m_karn_first_sent = newest_first_sent;
        m_unsampled_acks = 0;
    }
```

3. `addRttSample` and `reset` set `m_unsampled_acks` to 0. So any sample, also one from outside, starts the count again, and a joiner that acks snapshots never reaches it.
4. `hostJoinerStreamConfig()` sets it to a new constant `k_host_stream_resent_sample_acks = 16`. Its link comment to the issue goes; the orchestrator deletes the issue file at the merge.

Why one such sample is enough: on a link that loses nothing, the time since the first send is the round trip exactly. A sample that is `d` above the estimate moves the smoothed value up by `d / 8` and the timeout's margin to at least `4 * d / 4`, so the next timeout lies above the true round trip. The next acks are then clean and take over. Under loss the sample can only be too long, which makes resends later, never more frequent.

### What was measured

`probes/spectating-4/` (BASE 86b274232; the real stream with the host's timeouts; all sanity lines passed; the unmodified server tests pass with the setting on at 8):

| | today | with 16 |
|---|---|---|
| Lossless, round trips 1 to 99 ticks, 6 payload spacings: round trips that keep resending | 6 to 99 | none; last resend by tick 240 |
| Round trip rises once (626 pairs, up to 95 ticks), 4 spacings: pairs that keep resending | 620 | none; over within 883 ticks at one payload per 10 ticks, 488 at one per 5 |
| Outside samples every 5 ticks (a live joiner), 2 to 10 % loss, and outages of 0.3 to 3 s | | identical to today |

**The price:** today's extra copies also hide loss. Without them, lost payloads come back later, as late as on a live joiner's stream. The 99th percentile of the lateness in ticks, one payload per 5 ticks:

| loss, round trip | today | with 16 | live joiner |
|---|---|---|---|
| 2 %, 12 | 7.0 | 14.0 | 14.1 |
| 5 %, 12 | 9.1 | 25.3 | 24.5 |
| 5 %, 28 | 8.4 | 68.8 | 69.4 |
| 10 %, 12 | 17.5 | 65.2 | 70.3 |

The probe's own rule asked for at most 10 % more than today and so failed here; that yardstick was wrong, since it measures against 2 to 12 copies of everything. The live joiner's stream is the yardstick, and the viewer is shielded by a longer picture buffer (L3's plan). 16 rather than 8 because it recovers faster from outages under loss (mean lateness 8 to 10 ticks against 11 to 17).

### Public API sketch

`src/unbound/net/reliable_stream.hpp`:

```cpp
    /// \brief After how many acks in a row without a round-trip sample one is taken from a resent
    ///   seq; 0: never.
    /// \detail Counted are the acks that retire at least one seq and hold no sample by Karn's rule
    ///   (onBundle). The one that makes the count reach this value holds the first-send tick of the
    ///   newest seq it retires as its sample, although that seq or another went out again, and the
    ///   count starts over. Every sample, by Karn's rule or through addRttSample, and reset() start
    ///   it over too. For an end that may get no sample from outside the stream: a timeout below
    ///   the round trip resends every seq before its ack, so no ack would ever correct it.
    ///   The sample is the round trip when nothing was lost, and too long otherwise.
    /// \pre At least 0.
    int resent_sample_after_acks = 0;
```

`onBundle`'s Karn entry gains: "With resent_sample_after_acks set, an ack that completes a row of that many without a sample holds one all the same (see ReliableStreamConfig)." `hostJoinerStreamConfig`'s brief gains the new setting and its reason (a delayed joiner acks no snapshot). `GameHost`'s class text "times its resends from the joiner's measured round trip" gains: "(from snapshot acks, or from the stream itself when it sends none)".

### Blast radius

`bazel query 'rdeps(//..., <target>)' | wc -l` at c78145e15: `//src/unbound/net:reliable_stream` 103, `//src/unbound/server:game_host` 97. Files: `reliable_stream.hpp`, `reliable_stream.cpp`, `game_host.hpp`, `game_host.cpp`. About 15 coder turns.

### Derived data

None: no wire, config or snapshot change.

## Acceptance criteria

1. With `resent_sample_after_acks` 0, every stream behaves as before; the existing tests of `reliable_stream_test.cc` and `//src/unbound/server/...` pass unchanged.
2. A stream with the host's timeouts and the setting at 16, no outside sample, a lossless link and one payload every 5 ticks: at every constant round trip of 1 to 99 ticks, no seq goes out more than once from tick 400 on.
3. The same stream, when the round trip rises once from any value to any other up to 95 ticks: no seq goes out more than once from 1000 ticks after the rise on.
4. The same stream with an `addRttSample` of the true round trip every 5 ticks sends the same bundles at the same ticks as one with the setting at 0, also under loss.
5. Under loss, every payload arrives once and in order.
6. `bazel test //...` is green.

## Test contract

State a round trip as the ticks between a first send and the call that sees its ack.

- **The count, with the setting at 3:** two unclean acks give no sample and the third one does; a clean ack, an `addRttSample` and `reset()` in between each start it over; acks that retire nothing do not count; after a sample from a resent seq the next one again takes three.
- **The sample:** the timeout after it lies above the ticks between that seq's first send and the ack.
- **Setting 0:** any number of unclean acks gives no sample.
- **Lossless link:** criterion 2 at round trips 1, 5, 6, 12, 28, 40 and 99, with a payload every 1, 5 and 10 ticks (for 10, from tick 600 on).
- **Rising round trip:** criterion 3 for 5 to 12, 10 to 20 and 20 to 95.
- **Live joiner:** criterion 4 at round trips 12 and 28 with 5 % loss, and over an outage of 100 ticks in which no sample arrives either.
- **Loss:** criterion 5 with 10 % and a fixed seed.
- **Smoke:** through `GameHost`: a joiner that never acks a snapshot and acks its reliable stream 28 ticks late gets a private line every 5 ticks; those first sent after 600 ticks each arrive once.
- **Must not be tested:** the host's constant 16, the estimate's numbers, lateness under loss.

## Playtest steps

None: everything is asserted above.

## Sequencing

1. The setting, the count, `applyAck`, `addRttSample`, `reset`. Test `//src/unbound/net/...`.
2. `hostJoinerStreamConfig()`, its comment and the class text. Test `//src/unbound/server/...`.
3. `bazel test //...`.

Each step builds on its own. It may run beside L3, which touches none of these files.

## Out of scope / follow-ups

- Round trips of 1 s and more: the estimate's ceiling is 100 ticks, so they still get copies.
- Hiding loss on purpose (a scheduled second copy, as the clients have) if a playtest shows a delayed picture that stops.

## Open questions

None.

## Ready checklist (planner)

- [x] The new setting has `\brief`, `\detail` and `\pre`.
- [x] Numbers: from `probes/spectating-4/`, BASE cited; criteria 2 and 3 leave room above the measured 170 and 488 ticks at one payload per 5 ticks, the smoke and the 10-tick spacing above 240.
- [x] Every "Current state" claim is cited from code read at 86b274232.
- [x] No playtest step.
- [x] No new dependency edge.
- [x] Blast radius filled.
- [x] No sim change.
- [x] Acceptance criteria and test contract cover every In line.
- [x] Open questions empty.
