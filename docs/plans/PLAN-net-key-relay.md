# PLAN-net-key-relay: tell clients about key changes before the next snapshot

Status: draft (the probe passed: variant B; waits for a planner after NR-7 and NR-9; no coder reads this as a task)
Branch: feature/netcode-review
Pair: high
Backlog source: none. Runway `PLAN-RUNWAY-netcode-review.md`, piece NR-10; finding F3 of `/ai/unbound/docs/reports/2026-12-22-netcode-review.md`.
Concept sources: none (netcode; no design row is touched).
Owner of the plan: planner + developer.

This file holds two things: the complete brief for the probe that decides whether the piece is built, and a short design for the case that it is.

## Goal

A client predicts other players with the keys and the view of the newest snapshot. A key change reaches it with the next snapshot, 0 to 50 ms later than it could.
Sending the change in the tick it happens would make remote players slightly more accurate on screen. The probe measures how much. If it is too little, the piece is dropped.

## What the probe must settle

Read in the code at `a079d1267`: `GameClient::buildInput` steps every remote agent with `look.held`, the view and the laser bit of its own state. `applySnapshot` steps from the snapshot to the present again. So the report's description holds.

Two things in the report's proposal need care:

1. **"Known 5 ticks earlier" is the best case.** It is true only in the last tick before a snapshot. Over time a change is known 0 to 4 ticks earlier, 2 on average. The probe prints both.
2. **"The client applies them from the present tick on" may gain very little.** The client is already 10 to 20 ticks past the tick of the change when it hears of it. The wrong path of these ticks stays until the next snapshot; only the ticks after the news get better. The other way is to go back to the tick of the change and step that one player again. The probe measures both:
   - **variant A**: applied from the present tick on (the report's proposal);
   - **variant B**: applied from the tick of the change.

A relayed change carries the held keys and the view at that tick. It does not carry view changes without a key change, nor jumps, dashes, shots and hits.

## Probe result

`net-key-relay-1` has run; output in `/ai/unbound/probes/net-key-relay-1/`. Both sanity checks hold (4, 4, 4 rows of the report again; A5 and B5 equal at 50 ms).
Fall of the 95th percentile at 150 ms:

| | base | A5 | B5 | Amix | Bmix |
|---|---|---|---|---|---|
| recording 1 | 0.333 m | 5.0 % | 56.1 % | 0.5 % | 28.7 % |
| recording 2 | 0.212 m | 3.6 % | 47.2 % | 0.0 % | 19.0 % |
| recording 3 | 0.136 m | 1.4 % | 48.7 % | 0.0 % | 20.6 % |
| pooled | 0.222 m | 5.7 % | 55.9 % | 1.1 % | 25.3 % |

By the rule below: **build variant B**. Variant A, the report's proposal, gains almost nothing.
What a player gets is the mix: 0.222 m becomes 0.166 m, as an upper bound, since the probe chose each change's tick by the best fit.

## Probe brief: `net-key-relay-1`

For the `prober` (docs/ORCHESTRATION.md, "Probes"). The orchestrator picks the slot: only after `orc-12-20` has retired, and never beside another Bazel build of this series.

**Question.** By how much does the 95th percentile of the remote position error 150 ms ahead fall when key changes of the first 5 ticks after a snapshot are known?

**Expected run time.** The run itself 1 to 5 minutes; stop at 15. The build is of an old commit; how much the shared disk cache still holds of it is unknown. Stop it at 45 minutes.

### Recordings

They exist on this machine and are only read:

| Nr. | File in `/ai/unbound/replays/` | Map | Start | sha256 begins |
|---|---|---|---|---|
| 1 | `20261215-204411-arx_novena_ta-server-low.replay.ubd` | `arx_novena_ta` | 1500 s | `b46cd0aad973` |
| 2 | `20261215-202700-ubd_drop-server-low.replay.ubd` | `ubd_drop` | 300 s | `78bf047f96fb` |
| 3 | `20261215-215501-ubd_drop-server-low.replay.ubd` | `ubd_drop` | 200 s | `229c44a94244` |

120 s each, one world every 50 ms. These are the files, start times and lengths behind `p1.txt`, `p2.txt` and `p3.txt` of `/ai/unbound/probes/netcode-review-1/`.

**Which build reads them.** Their header bytes 4 to 7 are `1a 32 43 56`: game version 2650C, snapshot version 86. `decodeReplay` refuses every other game version, so the branch's build cannot open them. Commit `e553d1e7d` is 2650C with version 86, and the report's probe was built on it. The prober's own `HEAD` is therefore not the base; it unpacks that commit into a directory of its worktree.

The recordings hold no key changes between two worlds. So the probe estimates the tick of each change: it tries each of the 5 ticks and keeps the one whose simulated position is nearest to the recorded one 50 ms after the snapshot. The view at that tick is interpolated. This favours the relay slightly, so the result is an upper bound.

The physics is that of `e553d1e7d`, before the exact contact change. That matters little for a comparison of two predictions in the same build.

### Set-up

The probe runs in an unpacked old commit, so three steps of the prober's work order change: `BASE` (step 1) is `e553d1e7d`, there is no `probe.patch` (step 7), and "Clean up" below replaces step 8. In the prober's worktree:

```sh
OUT=/ai/unbound/probes/net-key-relay-1; mkdir -p "$OUT"
mkdir .probe-tree && git archive e553d1e7d | tar -x -C .probe-tree
cp /ai/unbound/.claude/worktrees/netcode-review/.bazelrc.local .probe-tree/   # 4 jobs
echo e553d1e7d > "$OUT/BASE"
```

Write the file below to `.probe-tree/src/unbound/replay/pred_relay_probe.cpp`, and append this block to `.probe-tree/src/unbound/replay/BUILD.bazel`. The labels are those of `replay-build-e553d1e7d.patch`, which built the report's probe on this commit.

```python
cc_binary(
    name = "pred_relay_probe",
    srcs = ["pred_relay_probe.cpp"],
    deps = [
        ":codec",
        ":playback",
        "//src/unbound/physics:sim",
        "//src/unbound/physics:types",
        "//src/unbound/world:map_data",
    ],
)
```

### Code, verbatim

The baseline loop, the error formula and the output format are those of `/ai/unbound/probes/netcode-review-1/pred_probe.cpp`.

```cpp
// throwaway probe: remote prediction error when key changes are known before the next snapshot
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <map>
#include <vector>
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/replay/reader.hpp"
#include "src/unbound/replay/replay_codec.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/state/controls.hpp"
using namespace unbound;
using namespace mp_units;
using namespace mp_units::si::unit_symbols;

namespace relay_probe {

// A key change `tick` ticks (1 to 5) after the snapshot, with the keys and the view it relays.
struct Change {
    int tick = 0;
    HeldControls held;
    std::uint16_t yaw = 0;
    std::int16_t pitch = 0;
};
using Changes = std::map<std::uint64_t, Change>;

// Only the keys that move the body.
static HeldControls movementKeys(HeldControls h) {
    h.fire_held = false;
    h.melee_held = false;
    return h;
}

static double apartMm(PlayerState const& a, PlayerState const& b) {
    auto mmv = [](auto x) { return (double)x.numerical_value_in(mm); };
    double dx = mmv(a.live.body.position.x - b.live.body.position.x), dy = mmv(a.live.body.position.y - b.live.body.position.y), dz = mmv(a.live.body.position.z - b.live.body.position.z);
    return std::sqrt(dx * dx + dy * dy + dz * dz);
}

// Step number `s` after the snapshot (1 = first). A change known within `reach` ticks acts at step
// change.tick + shift; every other agent keeps the controls its state carries.
static WorldState stepOnce(WorldState const& p, GameMap const& map, int s, int reach, int shift, Changes const& changes) {
    TickPoint const tick = p.tick + k_physics_tick_ns * ns;
    WorldInput input;
    for (PlayerState const& a : p.agents) {
        AgentLook l = a.live.look;
        auto const it = changes.find(a.spawn.agent_id);
        if (it != changes.end() && it->second.tick <= reach && it->second.tick + shift == s) {
            l.held = it->second.held;
            l.view_yaw = it->second.yaw;
            l.view_pitch = it->second.pitch;
        }
        input.agent_inputs.push_back(AgentInput{withHeld(PlayerControls{.tick = tick, .laser_held = l.laser_on, .view_yaw = l.view_yaw, .view_pitch = l.view_pitch}, l.held), std::vector<AgentAction>{}});
    }
    return stepWorld(p, input, map);
}

struct Rows {
    std::vector<double> err[5];
    std::size_t exact[5] = {};
    void add(int q, WorldState const& p, WorldState const& truth) {
        if (truth.tick != p.tick) return;
        for (PlayerState const& a : p.agents)
            for (PlayerState const& b : truth.agents) {
                if (a.spawn.agent_id != b.spawn.agent_id) continue;
                double e = apartMm(a, b);
                if (e > 50000) continue;  // respawn
                err[q].push_back(e / 1000);
                exact[q] += e == 0;
            }
    }
    void take(Rows const& o) {
        for (int q = 1; q <= 4; ++q) {
            err[q].insert(err[q].end(), o.err[q].begin(), o.err[q].end());
            exact[q] += o.exact[q];
        }
    }
    double p95(int q) const {
        std::vector<double> e = err[q];
        if (e.empty()) return 0;
        std::sort(e.begin(), e.end());
        return e[(std::size_t)(.95 * (e.size() - 1))];
    }
    void print(char const* label) const {
        for (int q = 1; q <= 4; ++q) {
            std::vector<double> e = err[q];
            if (e.empty()) continue;
            std::sort(e.begin(), e.end());
            auto at = [&](double f) { return e[(std::size_t)(f * (e.size() - 1))]; };
            auto below = [&](double x) { return 100.0 * (std::lower_bound(e.begin(), e.end(), x) - e.begin()) / e.size(); };
            std::printf("%s%3d ms ahead: n %zu exact %.0f%% p50 %.3f p75 %.3f p90 %.3f p95 %.3f p99 %.2f m | <0.1m %.0f%% <0.5m %.0f%% <1m %.0f%%\n", label, q * 50, e.size(), 100.0 * exact[q] / e.size(), at(.5), at(.75), at(.9), at(.95), at(.99), below(.1), below(.5), below(1));
        }
    }
};

struct Counts {
    std::size_t seen = 0, changed = 0, fit_exact = 0;
};

// The key changes between a snapshot and the world 5 ticks later, each at the tick that explains
// the later position best.
static Changes findChanges(WorldState const& start, WorldState const& next, GameMap const& map, Counts& counts) {
    Changes best;
    if (next.tick != start.tick + 5 * k_physics_tick_ns * ns) return best;
    std::map<std::uint64_t, std::pair<PlayerState const*, PlayerState const*>> changed;
    for (PlayerState const& a : start.agents)
        for (PlayerState const& b : next.agents) {
            if (a.spawn.agent_id != b.spawn.agent_id) continue;
            ++counts.seen;
            if (movementKeys(a.live.look.held) == movementKeys(b.live.look.held)) continue;
            changed[a.spawn.agent_id] = {&a, &b};
        }
    if (changed.empty()) return best;
    std::map<std::uint64_t, double> distance;
    for (int c : {3, 2, 4, 1, 5}) {
        Changes tried;
        for (auto const& [id, ab] : changed) {
            AgentLook const& from = ab.first->live.look;
            AgentLook const& to = ab.second->live.look;
            int const turn = (std::int16_t)(std::uint16_t)(to.view_yaw - from.view_yaw);
            tried[id] = Change{c, to.held, (std::uint16_t)(from.view_yaw + turn * c / 5), (std::int16_t)(from.view_pitch + (to.view_pitch - from.view_pitch) * c / 5)};
        }
        WorldState p = start;
        for (int s = 1; s <= 5; ++s) p = stepOnce(p, map, s, 5, 0, tried);
        for (PlayerState const& a : p.agents) {
            auto const it = changed.find(a.spawn.agent_id);
            if (it == changed.end()) continue;
            double const d = apartMm(a, *it->second.second);
            if (d > 50000) continue;  // respawn
            if (!distance.contains(it->first) || d < distance[it->first]) {
                distance[it->first] = d;
                best[it->first] = tried[it->first];
            }
        }
    }
    counts.changed += best.size();
    for (auto const& [id, d] : distance) counts.fit_exact += d == 0;
    return best;
}

struct Result {
    Rows base, a[6], b[6];
    void take(Result const& o) {
        base.take(o.base);
        for (int r = 1; r <= 5; ++r) {
            a[r].take(o.a[r]);
            b[r].take(o.b[r]);
        }
    }
    void print() const {
        base.print("");
        a[5].print("A5 ");
        b[5].print("B5 ");
        Rows am = base, bm = base;
        for (int r = 1; r <= 4; ++r) {
            am.take(a[r]);
            bm.take(b[r]);
        }
        am.print("Amix ");
        bm.print("Bmix ");
        for (int q = 1; q <= 4; ++q) {
            double const p = base.p95(q);
            auto fall = [&](Rows const& x) { return p > 0 ? 100.0 * (1.0 - x.p95(q) / p) : 0.0; };
            std::printf("fall of p95 at %3d ms: base %.4f m A5 %.1f%% B5 %.1f%% Amix %.1f%% Bmix %.1f%%\n", q * 50, p, fall(a[5]), fall(b[5]), fall(am), fall(bm));
        }
    }
};

static void run(int argc, char** argv) {
    // (FILE MAP start_s) ...; 120 s and every 4th world, as in the report
    Result pooled;
    for (int g = 1; g + 2 < argc; g += 3) {
        std::ifstream in(argv[g], std::ios::binary);
        std::vector<char> raw{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
        std::vector<std::byte> bytes(raw.size());
        std::memcpy(bytes.data(), raw.data(), raw.size());
        replay::ReplayReader reader(replay::decodeReplay(bytes));
        GameMap const map = loadMap(argv[g + 1]);
        std::int64_t const from = toNanos(reader.start()) + (std::int64_t)(atof(argv[g + 2]) * 1e9);
        std::int64_t const to = std::min(toNanos(reader.end()), from + (std::int64_t)(120.0 * 1e9));
        std::vector<WorldState> w;
        for (std::int64_t t = from; t <= to; t += 50'000'000) w.push_back(reader.worldAt(fromNanos(t)));
        Result res;
        Counts counts;
        for (std::size_t i = 0; i + 4 < w.size(); i += 4) {
            WorldState start = w[i];
            start.rules.constraint = freeHeading();
            Changes const changes = findChanges(start, w[i + 1], map, counts);
            for (int r = 0; r <= 5; ++r) {
                Rows& rows = r == 0 ? res.base : res.b[r];
                WorldState p = start;
                for (int s = 1; s <= 20; ++s) {
                    p = stepOnce(p, map, s, r, 0, changes);
                    if (s % 5 == 0) rows.add(s / 5, p, w[i + s / 5]);
                }
            }
            for (int r = 1; r <= 5; ++r)
                for (int q = 1; q <= 4; ++q) {
                    WorldState p = start;
                    for (int s = 1; s <= 5 * q; ++s) p = stepOnce(p, map, s, r, 5 * q - r, changes);
                    res.a[r].add(q, p, w[i + q]);
                }
        }
        std::printf("== %s\n", argv[g]);
        res.print();
        std::printf("changes %zu of %zu agent windows, %.2f per agent-second, tick fits exactly %.0f%%\n", counts.changed, counts.seen, 20.0 * counts.changed / std::max<std::size_t>(counts.seen, 1), 100.0 * counts.fit_exact / std::max<std::size_t>(counts.changed, 1));
        std::fflush(stdout);
        pooled.take(res);
    }
    std::printf("== pooled\n");
    pooled.print();
}

}  // namespace relay_probe

int main(int argc, char** argv) { relay_probe::run(argc, argv); }
```

How the variants map to the client: the newest snapshot is of step 0, the newest event batch of step `r`, and the present is step `h` (50, 100, 150 or 200 ms). B applies a change at its own tick. A applies it when the client hears of it, `h - r` ticks later. `r = 5` is the report's case. "mix" pools `r` = 0 to 4 in equal parts: the ticks between two snapshots.

### Run

```sh
OUT=/ai/unbound/probes/net-key-relay-1
cd .probe-tree
bazel build --config=quiet //src/unbound/replay:pred_relay_probe //maps:ubd_drop //maps:arx_novena_ta
R=/ai/unbound/replays; M=bazel-bin/maps
timeout 900 bazel-bin/src/unbound/replay/pred_relay_probe \
  $R/20261215-204411-arx_novena_ta-server-low.replay.ubd $M/arx_novena_ta.map.ubd 1500 \
  $R/20261215-202700-ubd_drop-server-low.replay.ubd $M/ubd_drop.map.ubd 300 \
  $R/20261215-215501-ubd_drop-server-low.replay.ubd $M/ubd_drop.map.ubd 200 > "$OUT/output.txt" 2>&1
```

### Sanity

1. **The report's table comes out again, to the last digit.** The simulation is deterministic and the baseline is the same code on the same build.
   ```sh
   OUT=/ai/unbound/probes/net-key-relay-1
   for n in 1 2 3; do grep -cxFf /ai/unbound/probes/netcode-review-1/p$n.txt "$OUT/output.txt"; done
   ```
   Each must print 4. The rows for 150 ms:

   | Recording | n | exact | p90 | p95 | p99 |
   |---|---|---|---|---|---|
   | 1 | 2990 | 55 % | 0.161 | 0.333 | 0.56 |
   | 2 | 2390 | 40 % | 0.113 | 0.212 | 0.56 |
   | 3 | 2771 | 42 % | 0.073 | 0.136 | 0.28 |
2. **A5 and B5 have the same 50 ms row** in each recording. There the news arrives with no lead, so both do the same.

If either fails, no number of this probe counts.

### Rows to report

For each recording and for "pooled": the 4 unlabelled rows, the 150 ms rows of A5, B5, Amix and Bmix, the 4 "fall" rows, and the "changes" row.

### Clean up

Copy `pred_relay_probe.cpp` and the BUILD block to `$OUT` instead of a `probe.patch`: the probe is not a patch against the prober's `HEAD`. Then, in `.probe-tree`, `bazel clean --expunge`; then `rm -rf .probe-tree` in the worktree's root. `git status --porcelain` shows nothing of the probe afterwards.

### Decision rule, fixed before the run

All numbers are the "fall of p95 at 150 ms".

| Outcome | Decision |
|---|---|
| B5 pooled below 30 %, or below 20 % in any one recording | Drop NR-10. This is the report's bar ("about a third"), taken in the best case. |
| B5 passes, Bmix pooled below 10 % | Drop NR-10. A player sees the mix, not the best case. In the mix about 2 of 5 changes are known, so a B5 at its bar of 30 % leads to about 12 %; a higher bar here would silently raise the report's. 10 % is 1 to 3 cm at the 13 to 33 cm of the table. |
| Both pass, and A5 and Amix pass the same limits | Build variant A. It is the simple one. |
| Both pass, A does not | Build variant B. |

When it is dropped, the orchestrator deletes this file at the branch end, notes the numbers in the runway, and marks NR-10 "dropped by its probe".
When it passes, the planner writes the numbers here and turns the sketch below into a full plan.
"tick fits exactly" is for information: if it is under about half, much of the error is not about keys, and a low fall is explained by that.

## Design sketch, if it passes

Written against the code as it will be after NR-3, NR-6, NR-7 and NR-9.

**On the wire.** A key change is an entry of the tick's `k_game_events` batch, not a message of its own: the batch goes out in nearly every tick anyway, is encoded once for all, and NR-3 delivers it on arrival. NR-7 has used all 8 forms of the head byte, but leaves bits 6 and 7 at 0. So head bit 6 set and all others 0 means "key change", always at the header tick. For that the encoder counts key changes when it picks the header tick; otherwise a batch whose only event is a late fire would date them too early.

| Field | Bytes |
|---|---|
| head | 1 |
| agent id, varint | 1 |
| held levels, the `u16` that `putHeld` writes in the snapshot | 2 |
| view yaw `u16`, view pitch `i16` | 4 |

8 bytes, not the report's 6, which had no room for the entry's kind. At 31 other players and 3.4 changes a second that is about 0.85 KB/s per client. Snapshots stay as they are.

**Host.** After the server step: one entry for each agent that is in the world before and after the step and whose movement levels (all of `HeldControls` but fire and melee) differ. Not for the delayed stream and not for recordings: both hold whole worlds. The entry tells no more than the next snapshot would. If snapshots ever hide enemies (ISSUE 26-12-22-30), the entries need the same filter.

**Client.** `GameClient` keeps, per remote agent, the changes with a tick after the newest snapshot that holds that agent.
- `applySnapshot` drops the changes at or before the snapshot's tick, and applies the others at their own ticks while it replays. Both variants need this.
- Variant A: a new change also takes effect in the next `predict` step.
- Variant B: a new change takes the agent from the predicted history of the tick before it, steps it alone up to the present with the new controls, and puts it into the history and the present world. `base_probe` measured 7.8 and 3.2 µs for such a step (`b1.txt`, `b2.txt`). At about 105 changes a second and 15 to 25 ticks each that is 5 to 21 ms a second, 0.5 to 2 % of a core.
- The own agent is never touched. An exact prediction without entries stays bit-identical.

**Limits a client enforces.** An entry is dropped when it names the own agent or an agent that is not in the predicted world, or when its tick is at or before the snapshot's. One with a tick after the present waits until the prediction gets there. The decoder refuses held bits that `HeldControls` does not have, the invalid thrust code, and a pitch beyond a quarter turn, as the snapshot decoder does. At most 32 kept changes per agent; the oldest goes first.

**With NR-3 (any order).** Entries carry absolute state, not differences, so the order of arrival does not matter: the changes of an agent are sorted by tick, and a repeated tick is ignored. A lost entry that is sent again usually comes after the next snapshot and is dropped by its tick. The reliable stream still resends it; that is the price of not opening a second lane.

**With NR-9 (snapshots spread over the five ticks).** The batch is the same for every client, but each client's newest snapshot is of another tick. So the host cannot leave out changes "that the snapshot has anyway"; the client's tick rule sorts them out. NR-9 does not change how early a change is known: each client still gets a snapshot every 5 ticks.

**Not in it.** View changes without a key change, jumps, dashes and shots; smoothing of the drawn body.

## Open questions

None. The probe and its decision rule settle whether the piece is built; until then this stays a draft.
