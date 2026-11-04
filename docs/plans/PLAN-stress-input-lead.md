# PLAN-stress-input-lead: the stress client leads its inputs by the real client's round-trip rule

Status: ready
Pair: low
Backlog source: issue `low-26-11-04-06-stress-latency-idles-agents.md` (this plan closes it). Developer, session 11-04h: "1, then 5, then 2".
Concept sources: none (measurement tooling; the real client's rule is unchanged).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

With `--ping 60 --jitter 10` the stress harness's agents barely move:
- agent entries 6 to 7 B instead of about 32 B;
- no deaths;
- server out about 5 MB instead of about 20 MB.

The stress client stamps its controls a fixed 3 ticks (30 ms) ahead of the last server tick it saw. With 30 ms or more of one-way delay they arrive after their tick and the server drops them.

The real client is not affected: it leads by half its smoothed round trip plus 2 ticks, clamped to [2, 20] ticks. This plan moves that rule into one shared leaf, has the session use it unchanged and has the stress client use it too. Latency runs then stand for a real loaded server.

## Scope

- In:
  - `//src/unbound/client:input_lead`: the lead constants, `nextRttEwmaNs` and `inputLeadTicks`;
  - the session's network path using them, with identical behaviour;
  - the stress client measuring its smoothed round trip from pongs and stamping with `inputLeadTicks`;
  - closing the issue;
  - latency probe runs.
- Out:
  - the session's runaway clamp (`k_max_lead_ticks = 30`) and lead resync;
  - the local in-process path's fixed lead (`session.cpp:1348`);
  - any change to the real client's numbers.

## Current state

- Session network path (`src/unbound/app/session.cpp`):
  - `k_initial_lead_ticks = 6` (until the first pong);
  - `k_lead_margin_ticks = 2`, `k_min_lead_ticks = 2`, `k_lead_cap_ticks = 20` (`:2687-2690`);
  - `rtt_ewma_ns` starts at −1;
  - on each pong (`:3095-3110`): `sample = now − stamp`; for a non-negative sample, `ewma = ewma < 0 ? sample : ewma·0.875 + sample·0.125`, then `lead = clamp(ceil((ewma/2) / tick) + 2, 2, 20)` (computed as `(ewma_i64 / 2 + tick − 1) / tick`).
- Stress client (`tests/stress/stress_client.cpp`):
  - `k_input_lead_ticks = 3` with the ISSUE link (`:24-25`);
  - `buildInput` stamps `m_server_tick_ns + (ticks_since_sync + 3) · tick` (`:51-55`);
  - pongs feed only the average and maximum round-trip metrics (`:539-549`);
  - it depends on `//src/unbound/client:game_client` already (`tests/stress/BUILD.bazel:29`).
- net-9 probe (`generated/net9-probe/e-32-ping-only.txt`): the broken behaviour above.
- net-15 lossless 32-client run (`c74104c`, run a): server out 19.8 MB, Budget 8.7 %.
- net-11: public agent entry 32.1 B at 32 clients.

## Design

### Shared rule (`src/unbound/client/input_lead.hpp/.cpp`)

A new leaf target `//src/unbound/client:input_lead`, no deps:
- the four constants, moved from `session.cpp` with the same values;
- `nextRttEwmaNs(ewma_ns, sample_ns)`: `sample_ns` when `ewma_ns < 0`, else `ewma_ns · 0.875 + sample_ns · 0.125`;
- `inputLeadTicks(ewma_ns)`: `k_initial_lead_ticks` while `ewma_ns < 0`, else `clamp((static_cast<std::int64_t>(ewma_ns) / 2 + tick_ns − 1) / tick_ns + k_lead_margin_ticks, k_min_lead_ticks, k_lead_cap_ticks)` with `tick_ns = k_physics_tick_ns`.

Dependency rules allow `client -> kinematics` for the tick (`scripts/dependency_rules.txt:441`), so the leaf's dep is `//unbound/kinematics:tuning`.

### Session

The session uses the leaf's constants and functions in place of its own (`:2687-2694`, `:3100-3110`). Same values and formulas, so the same lead on every pong.

### Stress client

- Gains `double m_rtt_ewma_ns = -1.0`.
- On every pong with a non-negative sample, it updates it through `nextRttEwmaNs`. The metrics stay as they are.
- `buildInput` stamps with `inputLeadTicks(m_rtt_ewma_ns)` instead of 3.
- The ISSUE link and `k_input_lead_ticks` go.

### Public API sketch

`src/unbound/client/input_lead.hpp`:

```cpp
/// \brief Ticks a networked client leads its inputs by until its first round-trip sample.
inline constexpr std::int64_t k_initial_lead_ticks = 6;
/// \brief Jitter margin, in ticks, over half the round trip.
inline constexpr std::int64_t k_lead_margin_ticks = 2;
/// \brief The smallest lead in ticks.
inline constexpr std::int64_t k_min_lead_ticks = 2;
/// \brief The largest lead in ticks (200 ms one-way: beyond it the link is broken).
inline constexpr std::int64_t k_lead_cap_ticks = 20;

/// \brief The smoothed round trip after one sample: `sample_ns` when `ewma_ns < 0` (no sample
///   yet), else `ewma_ns * 0.875 + sample_ns * 0.125`. Pure.
/// \pre sample_ns >= 0.
[[nodiscard]] double nextRttEwmaNs(double ewma_ns, std::int64_t sample_ns);

/// \brief How many ticks ahead of the newest server tick a client stamps its inputs:
///   k_initial_lead_ticks while `ewma_ns < 0`; otherwise half the smoothed round trip rounded up
///   to whole ticks (`(int64(ewma_ns) / 2 + k_physics_tick_ns - 1) / k_physics_tick_ns`), plus
///   k_lead_margin_ticks, clamped to [k_min_lead_ticks, k_lead_cap_ticks]. Pure.
[[nodiscard]] std::int64_t inputLeadTicks(double ewma_ns);
```

### Blast radius

| Header | Target | Dependents |
|---|---|---|
| `src/unbound/client/input_lead.hpp` | new | new |

`session.cpp` and `stress_client.cpp` are `.cpp` files.

Size:
- files: 6 (`input_lead.hpp/.cpp`, `src/unbound/client/BUILD.bazel`, `session.cpp`, `stress_client.cpp/.hpp`), plus the BUILD deps of app and stress;
- modules: 3 (client, app, tests/stress), each a small edit;
- about 30 to 40 coder turns.

### Derived data

None. STATUS: the stress harness's latency runs are usable. MAP: the client entry names `input_lead`.

## Acceptance criteria

1. `input_lead.hpp` exists as sketched, and the session uses it with no other change to its lead behaviour.
2. The stress client stamps with `inputLeadTicks` of its smoothed round trip. `grep -rn "26-11-04-06\|k_input_lead_ticks" src tests` is empty, and the issue file is deleted.
3. A commit message on the branch holds three runs of `bazel-bin/tests/stress/stress_harness --map bazel-bin/maps/drop.fpsmap --duration 15`, built with `bazel build //...` with nothing else building:
   - (c) `--clients 32 --ping 60 --jitter 10 --tally`;
   - (d) `--clients 32 --ping 60 --jitter 10 --loss 5 --tally`;
   - (e) `--clients 64 --ping 60 --jitter 10`.

   For each: the "Budget", "Server bandwidth", "Clients … Total deaths … Worst RTT", "Snapshot parts", "Snapshot gaps" and (c, d) "Agent entries" lines. Required:
   - c and d: public entry mean at least 25 B (net-11 lossless 32.1 B, against 6 to 7 B broken);
   - c and d: server out at least 15 MB (19.8 MB lossless, against about 5 MB broken);
   - c and d: total deaths at least 1;
   - c and d: Worst RTT at least 60 ms;
   - e: reported.
4. `tools/run_tests.sh` and the three merge-gate scripts pass.

## Test contract

**`nextRttEwmaNs`**
- With `ewma_ns` −1 it returns the sample.
- With 80 ms and a 40 ms sample, 75 ms.
- A constant sample is a fixed point.

**`inputLeadTicks`**
- −1 gives `k_initial_lead_ticks`.
- 0 gives `k_min_lead_ticks` (0 + margin 2).
- 60 ms gives 3 + 2 = 5.
- 61 ms gives 4 + 2 = 6: half is 30.5 ms, rounded up to 4 ticks.
- 1 s gives `k_lead_cap_ticks`.
- Monotonic over a sweep from 0 to 1 s.

**Stress client (`stress_test.cc`).** A two-client run through `LinkConditions{ping_ms = 100}` (net-9's conditioner): after warm-up, the server's applied controls are not late. The observable is that agents move: a client's agent position changes by more than 1 m over 300 ticks.

**Must not be tested:** the session's internals.

## Playtest steps

None.

## Sequencing

1. **`input_lead`** target and the session switched to it. Run `tools/run_tests.sh`, commit.
2. **Stress client** smoothing and stamping; issue file and link. Run `bazel test //tests/stress/...`, commit.
3. **Probe:** runs c, d and e in an empty commit "stress: latency probe with adaptive lead".

Disjoint from the queued plans except for `session.cpp`, which net-18, net-20, net-21 and the spawn-reservation plan edit in other places; the orchestrator merges `main` into the later branch.

## Open questions

None.

## Ready checklist (planner)

- [x] Every declaration in the API sketch has `\brief`; `\pre` where real.
- [x] Numbers from `session.cpp` (moved, not changed) and the net-9, net-11 and net-15 probes.
- [x] "Current state" cited from `session.cpp` and `stress_client.cpp` read for this plan.
- [x] No geometry premise.
- [x] The issue exists; no "with tests" in coder steps.
- [x] New edge `client:input_lead -> kinematics:tuning` (`client -> kinematics` allowed).
- [x] Blast radius filled in; small.
- [x] No sim change.
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
