# PLAN-pa4-soak: soak runs on the impaired loopback harness

Status: ready
Pair: low
Backlog source: `docs/plans/PLAN-RUNWAY-playtest-automation.md`, piece PA-4 ("soak runs of a few minutes of bot play that count snap-backs, freezes ... with thresholds. Runs of minutes are tagged `manual` and run by the orchestrator after merges that touch the net code").
Concept sources: none (test tooling).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

The "smooth on a real link" clauses of the NET playtest steps (remotes glide without hitches, no freezes, no own snap-back, respawns land) are today checked only by a human on two machines.
This plan adds a sampler that watches what a joining client publishes and counts:
- snaps: motion within a tick beyond what the velocity explains;
- freezes;
- stalled remotes;
- skipped ticks.

It also adds a three-minute soak test that holds those counts to bounds under a clean, a lossy and a bursty link. The orchestrator runs that test after net merges, and three playtest steps lose their smoothness clauses.

## Scope

- In:
  - `tests/loopback/soak_monitor.{hpp,cpp}`: the pure tally (`SoakTally`, `excessStepMm`, `formatSoakCounts`) and a sampler thread over a harness player (`SoakMonitor`).
  - `tests/loopback/soak_test.cc`: three 60 s conditions, tagged `manual`.
  - BUILD targets for both.
  - PLAYTEST edits of P-NET-24, -25 and -28 (applied by the orchestrator at merge).
- Out:
  - Decode-failure and resend counts. The client publishes neither in `SessionView` (`session/session_feed.hpp:196` keeps `m_decode_failing` private; resends live in `net/reliable_stream`). Adding them means editing `shell/session_datums.hpp`, a header most of the tree includes: follow-up.
  - Any change to `src/`, to `LoopbackHarness` or to `ImpairRelay`.
  - Audio under loss (PA-10), join stalls with multi-part snapshots (P-NET-29, see follow-ups), clicks and aim direction (P-NET-27).

## Current state

- `tests/loopback/loopback_harness.hpp`:
  - `LoopbackHarness(HostSpec)` runs a listen host (player 0) and joining clients, each client behind its own `ImpairRelay` route.
  - Methods used here: `addClient(name, up, down, budget)`, `setImpairment(who, up, down)`, `pickTeam`, `spawn`, `suicide`, `play(who, actions)` (the scene-script `--do` grammar, 10 ms ticks) and `view(who)` (a copy of the latest published `SessionView`).
  - The class doc says "every method is called from one thread". `view()` reads a `SnapshotBuffer` (thread-safe) through `player(who)`, which indexes `m_players`. Only `addClient` grows that vector, so reading `view()` from a second thread is safe once every `addClient` has returned.
- `Impairment{delay_ms, jitter_ms, loss_pct}` (`tests/loopback/impair_relay.hpp:22`); `loss_pct = 100` cuts one direction.
- Published ego (`session/session_view.cpp:62-97`, `SessionViewBuilder::setWorld`):
  - `local.state.live.body.position` and `prev_position` carry the `CorrectionSmoother` render offset; each remote in `others` carries its `RemoteCorrections` offset.
  - The smoother folds a correction into `prev_position` (`session/correction_smoother.hpp:52-58`), so the drawn path is continuous across ticks. A correction shows as extra motion inside one tick, decaying by `k_decay_per_tick` 0.85 per tick.
- `local.world_tick` is the published world's tick; it advances by `k_physics_tick_ns` (10 ms, `unbound/kinematics/tuning.hpp:24-25`, target `//unbound/kinematics:tuning`) per step.
- A spawn-held body has `live.vitals.spawn_hold_remaining_ns > 0` (`unbound/state/agent.hpp:154-172`); it is placed, never eased (`correction_smoother.hpp:20-26`).
- `//maps:ubd_drop` builds `maps/ubd_drop.map.ubd` (`maps/BUILD.bazel:437`).
- No soak or freeze measurement exists anywhere. `tests/stress` measures traffic and round trips of a re-implemented client (`StressClient`), not what the real client thread publishes.
- None of the done net plans (adaptive resend, correction blending, own reconcile) brings a shim of its own.
- Playtest steps touched: P-NET-24, -25, -28 (`docs/PLAYTEST.md` NET section). The triage tables route them to "e: impairment shim soak" (`docs/reports/2026-12-11-playtest-triage-tables.md:752-753`).

## Design

All new code lies in `tests/loopback`, in two new leaf files plus a test. No `src/` file and no existing header changes.

### Measurements (probe `probes/pa4-soak-3/`, BASE c52f846, cumulative over `pa4-soak-1` and `pa4-soak-2`)

**Setup:**
- Map: `drop`, tdm, `bots = 4`, `respawn_delay_s = 1`, seed 7.
- Joiner `j` is on team 1 and joiner `k` on team 2, both medium suit, both driven by the cycle script below.
- Each joiner suicides every 15 s (first at 12 s and 18 s) and is respawned through `spawn`.
- The monitor watches `j`. Each condition runs 60 s.

**Sanity lines (all passed):**
- `excessStepMm` of a still state is 0.
- ticks per second: 99.98 / 100.00 / 100.00.
- 7 suicides and 7 respawns per condition, none failed.

| Condition | ego excess p99 / max | remote excess p99 / max | remote over 100 mm | freezes | longest gap | stalls | missed ticks |
|---|---|---|---|---|---|---|---|
| clean | 11 / 69 mm | 6 / 196 mm | 4 | 0 | 20 ms | 0 | 0.07 % |
| harsh: 75 ms ±25, 10 % loss both ways | 16 / 82 mm | 14 / 198 mm | 35 | 0 | 11 ms | 0 | 1.39 % |
| bursts: 40 ms ±10, 2 % loss, a 400 ms outage every 10 s, up and down alternating | 11 / 53 mm | 10 / 178 mm | 20 | 0 | 10 ms | 0 | 0.80 % |

**What the numbers show:**
- The metric sees corrections. Every logged remote step over 100 mm belongs to the other human joiner and decays tick by tick (191, 153, 123 mm): `RemoteCorrections` easing a correction.
- The harsh run has 35 remote steps over 100 mm, against 4 on the clean run.
- The cross-tick gap (`prev_position(n)` against `position(n-1)`) is 0 for the ego on every run, by construction. For remotes it reached 3.9 m under loss, cause not classified. It is not a contract metric (follow-up).

**Bounds:** each bound is an engineering choice set above the measured worst case:

| Quantity | Measured worst | Bound | Margin |
|---|---|---|---|
| Excess step | 198 mm | none over 300 mm (the 300 mm bucket) | about 100 mm |
| Wait for the next tick | 20 ms | a freeze is a gap over 250 ms; the half-second freeze of P-NET-24 is twice that | none occurred |
| Remote stall | 0 runs | 10 or more checked tick pairs (100 ms) that move a remote by 0 mm while its speed is over 2 m/s | none occurred |
| Missed ticks | 1.39 % (harsh) | at most 5 % of pairs | the slack absorbs a loaded machine (two coders building), since the sampler sleeps 1 ms between reads |
| Tick rate | 99.98 to 100.00 | 97 to 103 per wall second | |

### Tally rules (`SoakTally::add`)

**State.** A tally keeps:
- the last *recorded* view and the steady time of its last tick advance;
- the counts;
- a per-remote stall run;
- the log.

**First call.** It records the view and sets `ticks_seen = 1`, `first_tick_ns = last_tick_ns` = its tick, and `wall_ns = 0`. Nothing else is counted.

**Same tick.** A call whose `local.world_tick` equals the recorded view's changes nothing.

**Any other call (the tick differs):**

1. **Gap.**
   - `gap = now - previous advance time`, in whole ms (truncated).
   - `longest_gap_ms = max(longest_gap_ms, gap)`.
   - When `gap > bounds.freeze`, `freezes += 1` and a `FREEZE gap_ms=<g> tick_ns=<t>` log line.
   - Then the advance time becomes `now`, `ticks_seen += 1`, `last_tick_ns` = the tick, and `wall_ns` = `now` minus the first call's time.
2. **Excess.** One sample goes into `ego_excess` when `local.has_body` holds and the ego is not held. One sample goes into `remote_excess` for every agent in `others` that is not held.
   - A sample above `bounds.log_mm` adds a log line `EXCESS ego mm=<v> ...` or `EXCESS remote id=<id> mm=<v> ...`, while the log holds fewer than `bounds.max_log_lines` lines.
3. **Restart.** When the tick is below the recorded one: `restarts += 1`, every stall run is cleared, the view is recorded, and the call stops here.
4. **Advance.** `advance = (tick - recorded tick) / k_physics_tick_ns`, in whole ticks. When `advance != 1`: `missed_ticks += advance - 1`, every stall run is cleared, the view is recorded, and the call stops here.
5. **Pair.** `pairs += 1`. For every agent id in `others` of both views, neither of them held:
   - The pair is stalled when the agent's position moved 0 mm (the distance rounded to whole mm) and its speed in the new view is above `stall_speed_mm_s`. A stalled pair extends the agent's run by one.
   - Otherwise the run ends. A run of at least `stall_ticks` adds `remote_stalls += 1` and a `STALL` log line. `longest_remote_stall_ticks = max(longest_remote_stall_ticks, run)`, then the run is reset to 0.
   - An agent missing from the new view loses its run uncounted.
   - Then the view is recorded.

"Held" means `live.vitals.spawn_hold_remaining_ns > 0`. Remotes are matched by `spawn.agent_id`, first occurrence.

### The soak test

`tests/loopback/soak_test.cc` is the probe's `soak_probe_test.cc` with its asserts made real. The probe binary is in `probes/pa4-soak-3/probe.patch`; take the driving loop from there.

`runSoak(label, link, burst_ms)`:
- **Setup.** Builds the harness:
  - `map_path = "maps/ubd_drop.map.ubd"`, `map_name = "ubd_drop"`, tdm, `bots = 4`, `respawn_delay_s = 1.0`, `seed = 7`; GTEST_SKIP when the constructor throws.
  - Adds `j` ("joiner") and `k` ("other"), both with `link` up and down and a 10 s budget.
  - `pickTeam(j, 1)` and `pickTeam(k, 2)`; spawns both with `defaultLoadout(k_medium)` at (0, 0) with a 10 s budget.
  - Only then constructs `SoakMonitor(h, j)`.
- **Loop**, for 60 s, every 10 ms:
  - Every 20 s, `play(j, k_cycle)` and `play(k, k_cycle)`.
  - Suicides: `j` at 12 s and every 15 s after; `k` at 18 s and every 15 s after.
  - With `burst_ms > 0`: from 5 s, every 10 s, cut one direction (`loss_pct = 100`) on `j`'s route for `burst_ms`. Even bursts cut up, odd bursts cut down. Then restore `link`.
  - When `j` or `k` shows no body, `spawn` it again with a 5 s budget; count respawns and failed ones.
- **Asserts.** Prints `formatSoakCounts(label, counts)` and the log, then asserts the bounds in the acceptance criteria.

The cycle script, verbatim:

```
look:0,-5@0,move:f:20000@0,ski:3000@500,jump@4000,jet:2000@4500,thrust_z:u:2000@4500,dash@7000,look:90,0@8000,fire@8500,fire@9500,fire@10500,jump@11000,dash@11300,look:180,0@12000,ski:3000@12500,jet:1500@16000,thrust_z:u:1500@16000,look:270,0@17500,fire_hold:1000@18000,jump@19000
```

Conditions, one `TEST` each:
- `SoakTest.CleanLinkStaysSmooth`: `Impairment{}`, no bursts.
- `SoakTest.LossyLinkStaysSmooth`: `{75, 25, 10.0}`, no bursts.
- `SoakTest.OutageBurstsStaySmooth`: `{40, 10, 2.0}`, `burst_ms = 400`.

Run time: about 190 s for all three (probe: 188 s including an incremental build).

### Public API sketch

```cpp
// tests/loopback/soak_monitor.hpp
namespace unbound::loopback {

/// \brief The thresholds a SoakTally classifies with.
struct SoakBounds {
    /// A remote stall is a run of at least this many consecutive checked tick pairs ...
    std::int64_t stall_ticks = 10;
    /// ... in each of which the remote moved 0 mm (rounded) while its speed (mm/s) was above this.
    std::int64_t stall_speed_mm_s = 2000;
    /// A freeze is a wall-clock gap between two world-tick advances longer than this.
    std::chrono::milliseconds freeze{250};
    /// An excess step above this (mm) is written to the log.
    std::int64_t log_mm = 100;
    /// The log keeps at most this many lines; later lines are dropped.
    std::size_t max_log_lines = 100;
};

/// \brief The bucket edges of a StepHistogram, mm.
inline constexpr std::array<std::int64_t, 5> k_step_buckets{20, 50, 100, 300, 1000};

/// \brief A distribution of excess steps.
struct StepHistogram {
    std::int64_t samples = 0;           ///< values added
    std::int64_t max_mm = 0;            ///< the largest value added; 0 before the first
    std::array<std::int64_t, 5> over{}; ///< over[i]: values strictly above k_step_buckets[i]
};

/// \brief What a SoakTally counted (rules: SoakTally::add).
struct SoakCounts {
    std::int64_t ticks_seen = 0;    ///< views recorded with a new world tick, the first included
    std::int64_t pairs = 0;         ///< advances of exactly one tick
    std::int64_t missed_ticks = 0;  ///< ticks skipped by advances of more than one tick
    std::int64_t restarts = 0;      ///< advances to a lower tick (reconnect, map change)
    StepHistogram ego_excess;       ///< one value per new tick with an unheld ego body
    StepHistogram remote_excess;    ///< one value per unheld remote per new tick
    std::int64_t remote_stalls = 0;
    std::int64_t longest_remote_stall_ticks = 0;  ///< longest run that ended, counted or not
    std::int64_t freezes = 0;
    std::int64_t longest_gap_ms = 0;
    std::int64_t first_tick_ns = 0;  ///< world tick of the first call
    std::int64_t last_tick_ns = 0;   ///< world tick of the latest new-tick call
    std::int64_t wall_ns = 0;        ///< steady time from the first call to the latest new-tick call
};

/// \brief How far one published state's drawn step in its tick departs from its velocity:
///   |(position - prev_position) - velocity * k_physics_tick_ns|, in mm, rounded to the nearest
///   whole mm (std::llround).
/// \detail Zero for a state whose step equals velocity times one tick (a still state included).
///   A render offset (correction easing) adds its per-tick decay to the step, and so does a
///   collision that changes the velocity within the tick (a few cm at game speeds).
[[nodiscard]] std::int64_t excessStepMm(PlayerState const& state);

/// \brief Counts render snaps, freezes, remote stalls and skipped ticks over a sequence of one
///   player's published views. Pure: the caller supplies each view and the steady time it was read.
class SoakTally {
   public:
    explicit SoakTally(SoakBounds bounds = {});
    /// \brief Adds one read of the view (the rules are in this plan's "Tally rules", copied into
    ///   the header's \detail by the coder).
    /// \pre `now` does not go back between calls.
    void add(SessionView const& view, std::chrono::steady_clock::time_point now);
    [[nodiscard]] SoakCounts const& counts() const;
    /// \brief FREEZE, EXCESS and STALL lines in the order they occurred, at most
    ///   bounds.max_log_lines.
    [[nodiscard]] std::vector<std::string> const& log() const;
};

/// \brief One line: `SOAK <label> ticks_per_s=<r> ticks=<n> pairs=<n> missed=<n> restarts=<n>
///   ego_max_mm=<n> ego_over300=<n> remote_max_mm=<n> remote_over300=<n> remote_over100=<n>
///   stalls=<n> freezes=<n> longest_gap_ms=<n>`, ticks_per_s with two decimals:
///   (last_tick_ns - first_tick_ns) / k_physics_tick_ns divided by wall_ns in seconds, 0.00 when
///   wall_ns is 0. No trailing newline.
[[nodiscard]] std::string formatSoakCounts(std::string_view label, SoakCounts const& counts);

/// \brief Reads player `who`'s view of a running harness every 1 ms on its own thread and feeds a
///   SoakTally, from construction to destruction.
/// \pre Every addClient call on `harness` has returned (the monitor's thread reads the player list
///   addClient grows); `who <= harness.clientCount()`; `harness` outlives the monitor.
class SoakMonitor {
   public:
    SoakMonitor(LoopbackHarness const& harness, std::size_t who, SoakBounds bounds = {});
    /// \brief Stops and joins the thread.
    ~SoakMonitor();
    SoakMonitor(SoakMonitor const&) = delete;
    SoakMonitor& operator=(SoakMonitor const&) = delete;
    /// \brief A copy of the tally's counts so far (thread-safe).
    [[nodiscard]] SoakCounts counts() const;
    /// \brief A copy of the tally's log so far (thread-safe).
    [[nodiscard]] std::vector<std::string> log() const;
};

}  // namespace unbound::loopback
```

The `SoakTally::add` header `\detail` carries the "Tally rules" above verbatim (the tester pins them from the header).

### Blast radius

- New targets only: `//tests/loopback:soak_monitor` (testonly library), `//tests/loopback:soak_test` (manual) and the tester's `//tests/loopback:soak_monitor_test`. No existing header changes.
- `//tests/loopback:loopback_harness` has 4 rdeps today (itself and three tests) and is not edited.
- Size: 4 new files plus `tests/loopback/BUILD.bazel`; one module subtree; about 40 coder turns.

### Derived data

None: no wire, snapshot, map or config change; no version row.

## Acceptance criteria

- `tests/loopback/soak_monitor.hpp` declares exactly the API above. `SoakTally::add`'s `\detail` states the tally rules: first call, same tick, gap and freeze, excess samples, restart, advance, pair and stall.
- `//tests/loopback:soak_monitor` is `testonly`. Its deps:
  - `:loopback_harness`
  - `//src/unbound/shell:session_datums`
  - `//unbound/common:units`
  - `//unbound/kinematics:tuning`
  - `//unbound/state:agent`
  - plus any others its includes need; `python3 scripts/unused_deps.py --check` passes.
- The tick length comes from `k_physics_tick_ns`, not from a literal.
- `//tests/loopback:soak_test` is a `cc_test` with:
  - `size = "enormous"`
  - `tags = ["manual", "requires-network"]`
  - `data = ["//maps:ubd_drop"]`
- `soak_test` has the three TESTs of the Design. In each, the run asserts:
  - `ego_excess.over[3] == 0` and `remote_excess.over[3] == 0`;
  - `freezes == 0` and `remote_stalls == 0`;
  - `missed_ticks * 100 <= 5 * pairs`;
  - ticks per wall second in [97, 103];
  - at least 7 suicides, respawns of at least suicides − 1, and no failed respawn.
- `bazel test //tests/loopback:soak_test --test_output=all --cache_test_results=no` passes on the merge commit. The orchestrator runs it at merge and pastes the three `SOAK` lines into the run log.
- `tools/run_tests.sh` passes; `soak_test` is not part of it (manual).

## Test contract

`tests/loopback/soak_monitor_test.cc`, `size = "small"`, no network. It builds `SessionView`s by hand, with `local.world_tick = tickFromNanos(n * k_physics_tick_ns)`, `local.has_body`, `local.state` and `others`, and a steady time point advanced by hand.

**`excessStepMm`:**
- A still default state gives 0.
- position − prev_position equal to velocity × one tick gives 0. For example, velocity 10 m/s along x and a step of 100 mm; build the step from `k_physics_tick_ns`, not from a literal.
- An extra 2000 mm on x gives 2000.
- An extra 300 mm split over x and y as (180, 240) gives 300, the Euclidean length.
- Rounding: an extra 0.4 mm is not representable in mm positions, so test only whole-mm results.

**`SoakTally` input classes:**
1. First call only: `ticks_seen == 1`, `pairs == 0`, histograms empty.
2. Same tick twice: counts unchanged by the second call, even with a different `now`.
3. One-tick advances: `pairs` counts them. The ego is sampled into `ego_excess` only when `has_body` holds and it is not held. Every unheld remote is sampled each new tick.
4. A three-tick advance: `missed_ticks += 2`, `pairs` unchanged.
5. A lower tick: `restarts += 1`.
6. **Freeze boundary** (`freeze` 250 ms):
   - an advance after 250 ms is not a freeze;
   - after 251 ms it is one;
   - `longest_gap_ms` is the larger gap.
7. **Stall boundary** (`stall_ticks` 10, speed 2000 mm/s):
   - A remote with speed 2001 mm/s and an unchanged position for 10 pairs, then a moving pair, gives `remote_stalls == 1` and `longest_remote_stall_ticks == 10`.
   - 9 such pairs give 0 stalls and longest 9.
   - Speed exactly 2000 mm/s never stalls.
   - A held remote (`spawn_hold_remaining_ns > 0`) is neither sampled nor stalled.
   - A three-tick advance in the middle of a run clears it.
8. **Histogram buckets:** a value equal to an edge is not "over" it (20 is not over 20, 21 is).
9. **Log:**
   - An excess above `log_mm` adds one `EXCESS` line; at `log_mm` it adds none.
   - With `max_log_lines = 2`, five qualifying events leave 2 lines.

**`formatSoakCounts`:**
- It starts with `SOAK <label> `.
- It holds every key listed in its `\brief` once.
- `ticks_per_s=100.00` for 1000 ticks over 10 s of `wall_ns`; `ticks_per_s=0.00` for `wall_ns == 0`.

**`SoakMonitor`:** no unit test (thread and live harness); `soak_test` is its smoke.

**Do not test:**
- the bound values 300 mm, 5 % and 97..103 (they are `soak_test`'s, not the tally's);
- `SoakBounds` defaults;
- the exact log line text beyond its leading `EXCESS`, `FREEZE` or `STALL` word;
- excess values of real play.

**Smoke:** `//tests/loopback:soak_test` itself (manual, run by the orchestrator).

## Playtest steps

None new. Edits applied by the orchestrator at merge, because `soak_test` now checks these clauses under delay, jitter, loss and outages, while P-NET-01 stays the per-release real-link run:

- **P-NET-24** becomes: "Delta snapshots: machine A runs `./play --host` on `drop` with `bots = 6`; machine B joins over the LAN. Play 2 minutes: fight the bots, die and respawn, then have A run `/force map ubd_cave`. Correct: the sound of a remote shot or explosion plays with its flash; the map change lands both on cave's spawn screen. Wrong: B stays on drop after the map change. Smoothness, freezes and respawns under delay, jitter, loss and outages: `//tests/loopback:soak_test`."
- **P-NET-25** loses:
  - "remotes and bots move smoothly with no hitch at the 20 Hz snapshot rate;"
  - from Wrong, "remotes freeze or teleport after a respawn (a delta's base mismatched);".
- **P-NET-28:**
  - "over the LAN, then over the Internet with the port forwarded" becomes "over the LAN".
  - It loses from Correct "remotes and bots move smoothly with no hitch at snapshot rate;" and "B's own movement responds at once with no snap-back, as in local play".
  - It loses from Wrong "a remote shakes or steps at 20 Hz (a residual applied against the wrong base or tick);" and "B freezes or falls back to raw snapshots for seconds (a delta that does not decode)".

The runway's triage estimate was about 11 steps; this plan trims 3 and deletes none. The rest need measurements this plan leaves out (follow-ups).

## Sequencing

1. `tests/loopback/soak_monitor.{hpp,cpp}` and the `:soak_monitor` library in `tests/loopback/BUILD.bazel`. Builds alone: `bazel build //tests/loopback:soak_monitor`.
2. `tests/loopback/soak_test.cc` and its `cc_test`. Run it once: `bazel test //tests/loopback:soak_test --test_output=all --cache_test_results=no` (about 190 s).

The files are disjoint from every other open plan, so this plan may run beside any plan that does not edit `tests/loopback/BUILD.bazel`.

## Out of scope / follow-ups

- **Decode failures and resends:** a counter pair in `SessionView` (needs `shell/session_datums.hpp`, a header most of the tree includes, so a plan of its own) and a soak clause on it.
- **The remote cross-tick gap:** it reached 3.9 m under loss and 0.2 m on the clean link, cause not classified (likely respawn placement of a remote that keeps its id). Classify it, then decide whether it is a snap.
- **P-NET-29:** a condition with `bots = 16` (multi-part snapshots) and a join mid-match with a stall bound.
- **P-NET-27:** a clicks-fired count against the shots the host saw.
- **Audio under loss:** PA-10.
- **Orchestrator rule:** after merges touching `src/unbound/{net,session,sync,client,server}`, run `soak_test` and paste the `SOAK` lines (the orchestrator adds this to its own checks).

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source (probe pa4-soak-3 or a stated engineering choice); criteria recomputed against the measured table (300 > 198 mm; 5 % > 1.39 %; 250 ms > 20 ms).
- [x] Current-state claims cited from code read for this plan.
- [x] Probe results with passed sanity lines: `probes/pa4-soak-1/`, `-2/`, `-3/`, BASE c52f846.
- [x] Playtest edits named; no new IDs.
- [x] No new dependency edge in `scripts/dependency_rules.txt` (tests only).
- [x] Blast radius: new targets only.
- [x] No sim change.
- [x] Open questions empty.
