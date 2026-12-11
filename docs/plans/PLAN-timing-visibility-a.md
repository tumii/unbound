# PLAN-timing-visibility-a: per-player late-input counters and uplink slack in the serve log

Status: ready
Pair: normal (GameHost and GameServer edits with several new test classes; no sim, wire or threading change, but two widely included headers and a cross-module log contract)
Backlog source: docs/reports/2026-12-11-netcode-feels-local.md §2 row `timing-visibility` ("single-rounded input lead, rttvar jitter margin, per-player late-input counters in the serve log | wire: no | kernel hash: no"); docs/reports/2026-12-10-netcode-16v16-audit.md finding #14 ("fixed 2-tick jitter margin, late controls coast silently, the late counter is global and unused ... Per-agent late counters logged on the host, then an rttvar margin") and plan F ("late input is visible").
Concept sources: guidance/unbound - netcode.csv row `(user),local filter gets updated continuously with local input and as often as possible by server data`. No deviation or under-playtest file touches it.
Depends on: nothing beyond main at a0a4c04 (no file under `src/` or `tests/` changed from there to b6b9387, so every citation below holds at b6b9387). Part b (`PLAN-timing-visibility-b.md`, the client lead) lands right after this part, so the counters added here measure its effect.
Series order (feels-local netcode): timing-visibility-a, timing-visibility-b, wire-snapshot-a (any time before wire-snapshot-b), wire-transport-a, -b, -c, -d, wire-snapshot-b, actions-in-inputs-a, -b, -c, wire-renumber, lead-shedding. This plan is the first; no plan of the series runs in parallel with it.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

Today nobody can see which player's inputs reach the server too late: the server counts coasted ticks in one global number that nothing reads, and late or refused actions are counted globally too.
This part makes late input visible per player in the dedicated server's log, and measures how early each player's inputs arrive (the uplink slack).
The slack is the one quantity the later plans steer by: `actions-in-inputs-c` reports it to the client over the wire (`uplink_slack_ticks`), and `lead-shedding` sheds excess lead while it allows; both reuse the definition and the one per-datagram sample site this part adds.

## Scope

- In:
  - `GameServer::lateCoastedTicks(agent_id)`: per authored agent, the ticks it coasted after it had been fed in its current life.
  - A new leaf `src/unbound/server/input_timing.hpp` (`:input_timing`): `inputArrivalSlackTicks` (the one definition of uplink slack), the `InputSlackStats` histogram accumulator, the `InputTimingWindow` per-player counts, and their pure helpers.
  - `GameHost::takeJoinerInputTimings()`: per joiner, slack samples from every `k_inputs` datagram that passes the one sample filter (Design "The sample filter"), late-applied and refused-late action verdicts, and coasted ticks, drained per call. The sample is computed in one private helper, `GameHost::noteInputSlack`, the site the later plans extend.
  - The dedicated server log: the `[serve] tick` line gains ` slack p5=<a>ms p50=<b>ms` (pooled over every joiner's datagrams in the window), and each joiner with late input in the window gets one `[serve] input agent=...` line.
  - The stress harness prints one input-timing summary line, so the before/after measurement of part b runs at controlled ping, jitter and loss.
- Out (non-goals and follow-ups):
  - Any change to the client's input lead (part b), shedding of the lead (`lead-shedding`), or any wire field carrying the slack (`actions-in-inputs`).
  - The listen host (`./play --host`) prints nothing new: it never calls `takeJoinerInputTimings` (its windows stay bounded, see Design). A follow-up may print the same lines there.
  - Issue 26-07-06-00 (b) ("steer the client lead by the server's late-input counter") stays open: it needs the wire field and the shedding plan.
  - Per-player lines for every player every window (only late players get one; see Design "Log lines").
  - Changing `GameServer::lateControlsDropped()`, `lateActionsApplied()` or `actionsRejected()`: their meaning and tests stay.

## Current state

- `src/unbound/server/game_server.cpp:937-953` `authoredInput`: per produced tick, an authored agent's queued controls tagged exactly `produced_ns` are applied (`m_controls[agent_id]` set, `:947`); otherwise `++m_late_controls_dropped` (`:953`) and the agent coasts on `m_controls[agent_id]`, or on default controls when that entry is absent.
- `m_controls` loses an agent's entry at `resetAgent` (`dropAuthoredQueues`, `game_server.cpp:589-592`, called from `resetAgent` and `removeBody`), at the dead-agent sweep after a step (`:1078`) and at `resetWorld` (`:112`). So "the agent has an `m_controls` entry" means "tagged controls were applied since its body last appeared".
- `game_server.hpp:452-461` documents `lateControlsDropped()` as a global diagnostic ("also steers the future adaptive-lead work"); `game_server.hpp:461-465` `lateActionsApplied()`, `actionsRejected()`. `resetWorld` zeroes all three (`game_server.cpp:125-127`). No production code reads any of them (only tests: `authored_agent_test.cc:158-301`, `game_server_test.cc:179`).
- `game_server.cpp:832-844` `queueControls`: drops a tag `<= m_world.tick` (already produced) or more than `k_max_authored_lead_ticks` (64, `game_server.hpp:74`) ahead.
- `src/unbound/server/game_host.cpp:1653-1661` `k_inputs`: for a joiner with an agent id, every decoded control goes to `m_server.queueControls`. The client sends its last 8 stamped controls in every datagram (`client_session.cpp:500-506`, `k_input_redundancy = 8`), so the newest tag of a datagram is the tick it newly stamped.
- `game_host.cpp:2026-2042` `routeActionVerdicts`: drains `m_server.takeActionVerdicts()` once per tick and sends each joiner its own; `VerdictKind::k_applied_late` and `k_rejected` with `ActionRejectReason::k_too_late` (`unbound/state/controls.hpp:207-227`) are the late outcomes.
- `game_host.hpp:167-175` `JoinerRtt` and `game_host.hpp:987-998` `joinerRtts()`: the existing per-joiner read-out in join order; `game_host.hpp:1131-1229` the private `Joiner` struct.
- `src/unbound/session/dedicated_server.cpp:229-247`: on each completed `TickLoadMeter` window (1000 ticks, `tick_load.hpp:17`) it prints `[serve] <tickLoadLine(report, players, joiner_rtt_ms)>` while a player is connected, then the falling-behind warning. The loop is `host.poll()` then `host.tick()` per iteration (`:188-195`).
- `src/unbound/session/tick_load.hpp:59-67` `tickLoadLine`: `"tick avg=... players=<n>"` plus ` rtt p50=<p>ms p95=<q>ms` (nearest-rank) when RTTs are given. Target `//src/unbound/session:tick_load` depends only on `//unbound/kinematics:tuning`.
- `tests/stress/stress_harness.cpp:353-392`: the in-process `GameHost` loop (`poll`, `tick`, a `[harness]` line every second); `:396-432` the `=== SUMMARY ===` block.
- Issue `docs/issues/low-26-07-06-00-netcode-input-timing.md` item (b) is the only issue about the late-input counter; this part does not close it.

## Design

### The one definition of uplink slack

For a `k_inputs` datagram that arrives while the server's world tick is `W` (the newest produced tick), with newest control tag `T`:

`slack = T − (W + 1 tick)`, in whole ticks (floor), clamped to `[−k_slack_clamp_ticks, k_slack_clamp_ticks]` (1024).

- `slack >= 0`: the newest control arrived before its tick was produced; it is applied at `T` (in time). `slack = 0` is just in time.
- `slack < 0`: its tick was already produced; the server coasted it.
- It is independent of loop order: the next produced tick is `W + 1` whether `poll` runs before or after `tick`.

`inputArrivalSlackTicks` in `server/input_timing.hpp` is the only place that computes it. `actions-in-inputs` and `lead-shedding` read this definition; they must not re-derive it.

### The accumulator

`InputSlackStats` is plain data: sample count, count of late samples (`< 0`), the true minimum, and a histogram of `clamp(slack, k_slack_bin_min_ticks, k_slack_bin_max_ticks)` = `[−8, 64]` (73 bins).
64 equals `k_max_authored_lead_ticks` (an honest tag is never further ahead; a `static_assert` in `game_host.cpp` keeps them equal, since the leaf must not include `game_server.hpp`).
Percentiles are nearest-rank over the histogram (same rank rule as `tickLoadLine`'s RTT percentiles), so a merge of windows or of joiners is exact and constant-size.
`InputTimingWindow` adds the three counters (coasted ticks, late-applied actions, refused-late actions).

Data and functions share the leaf header: it has no dependencies beyond `//unbound/common:units` and `//unbound/kinematics:tuning`, so no consumer can cycle through it.

### Counting coasts per agent (GameServer)

`authoredInput` increments `m_late_coasted_ticks[agent_id]` exactly when the tick is untagged (where it already increments `m_late_controls_dropped`) **and** `m_controls` holds the agent before the update.
A body's ticks before its first applied tagged controls are the spawn's round trip (the client learns of its body from the next Welcome or snapshot), not lateness; they stay in the global count only.
The per-agent count survives death and `resetAgent`; `removeAgent` and `resetWorld` erase it (bounded: one entry per present agent id). The dead-agent sweep (`game_server.cpp:1068-1090`) does not touch it.

### Collecting per joiner (GameHost)

`Joiner` gains `InputTimingWindow input_timing` and `std::optional<std::pair<std::uint64_t, std::int64_t>> coasted_baseline` (agent id, its `lateCoastedTicks` at the previous take).

- `k_inputs` (`game_host.cpp:1653-1661`): inside the existing `if (joiner->agent_id)`, decode once into a local, then `if (!controls.empty()) noteInputSlack(*joiner, <max controls.tick>);`, then queue the controls as today. A datagram that fails to decode throws before the sample and adds nothing (the existing per-datagram handling is unchanged); a datagram that decodes to zero controls (a valid batch with n = 0, `sync/controls_batch.hpp:50-61`) adds nothing.
- `noteInputSlack(Joiner& joiner, TickPoint newest_tag)` (private, declared next to the other private `Joiner` helpers in `game_host.hpp`): `addSlackSample(&joiner.input_timing.slack, inputArrivalSlackTicks(newest_tag, m_server.state().tick))`. It is the only place `GameHost` computes a slack sample; its `//` comment says so and that every window fed from slack is fed here.
- `routeActionVerdicts`: for each verdict routed to a joiner, `k_applied_late` adds 1 to `late_actions`; `k_rejected` with reason `k_too_late` adds 1 to `refused_late`. Other reasons add nothing.
- `takeJoinerInputTimings()`: for each joiner in join order with an agent id: `now = m_server.lateCoastedTicks(id)`; `coasted_ticks = (baseline && baseline.agent == id && now >= baseline.count) ? now − baseline.count : now`; baseline becomes `{id, now}`; emit `{peer, id, input_timing}`. Every joiner's `input_timing` is then reset (joiners without an agent id are reset and not emitted). A released joiner's open window is dropped with it.

### The sample filter

One filter decides whether a `k_inputs` datagram yields a slack sample, for every window fed from it (this part's log window and, later, `actions-in-inputs-c`'s wire window): the joiner holds an agent id, the datagram decodes to at least one control, and, from `actions-in-inputs-a` on, the datagram's map generation equals the host's.
This part implements the first two conditions at the one call site of `noteInputSlack`; `k_inputs` carries no map generation before `actions-in-inputs-a` (today it is the type byte and a controls batch, `net/messages.hpp:635-638`).
The log window gains the generation condition when `actions-in-inputs-a` lands: that plan decodes `InputsMessage` at the same call site and adds `message.map_generation == m_map_generation` to the condition guarding `noteInputSlack` (it already fences the action part on the same comparison) and the same words to the slack bullet of the `takeJoinerInputTimings` Doxygen, so the log and the wire window can never use different filters. `actions-in-inputs-c` then feeds its wire window inside `noteInputSlack` from the same sample.
Until then, after a `changeMap` (`game_host.cpp:990-1023`: `resetWorld` with a fresh world, whose tick restarts from a default `WorldState` (`session/session_world.cpp:69-72`), every joiner and agent id kept) a joiner's datagrams still stamped on the old map's clock add samples for about one round trip. Their tags lie above the restarted world tick, so they count as early (top bins), never as late: they can shift one window's slack percentiles up, never name a player as late. Accepted for the interval between this part and `actions-in-inputs-a`, not fixed here.

A host that never calls `takeJoinerInputTimings` (the listen host) keeps accumulating into fixed-size windows: counters are `int64`, the histogram fixed, so nothing grows.

### Log lines (dedicated server)

On every completed tick-load window, `runDedicatedServer` calls `host.takeJoinerInputTimings()` (always, so windows stay aligned with the tick line), merges every window's `slack` into one pooled `InputSlackStats`, and, under the existing condition (`!served_ids.empty() || behind`):

1. prints `[serve] <tickLoadLine(report, players, joiner_rtt_ms, pooled)>`; the suffix ` slack p5=<a>ms p50=<b>ms` appears after the rtt suffix (or after `players=` when no RTT is known) when the pooled count is above 0;
2. then, in join order, for each joiner with `inputTimingLate(window)`: `[serve] <inputTimingLine(agent_id, window, rtt_ms)>`, `rtt_ms` from `joinerRtts()` for the same peer (nullopt when absent);
3. then the falling-behind warning as today.

Only late players get a line: a 32-player server prints one tick line per 10 s plus a line per player that was late, so a clean session stays quiet while a jittery player is named every window.
Milliseconds are `ticks · (k_physics_tick_ns / 1'000'000)` (10 per tick), printed as integers.

### Stress harness

`stress_harness.cpp` calls `host.takeJoinerInputTimings()` at each one-second report and once after the loop, merges every window into one total `InputTimingWindow` (`mergeInputTiming`), and prints after the `Link:` line:
`Input timing: coasted=<c> late_inputs=<l>/<n> late_actions=<a> refused_late=<r> slack p5=<x>ms p50=<y>ms` (`n/a` for both percentiles with no samples). This line is a measuring tool, not a tested contract.

### A comment part b would otherwise break

`game_server.hpp:71-72` says `k_max_authored_lead_ticks` is "Well above an honest client's lead (at most 20 ticks, `k_lead_cap_ticks` in client/input_lead.hpp)". Part b's jitter margin can put an honest lead over the server's tick a few ticks above 20, so the sentence becomes "Well above an honest client's lead over the server's tick (about half its round trip plus its jitter margin, bounded through `k_lead_cap_ticks` in client/input_lead.hpp)". It is true today (half the round trip plus `k_lead_margin_ticks` and rounding, at most `k_lead_cap_ticks` plus rounding) and after part b, and this part already rebuilds `game_server.hpp`, so part b never touches the header.

### Constraints

- No wire change: `net/messages.hpp`, every encoder and decoder, and `unbound/common/game_version.hpp` are untouched, and builds before and after this part interoperate. No plan of the series cuts a game-version row: the orchestrator cuts one after the last net-layout change of the series (`PLAN-wire-renumber`), per `docs/ORCHESTRATION.md` "Game version cut", and no playtest build goes out until the series has merged.
- Kernel identity hash: unchanged. `stepWorld` and every physics target are untouched; `GameServer::tick`'s outputs are unchanged (the counter is a side tally).
- Threads: everything runs on the server's tick thread (`poll`, `tick`, the take); no new sharing.
- Dependency edges: `server -> common`, `server -> kinematics`, `session -> server` and `tests/stress -> server` exist today (`scripts/dependency_rules.txt`); no new package edge.

### Numbers

| Constant | Value | Source |
|---|---|---|
| `k_slack_bin_min_ticks` | −8 | engineering: below 8 late ticks the exact amount does not change the reading (the true minimum is kept separately) |
| `k_slack_bin_max_ticks` | 64 | `k_max_authored_lead_ticks` (`game_server.hpp:74`), `static_assert`ed equal in `game_host.cpp` |
| `k_slack_clamp_ticks` | 1024 | engineering: overflow-safe bound for hostile tags, far above any honest slack |
| log percentiles | p5, p50 (tick line); min, p50 (player line) | engineering: p5 ignores a single stall, min names it per player |
| window | 1000 ticks | `k_tick_load_window_ticks` (`tick_load.hpp:17`), unchanged |

### Public API sketch

`src/unbound/server/input_timing.hpp` (new, target `//src/unbound/server:input_timing`):

```cpp
/// \file
/// How early a client's inputs reach the server (uplink slack) and how often they were late, per
/// window. Shared by the host's per-joiner tally, the dedicated server's log and the stress tally.

/// \brief Lowest histogram bin of InputSlackStats, in ticks: a sample below it counts in this bin.
inline constexpr std::int64_t k_slack_bin_min_ticks = -8;
/// \brief Highest histogram bin, in ticks (equals k_max_authored_lead_ticks): a sample above it
///   counts in this bin.
inline constexpr std::int64_t k_slack_bin_max_ticks = 64;
/// \brief inputArrivalSlackTicks never returns a magnitude above this.
inline constexpr std::int64_t k_slack_clamp_ticks = 1024;

/// \brief Uplink slack samples of one window.
/// \detail `count` samples, `late` of them below 0, `min_ticks` the smallest sample (0 while
///   `count == 0`), `bins[i]` the samples whose value clamped to [k_slack_bin_min_ticks,
///   k_slack_bin_max_ticks] is `k_slack_bin_min_ticks + i`.
struct InputSlackStats {
    std::int64_t count = 0;
    std::int64_t late = 0;
    std::int64_t min_ticks = 0;
    std::array<std::int64_t, k_slack_bin_max_ticks - k_slack_bin_min_ticks + 1> bins{};
};

/// \brief One player's input timing over one window.
/// \detail `coasted_ticks`: ticks the server produced for its body without controls tagged for
///   them after the body had been fed (GameServer::lateCoastedTicks); `late_actions`: its actions
///   applied late (`k_applied_late` verdicts); `refused_late`: its actions refused as too late
///   (`k_rejected` with `k_too_late`); `slack`: one sample per input datagram.
struct InputTimingWindow {
    std::int64_t coasted_ticks = 0;
    std::int64_t late_actions = 0;
    std::int64_t refused_late = 0;
    InputSlackStats slack;
};

/// \brief The uplink slack of an input datagram whose newest control is tagged `newest_tag`,
///   arriving while the server's newest produced tick is `world_tick`: `floor((newest_tag −
///   world_tick − 1 tick) / tick)` in whole ticks, clamped to [−k_slack_clamp_ticks,
///   k_slack_clamp_ticks]. Pure.
/// \pre `0 <= toNanos(world_tick) <= 2^62`.
/// \detail 0 means the newest control arrived just in time for the next produced tick; k > 0
///   means k ticks to spare; a negative value means its tick was already produced (the server
///   coasted it). Defined for every `newest_tag`, a hostile one from the wire included, without
///   signed overflow; tags that are not whole ticks round toward the earlier tick.
[[nodiscard]] std::int64_t inputArrivalSlackTicks(TickPoint newest_tag, TickPoint world_tick);

/// \brief Adds one sample: `count` +1, `late` +1 when `slack_ticks < 0`, `min_ticks` becomes the
///   sample when it is the first or smaller, and the sample's clamped bin +1.
/// \pre `stats` is not null.
void addSlackSample(InputSlackStats* stats, std::int64_t slack_ticks);

/// \brief Adds `from` into `into`: counts and bins summed; `min_ticks` the smaller of the two
///   non-empty minima (unchanged when `from` is empty; `from`'s when `into` was empty).
/// \pre `into` is not null.
void mergeSlack(InputSlackStats* into, InputSlackStats const& from);

/// \brief Adds `from` into `into`: the three counters summed and the slack merged (mergeSlack).
/// \pre `into` is not null.
void mergeInputTiming(InputTimingWindow* into, InputTimingWindow const& from);

/// \brief The nearest-rank `q` percentile of the clamped samples: the smallest bin value v such
///   that the samples in bins up to v number at least `ceil(q · count)`. nullopt when
///   `count == 0`. Pure.
/// \pre `0 < q <= 1`.
/// \detail The result lies in [k_slack_bin_min_ticks, k_slack_bin_max_ticks]: a window whose
///   samples are all below the lowest bin reports k_slack_bin_min_ticks (min_ticks keeps the true
///   value). n = 1: every q gives the one sample; n = 2, q = 0.5: the smaller.
[[nodiscard]] std::optional<std::int64_t> slackPercentileTicks(InputSlackStats const& stats,
                                                               double q);

/// \brief Whether `window` shows late input: any of coasted_ticks, late_actions, refused_late or
///   slack.late above 0. Pure.
[[nodiscard]] bool inputTimingLate(InputTimingWindow const& window);
```

`src/unbound/server/game_server.hpp` (next to `lateControlsDropped`, `:452-461`):

```cpp
/// \brief How many ticks tick() produced for the authored agent `agent_id` with no controls tagged
///   for them while its body had already been applied tagged controls (since it last appeared:
///   addAgent, resetAgent or a respawn after death), so it coasted on its last applied controls.
/// \detail The per-agent, late-only share of lateControlsDropped(): a body's ticks before its first
///   applied tagged controls (the spawn's round trip) and ticks without a body do not count; a
///   copy arriving after its tick or a re-send adds nothing by itself. Kept across death and
///   resetAgent; removeAgent and resetWorld clear it. 0 for an agent never counted (unknown,
///   non-authored, or never late).
[[nodiscard]] std::int64_t lateCoastedTicks(std::uint64_t agent_id) const;
```

`src/unbound/server/game_host.hpp` (next to `JoinerRtt`, `:167-175`, and `joinerRtts()`, `:987-998`):

```cpp
/// \brief One joiner's input timing over the window that takeJoinerInputTimings closed.
struct JoinerInputTiming {
    /// \brief The joiner's transport peer.
    PeerId peer = PeerId::k_none;
    /// \brief Its agent id at the take.
    std::uint64_t agent_id = 0;
    /// \brief Its counts and slack samples since the previous take (or since its slot opened).
    InputTimingWindow window;
};

/// \brief Closes every joiner's input-timing window and returns those of the joiners that hold
///   an agent id, in join order; every joiner starts a new, empty window.
/// \detail What a window holds, per joiner:
///   - `slack`: one inputArrivalSlackTicks sample per k_inputs datagram that decoded to at least
///     one control while the joiner held an agent id, from the largest `controls.tick` in it and
///     the world tick at its poll;
///   - `late_actions` / `refused_late`: the `k_applied_late` and the `k_rejected`/`k_too_late`
///     verdicts routed to it;
///   - `coasted_ticks`: the increase of GameServer::lateCoastedTicks(agent_id) since the previous
///     take for the same agent id; the whole count when the agent id differs from the previous
///     take's or the count fell (a removeAgent or resetWorld cleared it).
///   A joiner released before the take loses its open window. The host's own ego and bots are
///   never listed.
[[nodiscard]] std::vector<JoinerInputTiming> takeJoinerInputTimings();
```

`src/unbound/session/tick_load.hpp`:

```cpp
/// \brief As today, plus: when `pooled_slack.count > 0`, followed by " slack p5=<a>ms p50=<b>ms"
///   (slackPercentileTicks at 0.05 and 0.5, times the tick length in whole ms, after the rtt
///   suffix when there is one). With an empty `pooled_slack` the line is exactly today's. Pure.
/// \pre Every value in `joiner_rtt_ms` is finite and non-negative.
[[nodiscard]] std::string tickLoadLine(TickLoadReport const& report, std::size_t players,
                                       std::span<double const> joiner_rtt_ms = {},
                                       InputSlackStats const& pooled_slack = {});

/// \brief "input agent=<id> coast=<c> late_inputs=<l>/<n> late_actions=<a> refused_late=<r>",
///   then " slack p50=<p>ms min=<m>ms" when `window.slack.count > 0` (p50 by
///   slackPercentileTicks, min the true minimum, both times the tick length in whole ms), then
///   " rtt=<x>ms" (no decimals) when `rtt_ms` holds a value. `l` is slack.late, `n` slack.count.
///   Pure.
/// \pre `rtt_ms`, when set, is finite and non-negative.
[[nodiscard]] std::string inputTimingLine(std::uint64_t agent_id,
                                          InputTimingWindow const& window,
                                          std::optional<double> rtt_ms);
```

`dedicated_server.hpp:78-82` Doxygen gains: "each completed window also closes the host's input-timing windows (GameHost::takeJoinerInputTimings): the tick line carries their pooled slack, and each joiner whose window shows late input (inputTimingLate) is logged as `[serve] <inputTimingLine>` right after it, in join order."

### Blast radius

Transitive counts are `bazel query 'rdeps(//..., <target>)' | wc -l` on main at a0a4c04 (the target itself included; the tree has 1876 targets).

| Header | Target | rdeps (of them `cc_test`) | Edit |
|---|---|---|---|
| `server/game_server.hpp` | `//src/unbound/server:game_server` | 120 (88) | one accessor + one private member, step 1 of its own |
| `server/game_host.hpp` | `//src/unbound/server:game_host` | 64 (43) | one struct, one method, one private helper, two `Joiner` fields, step 3 |
| `session/tick_load.hpp` | `//src/unbound/session:tick_load` | 13 | one parameter, one function |
| `session/dedicated_server.hpp` | `//src/unbound/session:dedicated_server` | 11 | Doxygen only, step 4 |
| `server/input_timing.hpp` | new leaf | 0 today | step 2 |

`game_server.hpp` is the widest header of the plan; step 1 keeps it to one accessor, one member and one comment so the rebuild it causes is the only one of its size.

Size: 13 files (game_server.hpp/.cpp, input_timing.hpp/.cpp, server/BUILD.bazel, game_host.hpp/.cpp, tick_load.hpp/.cpp, session/BUILD.bazel, dedicated_server.hpp/.cpp, tests/stress/stress_harness.cpp plus its BUILD dep), modules server and session plus the stress tool; about 60-90 coder turns.

### Derived data

- Kernel identity hash: unchanged (no `stepWorld`, physics or world-format change).
- Snapshot format, wire messages, `game_version.hpp`: unchanged; cross-build compatibility is not affected.
- `docs/status/network.md` line 18 (the serve log) and the MAP `server` entry gain the new lines and `input_timing.hpp` (orchestrator, at merge).
- `docs/PLAYTEST.md` P-NET-49 gains one sub-step (below).
- No hold tables, layouts, maps or relation tests involved.

### Shared definitions for the sibling plans

- **Uplink slack**: `inputArrivalSlackTicks` above, sampled per `k_inputs` datagram from its newest control tag, once, in `GameHost::noteInputSlack`, under the one filter of Design "The sample filter". No other function computes a slack sample: `actions-in-inputs-c` feeds the same sample, inside `noteInputSlack`, to its per-joiner wire window (`UplinkSlackWindow` in `server/input_timing`: a sliding 100-host-tick minimum, reset in both `onHello` branches and at map change), which clamps it to ±127 only for the wire field `uplink_slack_ticks` (`std::optional<std::int8_t>`). It never drains `takeJoinerInputTimings`, which belongs to the log. With actions riding `k_inputs`, the sample stays "newest control tag", never an action tick.
- **Sample filter**: agent id, at least one control, and from `actions-in-inputs-a` on the host's map generation; `actions-in-inputs-a` adds the third condition at the one call site (Design "The sample filter").
- **Stamp lead and actual lead**: defined in part b (`stampTicksAfterSnapshot`, `anchoredLeadTargetNs`); `lead-shedding` sheds only the actual lead's excess above the stamp lead and judges "the slack allows" on samples of this definition.

## Acceptance criteria

1. `src/unbound/server/input_timing.hpp/.cpp` exist as `//src/unbound/server:input_timing` with exactly the declarations of the sketch; its deps are `//unbound/common:units` and `//unbound/kinematics:tuning` only.
2. `game_host.cpp` holds `static_assert(k_slack_bin_max_ticks == k_max_authored_lead_ticks)`.
3. `GameServer::lateCoastedTicks` exists with the sketch's Doxygen; the `k_max_authored_lead_ticks` Doxygen reads as in Design "A comment part b would otherwise break"; `lateControlsDropped()`, `lateActionsApplied()`, `actionsRejected()` keep their Doxygen and behaviour (their existing tests pass unchanged).
4. `GameServer::tick` produces the same worlds and verdicts as before (every existing server, replay and kernel-identity test passes unchanged).
5. `GameHost::takeJoinerInputTimings` and `JoinerInputTiming` exist with the sketch's Doxygen; `joinerRtts()` is unchanged.
6. `tickLoadLine` with an empty `pooled_slack` returns exactly what it returns today (its existing tests pass unchanged); `inputTimingLine` exists with the sketch's format.
7. `runDedicatedServer` calls `takeJoinerInputTimings` once per completed tick-load window and prints the per-player lines only for windows with `inputTimingLate`, after the tick line, under the tick line's own condition; `dedicated_server.hpp` documents it.
8. `stress_harness` prints the `Input timing:` summary line after the `Link:` line.
9. No file under `src/unbound/net/`, `unbound/common/game_version.hpp`, `src/unbound/physics/` or `src/unbound/client/` changes.
10. `python3 scripts/unused_deps.py --check`, `scripts/dependency-graph.sh --check` and `python3 scripts/check_docs_refs.py --check` pass.

## Test contract

`inputArrivalSlackTicks(tag, world)` (world tick `W` a whole tick ≥ 0):
- `tag = W + 1 tick` → 0; `tag = W + (k + 1) ticks` for k in {1, 63, 64, 1023} → k; `tag = W` → −1; `tag = W − 5 ticks` → −6.
- Clamp: `W + 1025 ticks` → 1024, `W + 1026 ticks` → 1024; `W − 1023 ticks` → −1024, `W − 1024 ticks` → −1024; `tag` at the int64 extremes of nanoseconds → ±1024 (no UB under the sanitizer build).
- A tag 1 ns before `W + 1 tick` → −1 (floor); 1 ns after → 0.

`addSlackSample` / `slackPercentileTicks` / `mergeSlack` / `mergeInputTiming` / `inputTimingLate`:
- Empty stats: every percentile nullopt, `count == 0`.
- One sample s: p5 and p50 equal s for s in [−8, 64]; s = −20 → percentiles −8 and `min_ticks` −20, `late` 1; s = 100 → percentiles 64.
- Two samples {a < b}: p50 = a, p95 = b. Twenty distinct samples: p5 is the smallest; twenty-one: p5 is the second smallest (`ceil(0.05 · 21) = 2`).
- `late` counts exactly the samples below 0 (0 is not late).
- Merge: counts and bins add; min is the smaller non-empty min; merging an empty `from` changes nothing; merging into an empty `into` copies `from`'s min. `mergeInputTiming` sums each counter.
- `inputTimingLate`: false for a default window and for one with only non-negative slack samples; true when exactly one of the four (coasted, late_actions, refused_late, slack.late) is 1.
- Precondition violations (null pointer, `q` outside (0, 1]) are undefined; do not test them.

`GameServer::lateCoastedTicks` (an authored agent via `setAuthored` + `queueControls`, as `authored_agent_test.cc` sets up):
- Never fed, N ticks produced → 0 (while `lateControlsDropped()` rises by N).
- Fed for ticks 1..3, then nothing for ticks 4..7 → 4.
- Fed every tick → 0.
- Controls tagged for a tick already produced (queued after it) → that tick counts once; the late copy adds nothing.
- Non-authored agent (`setInput`) and unknown id → 0.
- `resetAgent` after a count of k: unfed ticks right after it do not count; the count stays k; feeding then skipping adds to k.
- `removeAgent` → 0; `resetWorld` → 0 for every agent.
- Relation: for one authored agent, `lateCoastedTicks <= lateControlsDropped()`.

`GameHost::takeJoinerInputTimings` (a `GameHost` over a `LoopbackLink`, raw datagrams from a test peer, as `game_host_rtt_test.cc` drives the host):
- A peer that said Hello but never spawned → not listed.
- A spawned joiner sends `k_inputs` whose newest tag is `world + (k + 1)` ticks at its poll → one sample k; a datagram whose newest tag is the current world tick → one late sample; a datagram that fails to decode → no sample; a `k_inputs` holding zero controls → no sample; a batch whose newest control is not its last entry → the sample uses the largest tag.
- Two takes in a row: the second lists the joiner with an empty window.
- Coasts: feed the joiner's agent, then skip ticks → `coasted_ticks` equals the skipped ticks in the first take and 0 in the next if fed again.
- An action list tagged an already-produced tick inside the late window → `late_actions` 1; one tagged `k_action_late_window_ticks` or more before the world tick → `refused_late` per action; a `k_gate_closed` refusal → neither.
- Order: two joiners → join order.

`tickLoadLine` / `inputTimingLine`:
- Empty pooled slack: byte-identical to the call without the argument, with and without RTTs.
- Pooled slack with samples: the line ends with ` slack p5=<a>ms p50=<b>ms`, after ` rtt ...` when RTTs are given, with the values the percentile rule gives times the tick length in ms (a sample of −1 prints `-10ms`).
- `inputTimingLine`: a window with no slack samples has no ` slack` part; `rtt_ms` nullopt has no ` rtt=` part; `late_inputs=<late>/<count>`.

Smoke (`GameHost` and one spawned joiner over a `LoopbackLink`, the host ticked as the dedicated loop does, `poll` then `tick`; the test peer sends one `k_inputs` datagram per tick holding one control, `W` the world tick when it sends):
1. 20 ticks tagged `W + 3 ticks`; take and discard.
2. 50 ticks tagged `W` (always late). Take: `slack.count` 50, `slack.late` 50, `coasted_ticks >= 45` (the first ticks may still use controls queued in phase 1), `inputTimingLate` true.
3. 10 ticks tagged `W + 3 ticks`; take and discard. 50 more such ticks; take: `slack.late` 0, `slack.min_ticks` 2, `coasted_ticks` 0, `inputTimingLate` false.

Do not test: the stress harness line, the 1000-tick window, the bin bounds beyond the documented clamp behaviour, printf widths beyond the pinned formats, or `runDedicatedServer`'s console output (checked by reading and by P-NET-49).

## Playtest steps

One sub-step folded into P-NET-49 (no new top-level step); it supersedes nothing.

- P-NET-49, new sub-step "Late input is named": machine A runs `./play --serve` with `game_mode = tdm`, `bots = 0` and joins it with its own client (`./play --connect 127.0.0.1`); machine B joins over the LAN and runs `sudo tc qdisc add dev <iface> root netem delay 40ms 30ms distribution normal` (remove it afterwards with `sudo tc qdisc del dev <iface> root`). Both play 60 s, moving and firing. On A's server console. Correct: every 10 s the tick line ends with `slack p5=<a>ms p50=<b>ms`; B's agent (the number its "player joined (agent N)" line gave) has an `[serve] input agent=N ...` line in most windows, with `late_inputs` above 0 or `coast` above 0; A's own client's agent has at most one such line in the 60 s. Wrong: no input line for B, or A's agent named in most windows. Over-corrected: an input line for an agent whose counts and `late_inputs` are all 0.

The expectation holds before and after part b: a Monte Carlo model of the client loop (500 ms pings, 20 Hz snapshots, the anchor ratchet, B's netem on its uplink only, 60 s lives, 8 seeds; a Python model, not run on the built tree) gives about 3.7 % of B's input datagrams late with today's lead and about 0.7 % with part b's, so roughly 35 and 7 late samples per 1000-tick window, and A's loopback client none.

## Sequencing

1. `game_server.hpp/.cpp`: `lateCoastedTicks`, the `m_late_coasted_ticks` map, its increment in `authoredInput`, its erase in `removeAgent` (`game_server.cpp:567`, next to `m_highest_action_seq.erase`) and its clear in `resetWorld`; and the `k_max_authored_lead_ticks` Doxygen (`game_server.hpp:69-74`) rewritten as in Design "A comment part b would otherwise break". Header change kept to these (wide rebuild, so commit it alone).
2. `server/input_timing.hpp/.cpp` and the `:input_timing` `cc_library` in `src/unbound/server/BUILD.bazel` (deps `//unbound/common:units`, `//unbound/kinematics:tuning`; visibility public).
3. `game_host.hpp/.cpp`: `JoinerInputTiming`, the two `Joiner` fields, the private `noteInputSlack` and its one call in the `k_inputs` case, the verdict counts in `routeActionVerdicts`, `takeJoinerInputTimings`, the `static_assert`; add `:input_timing` to `:game_host`'s deps.
4. `tick_load.hpp/.cpp` (the parameter and `inputTimingLine`; add `//src/unbound/server:input_timing` to `:tick_load`), then `dedicated_server.cpp/.hpp` (the take, the pooled slack, the lines, the Doxygen).
5. `tests/stress/stress_harness.cpp`: the takes, the merged total and the summary line; add `//src/unbound/server:input_timing` to the harness target's deps.

Each step builds alone. Steps 1 and 3 rebuild most of the tree; one plan builds at a time anyway. Part b shares no file with this part and starts after this part merged. Later plans of the series edit several of this part's files (among them `game_server.cpp`, `game_host.hpp/.cpp`, `input_timing.hpp/.cpp` and `stress_harness.cpp`); all of them start after this part merged.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim is cited from code read for this plan.
- [x] Probe/measurement: transitive `rdeps` counts measured on a0a4c04; the playtest expectation checked against the lead model (no geometry or search premise needs a built-tree probe).
- [x] Playtest steps hold only what a human must see, in absolute terms, folded into P-NET-49.
- [x] Playtest and issue IDs exist; no scene shots; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle (the leaf includes no server header).
- [x] Blast radius measured with `bazel query rdeps`; shared-header edits are steps of their own; 13 files.
- [x] Simulation invariants hold (no `stepWorld` change).
- [x] Acceptance criteria and test contract cover every "In" scope line (the stress line by reading only).
- [x] Open questions empty.
