# PLAN-net-input-lead-raise: the client raises its input lead when the host reports late input

Status: ready
Branch: feature/netcode-review
Pair: normal
Backlog source: none; piece NR-2 of `docs/plans/PLAN-RUNWAY-netcode-review.md`, item (b) of `docs/issues/low-26-07-06-00-netcode-input-timing.md`
Concept sources: none (netcode; no design row is touched)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

Independent of `PLAN-net-peer-cap.md` and `PLAN-net-max-spectators.md`. It shares two files with the first one, in different places: a comment line in `net/messages.hpp` and `tests/stress/stress_harness.cpp`.

## Goal

The host applies a tick's controls only when they arrive before it makes that tick. Late controls are lost and the player's own prediction gets corrected.
The host already tells each client how early or late its controls arrive. The client uses that only to shorten its lead, never to lengthen it.
After this plan a client whose controls keep arriving late sends them up to a few ticks earlier, and gives those ticks back when the line calms down.

## Scope

- In: a small rule class that turns the host's reports into 0 to `k_lead_raise_max_ticks` extra ticks of lead; its use in the joined session and in the stress client; closing item (b) of the issue.
- Out:
  - any wire or host change; the report exists;
  - the round-trip rule (`client/input_lead.hpp`), the shedding rule (`client/lead_shedding.hpp`) and the number of repeated controls per datagram;
  - item (a) of the issue, sub-tick fire offsets. It stays open;
  - local play, which has no lead.

## Current state

- `src/unbound/client/input_lead.hpp`: `stampTicksAfterSnapshot(round_trip)` is the stamp lead, the smallest lead over the newest snapshot: the round trip plus a jitter margin of 2 to 6 ticks, at most `2 * k_lead_cap_ticks` (40). `anchoredLeadTargetNs` lifts the predicted target to that floor at once, and caps it at the larger of the floor and `k_max_lead_ticks`.
- `src/unbound/client/lead_shedding.hpp`: `LeadShedder` lets the target fall by one tick per 100 loops, but only while for a second every snapshot showed at least 1 tick of headroom above the floor and a slack report of at least `k_lead_shed_min_slack_ticks` (2).
- The report: `SnapshotPartHeader::uplink_slack_ticks`, in the client `ReceivedSnapshot::uplink_slack_ticks`. It is the smallest margin, in whole ticks, by which the client's newest controls came in before their tick, over the host's last 100 ticks (`k_uplink_slack_window_ticks`, `src/unbound/server/input_timing.hpp`). 0 is just in time, below 0 is late, empty means no sample. One late datagram therefore shows in every report for a second.
- `src/unbound/session/client_session.cpp`: `stamp_ticks` is set at start and on every pong. It is read in three places: the first `target_ns`; `apply_authoritative`, which calls `lead_shedder.observe(...)` with `leadHeadroomTicks(..., stamp_ticks)` and then `anchoredLeadTargetNs(target_ns, snapshot_ns, stamp_ticks)`; and the Welcome handling (`target_ns = world_ns + stamp_ticks * k_tick_ns; lead_shedder.reset();`), which knows `was_reconnect` and `was_map_change`. `start_delay` also resets the shedder.
- `tests/stress/stress_client.cpp`: `buildInput()` stamps controls with the newest snapshot tick plus the ticks since it plus `stampTicksAfterSnapshot(m_round_trip)`. `applyReceived` takes each new snapshot. It has no shedder.
- Measured in `probes/netcode-review-1/run_32_60_0.txt` (main checkout, BASE `d9eb06fec`; 32 clients, `ubd_drop`, 30 s, 60 ms ping, 5 ms jitter, no loss): `late_inputs=361/93061` (0.39 %), `coasted=55`, `slack p5=20ms p50=30ms`.

## Design

### The rule

`LeadRaiser` holds `extraTicks()`, 0 at the start. It sees every applied snapshot in order.

- **Raise.** When every report over `k_lead_raise_span_ticks` (150) snapshot ticks is below 0, the extra rises by 1. The host's window is 100 ticks long, so one late datagram, or late datagrams that all fall within half a second, never fill 150 ticks. Two that are 0.5 to 1 s apart can; the measurement below checks that this stays rare on a good line. A report of 0 or more, or a missing one, starts the span again.
- **Wait.** After a raise the host's window still holds samples sent with the old lead. The first controls with the new lead carry the raised target tick. Reports of snapshots before that tick plus 100 are ignored.
- **Lower.** When every report over `k_lead_lower_span_ticks` (1000, 10 s) is at least `k_lead_shed_min_slack_ticks`, the extra falls by 1.
- **Bound.** The extra is 0 to `k_lead_raise_max_ticks` (4, so 40 ms). Together with the margin of at most 6 ticks that covers 100 ms of jitter; a line worse than that is not helped by more delay.

No swinging: giving back one tick needs a slack of 2 and leaves at least 1. A raise needs less than 0.

### Use in the session

The effective stamp lead is `raisedStampTicks(stamp_ticks, raiser.extraTicks())`. It replaces `stamp_ticks` in all three places above, so the shedder measures its headroom against the raised floor and does not work against the raise.

In `apply_authoritative`, after `lead_shedder.observe(...)` and before the anchor:

```cpp
if (lead_raiser.observe(snapshot.tick, tickFromNanos(target_ns), received.uplink_slack_ticks)) {
    target_ns += k_tick_ns;  // the real lead grows even when it already stood above the floor
    std::printf("[net] input lead raised to +%lld ticks (the host reports late input)\n", ...);
}
target_ns = anchoredLeadTargetNs(target_ns, snapshot_ns, effective stamp);
```

The loop already catches up several ticks per pass, so the client predicts one tick more once. The controls of every tick are still authored: no tick is skipped. A target at the anchor's ceiling (`k_max_lead_ticks` = 30 above the snapshot, or the effective stamp lead when that is larger) stays there: `anchoredLeadTargetNs` lowers it again in the same call. That is right, the ceiling is a runaway clamp.

- `start_delay`, and a Welcome after a reconnect or a map change: `lead_raiser.reset()`. It is another line or another match.
- Any other Welcome (a respawn): `lead_raiser.restart()`. The line is the same, so the extra stays.

`shed` log and pings stay as they are. All of it runs on the session thread.

### Use in the stress client

`StressClient` gets a `LeadRaiser`. `applyReceived` calls `observe` after `m_server_tick_ns` is set, with the target `m_server_tick_ns + effective stamp * k_tick_ns`. `buildInput` uses the effective stamp. On `State::k_playing` after a Welcome it calls `restart()`. The harness prints one more line at the end, `Input lead raise: mean=<x.xx> max=<n> ticks`, over the clients' extra at the end of the run.

### Numbers

| Constant | Value | Source |
|---|---|---|
| `k_lead_raise_span_ticks` | 150 | 1.5 times the host's report window; engineering choice, checked by the measurement below |
| wait after a raise | `k_uplink_slack_window_ticks` | the host's window. `client` may not include `server`, so `lead_raising.hpp` has its own `k_lead_raise_settle_ticks = 100`; the coder adds a `static_assert` of equality in `tests/stress/stress_harness.cpp`, which sees both |
| `k_lead_lower_span_ticks` | 1000 | ten times the raise's evidence, so a line that is bad every few seconds keeps its lead |
| `k_lead_raise_max_ticks` | 4 | 40 ms of extra delay for others at most; checked by the measurement |

### Measurement, before the merge

The orchestrator or the coder runs it when the machine is free; not during planning. Four runs of 30 s, about 4 minutes with the builds:

`bazel run -c opt //tests/stress:stress_harness -- --map <absolute path of bazel-bin/maps/ubd_drop.map.ubd> --clients 32 --duration 30 --ping 60 --jitter J`

with J = 5 and J = 20, once on the base commit and once on the plan's branch. Output goes to `probes/net-lead-raise-1/` in the main checkout.

- **Sanity.** The base run at J = 5 gives a late share between 0.2 % and 0.8 % and slack p50 of 30 ms (0.39 % and 30 ms in the file above). If it does not, the machine is busy or the setup differs: no number counts, run again.
- **J = 5.** Expected: mean extra at most 1 tick, late share not above the base run's by more than 0.2 percentage points. If the mean is above 1 tick, the rule reacts to rare single delays, which it should not: set `k_lead_raise_span_ticks` to 200 and repeat both runs of the branch. If the mean is above 1 tick with 200 too, or the late share is too high, do not merge, and return the numbers to the planner.
- **J = 20.** Expected: late share at most three quarters of the base run's. If the base run's late share is below 1 %, use J = 30 instead for both. If it is below 1 % there too, or the branch's share is above three quarters of the base's, do not merge, and return the numbers to the planner.

The four result lines go into the commit message of step 4.

### Public API sketch

New leaf `src/unbound/client/lead_raising.{hpp,cpp}`, target `//src/unbound/client:lead_raising`, dependencies `:input_lead`, `:lead_shedding`, `//unbound/common:units`, `//unbound/kinematics:tuning`.

```cpp
/// \brief The most extra ticks of lead a client adds on reported late input.
inline constexpr std::int64_t k_lead_raise_max_ticks = 4;
/// \brief Snapshot ticks over which every report must be late before the lead rises.
/// \detail Longer than the host's report window, so one late datagram never raises it.
inline constexpr std::int64_t k_lead_raise_span_ticks = 150;
/// \brief Ticks after the raised target tick during which reports still describe the old lead.
inline constexpr std::int64_t k_lead_raise_settle_ticks = 100;
/// \brief Snapshot ticks over which every report must show room before the lead falls again.
inline constexpr std::int64_t k_lead_lower_span_ticks = 1000;

/// \brief The stamp lead with the extra ticks: `min(stamp_ticks + extra_ticks,
///   2 * k_lead_cap_ticks)`. Pure.
/// \pre `0 <= stamp_ticks <= 2 * k_lead_cap_ticks`, `0 <= extra_ticks`.
[[nodiscard]] std::int64_t raisedStampTicks(std::int64_t stamp_ticks, std::int64_t extra_ticks);

/// \brief Turns the host's uplink slack reports into extra ticks of input lead.
/// \detail The extra is always in 0..k_lead_raise_max_ticks and changes by one at a time. Plain
///   state, not thread-safe; one per joined session.
class LeadRaiser {
   public:
    /// \brief One applied snapshot: its tick, the client's predicted target tick, and the host's
    ///   report it carried (nullopt when it carried none). Returns whether the extra rose by one.
    /// \detail In this order:
    ///   1. A snapshot whose tick is not above the last observed one changes nothing: false.
    ///   2. After a raise, a snapshot before `target_tick + 1 tick + k_lead_raise_settle_ticks`
    ///      (target_tick as given at the raise) counts for nothing and starts both spans again.
    ///   3. A missing report starts both spans again.
    ///   4. A report below 0 starts the calm span again. When this snapshot is at least
    ///      k_lead_raise_span_ticks after the first of an unbroken run of reports below 0, and
    ///      the extra is below k_lead_raise_max_ticks, the extra rises by 1: true.
    ///   5. A report of at least k_lead_shed_min_slack_ticks starts the late span again. When this
    ///      snapshot is at least k_lead_lower_span_ticks after the first of an unbroken run of
    ///      such reports, and the extra is above 0, the extra falls by 1 and a new run starts
    ///      with this snapshot.
    ///   6. A report in between starts both spans again.
    ///   Only snapshot ticks count, not the number of snapshots.
    bool observe(TickPoint snapshot_tick, TickPoint target_tick,
                 std::optional<std::int64_t> uplink_slack_ticks);

    /// \brief The ticks to add to the stamp lead now.
    [[nodiscard]] std::int64_t extraTicks() const;

    /// \brief A new body on the same connection: both spans start again; the extra, the last
    ///   observed tick and a running wait after a raise stay.
    void restart();

    /// \brief Another connection or match: back to the state after construction.
    void reset();
};
```

`uplink_slack_ticks` is a `std::int8_t` in the header; it converts.

### Blast radius

`lead_raising.hpp` is new. No existing header changes except `tests/stress/stress_client.hpp` (one member; included by the harness and the stress test). `client_session.cpp` and `stress_client.cpp` are `.cpp` files. The coder confirms with `bazel query 'rdeps(//..., //src/unbound/client:lead_raising)' | wc -l` in step 2.

Size: 9 files (`lead_raising.{hpp,cpp}`, `client/BUILD.bazel`, `client_session.cpp`, `session/BUILD.bazel`, `stress_client.{hpp,cpp}`, `stress_harness.cpp`, `tests/stress/BUILD.bazel`), plus the issue file and two comment lines. Modules: client, session, the stress tool. About 45 coder turns.

### Derived data

None. No wire byte, snapshot version or kernel hash changes. Prediction stays exact: only the number of ticks predicted ahead changes.

### The issue file

`docs/issues/low-26-07-06-00-netcode-input-timing.md` stays, because item (a) is open. The orchestrator, who owns the file, deletes item (b), changes the title to "Sub-tick fire offsets", and rewrites the summary line and the "Where" line to item (a) only. The coder changes the title in the two code links that quote it: `src/unbound/net/messages.hpp` (`\todo ISSUE 26-07-06-00`) and `src/unbound/session/local_session.cpp`. `src/unbound/sync/latched_input_buffer.hpp` names only the id and stays.

## Acceptance criteria

1. Every use of the stamp lead in `client_session.cpp` for the target, the anchor and the headroom goes through `raisedStampTicks`.
2. `input_lead.{hpp,cpp}` and `lead_shedding.{hpp,cpp}` are unchanged.
3. The extra survives a respawn Welcome and is dropped by a reconnect, a map change and the start of a spectator delay.
4. A raise moves the real target by one tick, also when the target stood above the floor, unless the anchor's ceiling holds it.
5. No file under `src/unbound/server/` changes; in `src/unbound/net/` only the comment line in `messages.hpp`.
6. The commit message of step 4 holds the four measured lines and they satisfy the rules above.
7. The two code links read "Sub-tick fire offsets".

## Test contract

Feed `LeadRaiser` with snapshots 5 ticks apart unless said otherwise.

- **No raise:** reports of 0 for ever; late reports over one tick less than the span; late reports broken once by a report of 0, by one of 2, or by a missing one; one late datagram as the host reports it (late for `k_lead_raise_settle_ticks` ticks, then fine).
- **Raise:** late reports from the first snapshot to exactly the span: true once, extra 1. The same with uneven gaps between snapshots.
- **Wait:** late reports that go on: the next raise comes no earlier than the wait plus the span after the raised target tick. Late reports inside the wait alone never raise.
- **Bound:** late reports for ever: the extra reaches `k_lead_raise_max_ticks` and stays; `observe` returns false from then on.
- **Lower:** calm reports over the lower span: extra one less, one step per span, never below 0; one report of 1 in between starts the span again.
- **Repeated or older snapshot tick:** no effect, whatever its report.
- **`restart`:** the extra stays, a nearly full late span is forgotten. **`reset`:** extra 0; snapshots with lower ticks than before count again.
- **`raisedStampTicks`:** extra 0 is the identity; a sum below, at and above the cap; never below the stamp.
- **Closed loop:** a model in the test, a constant line delay longer than the stamp lead by 1 to `k_lead_raise_max_ticks` ticks, the report as the minimum over the host's window: reports become 0 or more after at most as many raises as ticks missing, and the extra then never changes direction more than once. Use `LeadShedder` in the same loop for one case.

**Smoke.** `runClientThread` against a real `GameHost` over a link like `DelayingChannel` in `client_session_test.cc` (50 ms each way, the host paced at one tick per 10 ms). From one second after the spawn on, the link holds every datagram whose first byte is `k_inputs` 40 ms longer than the others, and a held one does not block those behind it. Pings must not get the extra delay: with it the round-trip rule alone lifts the lead, and the test passes without this plan. In the first second of the extra delay most samples of `GameHost::takeJoinerInputTimings` are late. Within 15 s a window of 2 s has fewer than one late sample in ten, and the view's snapshots go on.

Must not be tested: the four constants as numbers, the log line, private state.

## Playtest steps

None new. P-NET-49 stays valid as written: a joiner on a line with 30 ms of jitter still has late input at times. Whether 10 to 40 ms more lead can be felt is not a question for a person at these sizes; the measurement decides.

## Sequencing

Each step builds and leaves the tree green.

1. The two base runs of the measurement on the untouched branch, if the orchestrator has not run them.
2. `lead_raising.{hpp,cpp}` with its BUILD target.
3. `client_session.cpp` with its dependency; the two issue links.
4. The stress client and the harness line; the two runs on the branch; the decision.

Can run beside `PLAN-net-peer-cap.md`; the two shared files (`stress_harness.cpp`, the comment in `messages.hpp`) are edited in different places and merge cleanly. Not in parallel with NR-3 or NR-4 (`client_session.cpp`). The measurement needs a slot in which nothing else builds.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [ ] Probe: the rule's gain is not measured yet. No probe may run while this is planned; the measurement with its sanity line and the decision for each outcome is part of the plan and gates the merge.
- [x] Playtest steps: none needed.
- [x] The issue ID exists; no "with tests" in coder steps.
- [x] No new dependency edge between modules; no include cycle.
- [x] Blast radius filled in from `grep`; no widely included header is edited apart from one comment line in `net/messages.hpp`.
- [x] Simulation invariants hold: the simulation is not touched.
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
