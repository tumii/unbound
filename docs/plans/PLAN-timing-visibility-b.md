# PLAN-timing-visibility-b: single-rounded input lead with a jitter margin from the measured round-trip variance

Status: ready
Pair: low (pure functions in one leaf header plus their two call sites; no sim, wire or threading change; every number and formula written down)
Backlog source: docs/reports/2026-12-11-netcode-feels-local.md §2 row `timing-visibility` ("single-rounded input lead, rttvar jitter margin, ... | wire: no | kernel hash: no"); docs/reports/2026-12-10-netcode-16v16-audit.md finding #14 ("fixed 2-tick jitter margin ... then an rttvar margin", `client/input_lead.hpp:16`) and plan F.
Concept sources: guidance/unbound - netcode.csv row `(user),local filter gets updated continuously with local input and as often as possible by server data`. No deviation or under-playtest file touches it.
Depends on: `PLAN-timing-visibility-a.md` merged first (its serve-log and stress lines measure this part; it also rewrites the `game_server.hpp:69-74` comment this part would otherwise falsify). Citations are read at a0a4c04; no file under `src/` or `tests/` changed from there to b6b9387.
Series order (feels-local netcode): timing-visibility-a, timing-visibility-b, wire-snapshot-a (any time before wire-snapshot-b), wire-transport-a, -b, -c, -d, wire-snapshot-b, actions-in-inputs-a, -b, -c, wire-renumber, lead-shedding. This plan is the second; no plan of the series runs in parallel with it.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

A joined client stamps its inputs far enough ahead that they reach the server before their tick.
Today that lead rounds half the round trip up twice (up to one tick, 10 ms, more than needed) and adds a fixed 2-tick jitter margin, so a jittery uplink coasts inputs and the player gets small corrections, while a clean link carries a tick of lead it does not need.
This part rounds the round trip once and sizes the margin from the measured round-trip variance (2·rttvar, clamped to 2-6 ticks: the developer's decision, landing now, before `lead-shedding`), and it puts the whole lead rule (the stamp, the margin and the target anchoring) in `client/input_lead.hpp` as the one definition `lead-shedding` builds on.

## Scope

- In:
  - `client/input_lead.hpp/.cpp`: `RoundTripNs` and `nextRoundTripNs` (smoothed round trip and its mean deviation, in ns), `leadMarginTicks`, a single-rounded `stampTicksAfterSnapshot`, and `anchoredLeadTargetNs` (today's inline clamp at `client_session.cpp:608-609`, with `k_max_lead_ticks` moved from `client_session.cpp:462`). `nextRttEwmaNs`, `snapshotAgeTicks` and `inputLeadTicks` are removed; `k_lead_margin_ticks` becomes `k_min_lead_margin_ticks`.
  - `session/client_session.cpp/.hpp`: the round trip held as `std::optional<RoundTripNs>`, the new stamp, the anchor through `anchoredLeadTargetNs`; the displayed ping and the reconstructor's round trip keep reading the smoothed round trip.
  - `session/joiner_link.hpp`: the early-resend schedule's `static_assert` and Doxygen name `k_min_lead_margin_ticks`.
  - `tests/stress/stress_client.cpp/.hpp`: the same round trip and stamp.
- Out (non-goals and follow-ups):
  - Shedding a lead that a spike raised (`lead-shedding`, S6): the target still only ratchets up within a life, as today.
  - Any server-reported value steering the lead (issue 26-07-06-00 (b), `actions-in-inputs` + `lead-shedding`).
  - Local play's simulated-ping lead (`local_session.cpp:195-196`, `client_lead_ticks = latency_ticks + 1`): unchanged.
  - The ping cadence (500 ms) and the reliable stream's own tick-based estimator (`net/reliable_stream`), which keeps its ping samples.
  - Links above 400 ms round trip (a broken link by the developer's S8 call: "Above about 360 ms ... postponed").

## Current state

- `src/unbound/client/input_lead.hpp:14-20`: `k_initial_lead_ticks = 6`, `k_lead_margin_ticks = 2`, `k_min_lead_ticks = 2`, `k_lead_cap_ticks = 20` ("200 ms one-way: beyond it the link is broken").
- `input_lead.cpp:11-30`: `nextRttEwmaNs` (first sample, then `0.875·ewma + 0.125·sample`); `snapshotAgeTicks = ceil(int64(ewma)/2 / tick)`; `inputLeadTicks = clamp(age + 2, 2, 20)`; `stampTicksAfterSnapshot = age + inputLeadTicks`, 6 before the first sample. So the stamp is `2·ceil(r/2) + 2` ticks (r the round trip in ticks) below the cap: the half round trip is rounded up twice, which adds one tick over `ceil(r) + 2` whenever `ceil(r/2)·2 > ceil(r)` (for example 105 ms: 14 ticks where 13 cover it with the same margin). Above 40 ticks of round trip the stamp is `ceil(r/2) + 20`, short of the round trip.
- Outside the target only `stampTicksAfterSnapshot` and `nextRttEwmaNs` are used: `session/client_session.cpp:464-465, 936-937`, `tests/stress/stress_client.cpp:57, 548`. `snapshotAgeTicks` and `inputLeadTicks` are used only by `input_lead_test.cc`.
- `client_session.cpp:453-467`: `k_max_lead_ticks = 30` ("runaway clamp (stall/drift)"), `stamp_ticks`, `rtt_ewma_ns = -1.0`, `target_ns = tick + stamp·tick`.
- `client_session.cpp:605-609`: at each applied snapshot `target_ns = clamp(target_ns, snapshot_ns + stamp·tick, snapshot_ns + max(stamp, 30)·tick)`.
- `client_session.cpp:790`: at each adopted Welcome (join, spawn, reconnect, map change) `target_ns = world_ns + stamp·tick`.
- `client_session.cpp:1251`: `target_ns += k_tick_ns` once per loop iteration (10 ms pacing). Together with the floor clamp this is the ratchet S6 names: a raised stamp raises the target, a lowered stamp never lowers it until the next Welcome.
- `client_session.cpp:926-941` `k_pong`: the sample feeds `reliable.addRttSample(pingRttTicks(sample_ns))`, `nextRttEwmaNs`, the stamp, `session_view.setPing(rtt_ewma_ns / 1e6)` and `remote_reconstructor.setRoundTrip`; `:771-773` re-feeds the reconstructor its round trip when it is rebuilt.
- `client_session.hpp:45-52` documents the stamp as `stampTicksAfterSnapshot(<the smoothed round trip of the 500 ms pings>)`.
- `session/joiner_link.hpp:80-108`: `k_joined_client_early_resend_offsets` (last offset 23) with `static_assert(... back() == k_action_late_window_ticks + k_lead_margin_ticks + 1)` and a Doxygen that names "the effective lead margin (nominally k_lead_margin_ticks, in practice 1 to k_lead_margin_ticks + 2)".
- `tests/stress/stress_client.hpp:139, 195` and `.cpp:57, 548`: `m_rtt_ewma_ns` and the stamp in `buildInput`.
- `session/client_session_test.cc:2016-2106` `ClientInputLeadSmokeTest.JoinerControlsArriveOnTimeBehindAFiftyMsEachWayLink`: at least 80 % of 200 measured ticks apply the joiner's controls stamped for that tick.

## Design

### The lead rule (all in `client/input_lead.hpp`)

Round trip: `RoundTripNs{srtt_ns, rttvar_ns}` from the 500 ms pings, `nullopt` until the first sample.

- First sample s: `{s, 0}`. A margin, unlike a retransmission timeout, starts at its floor; the first sample shows no spread yet. (RFC 6298's `s/2` start would put every fresh client at the margin cap for its first three seconds, and the ratchet would keep that lead for the first life.)
- Each later sample s: `rttvar = 0.75·rttvar + 0.25·|srtt − s|` (with the old srtt), then `srtt = 0.875·srtt + 0.125·s`. srtt is exactly today's EWMA, so the displayed ping and the reconstructor's round trip do not change.

Margin: `leadMarginTicks = clamp(ceil(2·rttvar / tick), k_min_lead_margin_ticks, k_max_lead_margin_ticks)` = `clamp(⌈2·rttvar / 10 ms⌉, 2, 6)`, computed on integers: `(2·int64(rttvar_ns) + tick − 1) / tick`.

Stamp: `stampTicksAfterSnapshot = min(⌈srtt / tick⌉ + leadMarginTicks, 2·k_lead_cap_ticks)`, with `⌈srtt / tick⌉ = (int64(srtt_ns) + tick − 1) / tick`; `k_initial_lead_ticks` (6) before the first sample. One rounding of the whole round trip.

Anchor: `anchoredLeadTargetNs(target, snapshot, stamp) = clamp(target, snapshot + stamp·tick, snapshot + max(stamp, k_max_lead_ticks)·tick)`, exactly today's clamp; `client_session.cpp` calls it at each applied snapshot.

Definitions `lead-shedding` uses (stated in the header's `\file` block):
- **stamp lead**: `stampTicksAfterSnapshot(round_trip)`, the least number of ticks the predicted tick leads the newest applied snapshot's tick (the anchor's floor);
- **actual lead**: `(target_ns − newest applied snapshot ns) / tick` right after the anchor; at least the stamp lead;
- **excess lead**: actual minus stamp lead, the only part shedding may remove; the uplink slack that permits it is part a's `inputArrivalSlackTicks`.

### Why these numbers

- Factor 2 on rttvar: rttvar is the mean deviation of the whole round trip; the margin has to cover only the uplink half (the anchor already takes the earliest-arriving snapshot, so downlink jitter adds lead rather than lateness). For a normal uplink jitter σ per direction, the round trip's mean deviation is about `0.8·√2·σ ≈ 1.13σ`, so `2·rttvar ≈ 2.3σ` of uplink spread; with jitter on the uplink alone, rttvar is about `0.8σ` and `2·rttvar ≈ 1.6σ`. Those are per-sample bounds; the anchor's ratchet keeps the largest stamp of a life, so the late share is lower (model below). Decided by the developer (factor 2, cap 6, landing now).
- Floor 2: today's `k_lead_margin_ticks`; on a clean link (rttvar under 10 ms) the margin is exactly today's, and only the double rounding goes.
- Cap 6 ticks (60 ms): `2·rttvar` reaches it just above rttvar 25 ms (25 ms gives 5; a link whose round trip swings by about ±30 ms); past that more margin costs every knock correction and remote extrapolation more than the coasts it saves. Decided by the developer.
- Model (a Python Monte Carlo of the client loop: 500 ms pings, 20 Hz snapshots, the anchor ratchet, one 60 s life, 8 seeds; not run on the built tree), share of input datagrams late (slack below 0), today → this part: P-NET-56's `netem delay 40ms 30ms distribution normal` on the uplink, LAN downlink: 3.7 % → 0.7 % (stamp 4-10 → 4-13 ticks over a life); normal σ 15 ms on the uplink only: 0.24 % → 0.08 %; normal σ 15 ms both ways or the stress harness's uniform `--jitter 10` / `--jitter 30` at 100 ms ping: unchanged at 0.1-0.2 % (startup only); clean links: unchanged, the stamp one tick lower where the double rounding added one. Ticks coasted (no copy of the tick's control in time, the 8-deep redundancy included) stay under 0.05 % in every case, before and after. Information, not a contract: part a's serve-log and stress lines measure the real effect after merge.
- Stamp cap `2·k_lead_cap_ticks` = 40 ticks: today's stamp at the cap edge (`r = 40` ticks gives `20 + 20`). The full margin now holds while `⌈r⌉ + margin <= 40`, so up to 380 ms with margin 2 and 340 ms with margin 6 (today: 360 ms with margin 2); the stamp still covers the round trip up to 400 ms. Above 400 ms the stamp stays 40 where today's grew as `⌈r/2⌉ + 20`; both leave every input late (a broken link).

Worked values (rttvar under 10 ms, so margin 2): 100 ms → 12 ticks (today 12); 105 ms → 13 (today 14); 150 ms → 17 (today 18); 0 ms → 2 (today 2); 1 ms → 3 (today 4). At 100 ms with rttvar 20 ms: margin 4, stamp 14.
A C++ reference of this rule run on the built tree (`probes/lead-shedding-1/`, BASE b6b9387) gives 13 for 105 ms, 14 for {100 ms, 20 ms} and 8 for 60 ms, and its srtt equals today's `nextRttEwmaNs` over 8 samples; the same run gives today's stamp 8 for 60 ms and 14 for 105 ms.

### Interplay with the ratchet (until `lead-shedding` lands)

The anchor only ratchets the target up within a life (Current state), and the margin now follows rttvar, which moves faster than srtt: one jitter burst can raise the stamp by up to 4 ticks (margin 2 → 6), and that lead stays until the next adopted Welcome (the next spawn). That is today's spike behaviour with a larger step; `lead-shedding` removes it. The developer accepted it for the interval until `lead-shedding` lands; no playtest build goes out before the series has merged.

Facts `lead-shedding` recomputes its shed durations from (it owns those figures): once the samples are steady again, rttvar shrinks by the factor 0.75 per 500 ms ping sample plus a quarter of srtt's remaining error (to half in about 1.2 s when srtt has settled), srtt's error by 0.875 per sample (to half in about 2.6 s), so after a spike the margin falls back first and the round-trip part later; the stamp lead can exceed `k_max_lead_ticks` (up to `2·k_lead_cap_ticks` = 40), and `anchoredLeadTargetNs` then pins floor and ceiling together at the stamp lead.

### Early-resend schedule (`joiner_link.hpp`)

The `static_assert` becomes `k_action_late_window_ticks + k_min_lead_margin_ticks + 1` (still 23). The Doxygen's "effective lead margin m (nominally k_lead_margin_ticks, in practice 1 to k_lead_margin_ticks + 2)" becomes "(at least k_min_lead_margin_ticks − 1 in practice; larger on a jittery link)", and its guarantee is restated: for every m from 1 to `k_min_lead_margin_ticks + 2` the contiguous tail keeps every burst that is accepted late today accepted; a larger margin only makes every copy arrive earlier. The single rounding lowers the effective margin's upper end (`stamp − r` now lies in `[margin, margin + 1)` ticks, today `[margin, margin + 2)`), never its lower end, so the guarantee's range still holds.

### Constraints

- No wire change; `game_version.hpp` untouched; kernel identity hash unchanged (no physics or `stepWorld` change). Builds before and after this part interoperate (the lead is the client's own choice; the server accepts any tag within `k_max_authored_lead_ticks`). No plan of the series cuts a game-version row; the orchestrator cuts one after `PLAN-wire-renumber`, per `docs/ORCHESTRATION.md` "Game version cut".
- Threads: unchanged; everything stays on the session thread and the stress client's own thread.
- Dependencies: `//src/unbound/client:input_lead` keeps `//unbound/kinematics:tuning` and adds the standard `<optional>` only; no new edge.

### Public API sketch

`src/unbound/client/input_lead.hpp` (replaces the declarations at `:12-50`):

```cpp
/// \file
/// How far ahead of the newest server snapshot a networked client stamps its inputs, and the
/// smoothed round trip that rule follows. Shared by the app session and the stress client.
/// Terms: the stamp lead is stampTicksAfterSnapshot(round trip), the least number of ticks the
/// predicted tick leads the newest applied snapshot's tick; the actual lead is the predicted
/// target's distance to that snapshot after anchoredLeadTargetNs, never below the stamp lead.

/// \brief The stamp lead, in ticks, before the first round-trip sample.
inline constexpr std::int64_t k_initial_lead_ticks = 6;
/// \brief The smallest jitter margin, in ticks, added to the round trip.
inline constexpr std::int64_t k_min_lead_margin_ticks = 2;
/// \brief The largest jitter margin, in ticks.
inline constexpr std::int64_t k_max_lead_margin_ticks = 6;
/// \brief The largest lead over the server's tick, in ticks (200 ms one-way: beyond it the link
///   is broken); the stamp lead is capped at twice this.
inline constexpr std::int64_t k_lead_cap_ticks = 20;
/// \brief The actual lead never exceeds max(stamp lead, this), in ticks (runaway clamp against a
///   stall or clock drift).
inline constexpr std::int64_t k_max_lead_ticks = 30;

/// \brief A smoothed round trip and its smoothed mean deviation, in ns.
struct RoundTripNs {
    double srtt_ns = 0.0;
    double rttvar_ns = 0.0;
};

/// \brief The round trip after one more sample: `{sample, 0}` for the first (`previous` empty);
///   otherwise `rttvar = 0.75·rttvar + 0.25·|srtt − sample|` with the previous srtt, then
///   `srtt = 0.875·srtt + 0.125·sample`. Pure.
/// \pre `sample_ns >= 0`; `previous`, when set, holds finite values in [0, 1e18].
[[nodiscard]] RoundTripNs nextRoundTripNs(std::optional<RoundTripNs> previous,
                                          std::int64_t sample_ns);

/// \brief The jitter margin in ticks: `(2·int64(rttvar_ns) + k_physics_tick_ns − 1) /
///   k_physics_tick_ns` clamped to [k_min_lead_margin_ticks, k_max_lead_margin_ticks]. Pure.
/// \pre `round_trip.rttvar_ns` is finite and in [0, 1e18].
/// \detail Non-decreasing in rttvar. rttvar = half a tick gives 1 before the clamp, one tick
///   gives 2, one tick plus 1 ns gives 3.
[[nodiscard]] std::int64_t leadMarginTicks(RoundTripNs round_trip);

/// \brief The stamp lead in ticks: k_initial_lead_ticks while `round_trip` is empty; otherwise
///   `min((int64(srtt_ns) + k_physics_tick_ns − 1) / k_physics_tick_ns +
///   leadMarginTicks(round_trip), 2·k_lead_cap_ticks)`. Pure.
/// \pre `round_trip`, when set, holds finite values in [0, 1e18].
/// \detail The condition it serves: the server applies controls stamped T only when they arrive
///   before it produces T; the snapshot is about half a round trip old on arrival and the input
///   needs about the other half. Let r = int64(srtt_ns). The result lies in
///   [k_min_lead_margin_ticks, 2·k_lead_cap_ticks]. Whenever the uncapped value is at most
///   2·k_lead_cap_ticks, the result times k_physics_tick_ns is at least
///   `r + leadMarginTicks(round_trip) · k_physics_tick_ns`; while r is at most
///   2·k_lead_cap_ticks ticks it is at least r; above that it falls short (a broken link).
///   Non-decreasing in srtt and in rttvar. The round trip is rounded up to whole ticks once:
///   srtt = k ticks exactly with rttvar 0 gives k + 2; k ticks plus 1 ns gives k + 3.
[[nodiscard]] std::int64_t stampTicksAfterSnapshot(std::optional<RoundTripNs> round_trip);

/// \brief The predicted target after a snapshot of `snapshot_ns` is applied:
///   `clamp(target_ns, snapshot_ns + stamp_ticks·tick, snapshot_ns + max(stamp_ticks,
///   k_max_lead_ticks)·tick)`, tick = k_physics_tick_ns. Pure.
/// \pre `stamp_ticks >= 0`; `snapshot_ns` and `target_ns` are at most 2^62.
/// \detail A target below the floor is raised to it (the lead grows at once); one above the
///   ceiling is lowered to it (a stall or drift); anything between is kept, so a stamp lead that
///   fell does not lower the actual lead.
[[nodiscard]] std::int64_t anchoredLeadTargetNs(std::int64_t target_ns, std::int64_t snapshot_ns,
                                                std::int64_t stamp_ticks);
```

`session/client_session.hpp:45-47`: "leads the newest applied snapshot's tick by at least `stampTicksAfterSnapshot(<the round trip of the 500 ms pings, nextRoundTripNs>)` (client/input_lead.hpp), set at each adopted Welcome and anchored at each applied snapshot (anchoredLeadTargetNs)". The rest of that paragraph stays.

`tests/stress/stress_client.hpp:139`: "plus `stampTicksAfterSnapshot(m_round_trip)`"; member `std::optional<RoundTripNs> m_round_trip;` replaces `m_rtt_ewma_ns`.

### Blast radius

Transitive counts are `bazel query 'rdeps(//..., <target>)' | wc -l` on main at a0a4c04 (the target itself included; the tree has 1876 targets):

| Header | Target | rdeps | Note |
|---|---|---|---|
| `client/input_lead.hpp` | `//src/unbound/client:input_lead` | 17 | direct: `session:joiner_link`, `session:client_session`, `tests/stress:stress_client`, `client:input_lead_test`; transitively the app and both binaries |
| `session/joiner_link.hpp` | `//src/unbound/session:joiner_link` | 15 | comment and `static_assert` only |
| `session/client_session.hpp` | `//src/unbound/session:client_session` | 9 | Doxygen only |
| `tests/stress/stress_client.hpp` | `//tests/stress:stress_client` | 3 | one member |

Size: 8 files (`input_lead.hpp/.cpp`, `input_lead_test.cc` cases removed, `client_session.cpp/.hpp`, `joiner_link.hpp`, `stress_client.cpp/.hpp`), modules client and session plus the stress tool; about 30-50 coder turns.

### Derived data

- Kernel identity hash, snapshot format, wire, `game_version.hpp`: unchanged.
- `docs/status/network.md` (the lead sentence) and the MAP `client` entry (`input_lead.hpp`: "`nextRttEwmaNs`, `inputLeadTicks`") are rewritten by the orchestrator at merge.
- Relation that must keep holding: the early-resend tail (`joiner_link.hpp:92-108`), margin today 2 at the floor, unchanged by this plan (both `static_assert`s compile with the renamed constant).

## Acceptance criteria

1. `input_lead.hpp` declares exactly the sketch's constants, `RoundTripNs`, `nextRoundTripNs`, `leadMarginTicks`, `stampTicksAfterSnapshot(std::optional<RoundTripNs>)` and `anchoredLeadTargetNs` with their Doxygen; `nextRttEwmaNs`, `snapshotAgeTicks`, `inputLeadTicks`, `k_lead_margin_ticks` and `k_min_lead_ticks` no longer exist anywhere in `src/` or `tests/`.
2. `client_session.cpp` holds the round trip as `std::optional<RoundTripNs>`, computes the stamp only through `stampTicksAfterSnapshot`, anchors only through `anchoredLeadTargetNs`, and declares no `k_max_lead_ticks` of its own.
3. `setPing` and `setRoundTrip` receive the round trip's `srtt_ns` (the same values the EWMA gave).
4. `stress_client` stamps through `stampTicksAfterSnapshot(m_round_trip)` fed by `nextRoundTripNs`.
5. `joiner_link.hpp`'s `static_assert` names `k_min_lead_margin_ticks` and its Doxygen reads as in Design "Early-resend schedule".
6. The existing assertions of `ClientInputLeadSmokeTest.JoinerControlsArriveOnTimeBehindAFiftyMsEachWayLink` pass unchanged (the tester extends the test, see Test contract "Smoke").
7. No file under `src/unbound/server/`, `src/unbound/net/`, `src/unbound/physics/` or `unbound/common/game_version.hpp` changes.
8. `python3 scripts/unused_deps.py --check`, `scripts/dependency-graph.sh --check` and `python3 scripts/check_docs_refs.py --check` pass.

## Test contract

`nextRoundTripNs`:
- Empty previous, sample s (0, one tick, 1e9 ns) → `{s, 0}`.
- `{a, v}` and sample s → srtt `0.875a + 0.125s`, rttvar `0.75v + 0.25|a − s|` (with a, not the new srtt): e.g. `{100 ms, 0}` and 140 ms → `{105 ms, 10 ms}`.
- A constant sample is a fixed point of srtt and drives rttvar toward 0 (strictly decreasing while above 0).

`leadMarginTicks`:
- rttvar 0 → 2; 5 ms → 2 (1 before the clamp); 10 ms → 2; 10 ms + 1 ns → 3; 25 ms → 5; 25 ms + 1 ns → 6; 30 ms → 6; 1e18 → 6.
- Non-decreasing over a sweep of rttvar.

`stampTicksAfterSnapshot`:
- nullopt → `k_initial_lead_ticks`.
- rttvar 0: srtt 0 → 2; 1 ns → 3; k ticks → k + 2 and k ticks + 1 ns → k + 3 for k in {1, 10, 37}; 38 ticks → 40; 38 ticks + 1 ns → 40; 1e18 → 40.
- rttvar 20 ms (margin 4): srtt 100 ms → 14; 36 ticks → 40; 35 ticks + 1 ns → 40.
- Relations over a sweep of (srtt, rttvar): result in [k_min_lead_margin_ticks, 2·k_lead_cap_ticks]; non-decreasing in each argument; result·tick ≥ int64(srtt) + leadMarginTicks·tick whenever the uncapped value is at most 2·k_lead_cap_ticks; result·tick ≥ int64(srtt) while int64(srtt) ≤ 2·k_lead_cap_ticks·tick.

`anchoredLeadTargetNs` (snapshot S, stamp s):
- target below `S + s·tick` → the floor; at the floor → unchanged; 1 ns below → the floor.
- target between floor and ceiling → unchanged.
- target above `S + max(s, k_max_lead_ticks)·tick` → the ceiling; 1 ns above → the ceiling; s above k_max_lead_ticks → floor and ceiling coincide at `S + s·tick`.
- Precondition violations (negative stamp, out-of-range inputs) are undefined; do not test them.

Smoke: the existing `ClientInputLeadSmokeTest` (a real `runClientThread` joined to a real `GameHost` behind 50 ms each way) stays the end-to-end check; extend it to read part a's `GameHost::takeJoinerInputTimings()` once at the start and once at the end of the measured window and assert that the joiner's second window has `slack.count > 0` and a slack p50 (`slackPercentileTicks(..., 0.5)`) of at least 0.

Do not test: the exact factor 2 or the cap 6 beyond the documented boundary rows (tuning that a playtest may move: tests name the constants, not literals, wherever the contract is "clamped to [k_min_lead_margin_ticks, k_max_lead_margin_ticks]"); the reconstructor's or the HUD's use of srtt; the stress client.

## Playtest steps

No new step. P-NET-56 "Late impulses under jitter" (jitter rule `netem delay 40ms 30ms distribution normal`) stays the feel check for this part, and part a's P-NET-49 sub-step "Late input is named" reads the result on the server. Both are absolute already; this part supersedes no step. The numeric before/after comparison is the model in Design "Why these numbers" and, after merge, part a's serve-log and stress lines, not a playtest.

## Sequencing

1. `input_lead.hpp/.cpp`: the new constants, `RoundTripNs`, the four functions; delete the removed functions and constants; delete the cases of `input_lead_test.cc` that call removed functions (the new cases are the tester's).
2. `client_session.cpp/.hpp`: the optional round trip, the pong path, the stamp, `anchoredLeadTargetNs` at `:608`, the Welcome path at `:790` (unchanged formula, new stamp), the Doxygen; delete the local `k_max_lead_ticks`.
3. `joiner_link.hpp`: rename in the `static_assert` and the Doxygen.
4. `stress_client.cpp/.hpp`: the member and both call sites.

Step 1 alone does not build the session or the stress client (removed names), so steps 1-4 land as one commit; `bazel build //...` is run after step 4, before that commit. A coder stopped before it leaves `main`'s tree untouched. Later plans of the series edit several of this part's files (among them `client_session.cpp`, `joiner_link.hpp` and `stress_client.cpp/.hpp`); all of them start after this part merged.

## Open questions

None. The margin (2·rttvar clamped to 2-6 ticks, landing now, before `lead-shedding`) was decided by the developer.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers (worked values above).
- [x] Every "Current state" claim is cited from code read for this plan.
- [x] Probe/measurement: the factor and cap are the developer's decision; their effect is modelled in Design (Monte Carlo) and read after merge from part a's lines; the worked stamp values match a reference run on the built tree (`probes/lead-shedding-1/`). No geometry or search premise needs a further probe; `rdeps` counts measured on a0a4c04.
- [x] Playtest steps hold only what a human must see; none added, none superseded.
- [x] Playtest and issue IDs exist; no scene shots; no "with tests" in coder steps.
- [x] No new dependency edge; no include cycle.
- [x] Blast radius measured with `bazel query rdeps`; 8 files.
- [x] Simulation invariants hold (no `stepWorld` change).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
