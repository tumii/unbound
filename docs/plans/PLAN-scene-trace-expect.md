# PLAN-scene-trace-expect: scenes state what must happen, `scene_trace` fails on it

Status: ready
Pair: normal (one module subtree and no sim, wire or threading change, but the core is a small expression parser and evaluator whose grammar a cold coder implements from this text; `low` would leave too many lexing and typing details to a low-effort pass)
Backlog source: `docs/plans/PLAN-RUNWAY-playtest-automation.md` piece PA-2 and its "Decisions taken" ("Expectations live in the scene script (PA-2)."); `docs/reports/2026-12-11-playtest-triage.md` §3 route (a); per-step routes in `docs/reports/2026-12-11-playtest-triage-tables.md`.
Concept sources: none (developer tooling; no `guidance/` row is touched).
Depends on: nothing unmerged. Runs beside PA-1 (`PLAN-playtest-check.md`, disjoint files).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

About 100 open playtest steps state a number or an order of events a machine could check from a `scene_trace` run (most of MOV, WPN and map traversal). Today `scene_trace` only prints a trace and checks determinism, so nothing can fail on a value and every such claim waits for a human.
This plan lets a scene script carry `# expect:` lines (bands and relations over the trace, never exact tuning values), makes `scene_trace --expect <script>` check them and exit 6 on a failure, and adds a Bazel macro that turns a scene script into a test in `bazel test //...`.
Four scenes prove it end to end and retire three playtest checks; the bulk conversion is PA-12.

## Scope

- In:
  - new leaf library `//tools/scene_viewer:scene_expect`: argv split, the expectation grammar, its evaluation over a trace text, the report line;
  - `scene_trace`: `--expect <path>`, `--expect-tag <tag>`, a report on stderr, exit 6;
  - Bazel: `rules_shell` as a direct module dep, `tools/scene_viewer/scene_test.bzl` with the macro `scene_trace_test`, the test main `tools/scene_viewer/run_scene_test.sh`;
  - the expectation-scene shape (one file: staging, `# expect` lines, optional pictures);
  - four scenes with expectations and a test target each: `trace_f_mine_alert.sh`, `trace_g_aim_lead.sh` (converted), `ski_board_e_lock_steer.sh` (converted, the mixed form with pictures), `trace_h_fall_landing.sh` (new);
  - the stale prose those four carry, corrected (see "Current state").
- Out (follow-ups, do not add):
  - converting `trace_a` to `trace_e` and the other scripts with numeric `Correct:` lines (PA-12, one small plan per area);
  - projectile records as expectation subjects: their ids are opaque 64-bit values (an explosion of `trace_f` names projectile `9223372041149743104`), so they need an ordinal naming rule first; projectiles stay reachable through `fire`, `explosion` and `despawn` events;
  - `and`/`or` inside a condition (several lines are already a conjunction; `ever (A and B)` is the one form missing);
  - `--expect` in `scene_viewer` or `scene_replay` (both keep refusing the unknown flag with exit 2);
  - any change to the trace format (`appendTrace`) or to `scene_runner.hpp`.

## Current state

- `tools/scene_viewer/scene_trace.cpp` (binary `//tools/scene_viewer:scene_trace`, `testonly`, `data = ["//maps:all"]`): parses argv with `parseSceneArgs`, loads map and config, and only when `script.trace_path` or `script.digest_path` is set steps ticks `0..lastSceneTick(script)` through `stepScene`, calling `appendTrace` after each step; then `--verify-determinism` runs `firstDivergingTick`. Exit codes (file comment, lines 20-26): 0 success, 2 bad argument, 4 runs diverge, 5 map, config or write failure. An unknown flag fails in `parseSceneArgs`: `scene_trace --out /dev/null --map flat --expect foo` prints `scene_trace: unknown argument '--expect'` and exits 2 (run for this plan).
- `appendTrace` (`tools/scene_viewer/scene_runner.hpp`, implementation `scene_runner.cpp:533-676`) writes per stepped tick: `tick <ns>` (the stepped world's tick, so the first record is `tick 10000000`, 10 ms, and the last is `(lastSceneTick + 1) * 10` ms), then positional space-separated lines:
  - `agent <id> <team> <x> <y> <z> <vx> <vy> <vz> <armor> <shield> <energy> <slot> <weapon> <items_ready> <arm_item> <skiing> <ski_locked> <ski_lock_assisting> <ski_preparing> <axis_x> <axis_y> <axis_z>` (mm, mm/s, 0/1, thousandths);
  - `projectile <id> <owner> <weapon> <x> <y> <z> <vx> <vy> <vz>`;
  - `deployable <id> <owner> <kind> <x> <y> <z> <hitpoints> <armed>` (`kind` one of `box`, `mine`, `protector`, `marker`);
  - `flag <index> <team> <phase> <holder> <x> <y> <z>` (`phase` one of `home`, `carried`, `flying`, `dropped`);
  - `event damage <source_owner> <target_agent> <amount> <source>`, `event death <killer> <victim>`, `event fire <owner> <projectile_id> <weapon>`, `event explosion <owner> <projectile_id> <weapon> <x> <y> <z>`, `event despawn <owner> <projectile_id> <weapon>`, `event melee <owner>`, `event deployable_damage <source_owner> <deployable_id> <amount>`, `event deployable_destroyed <killer> <deployable_id>`, `event flag <kind> <agent> <flag_team> <agent_team>`, `event buckler_block <source_owner> <target_agent> <absorbed> <weapon> <x> <y> <z> <dropped>`.
  The header documents the agent and event fields; the projectile, deployable and flag field orders above are read from the `.cpp`. A dead agent stops appearing.
- Scene scripts (`tools/scene_viewer/scenes/*.sh`, 231 files, no BUILD file there, so they are files of package `//tools/scene_viewer`): bash, `set -euo pipefail`, `cd "$(git rev-parse --show-toplevel)"`, then `bazel-bin/tools/scene_viewer/scene_trace` or `.../scene_viewer`. The `trace_*.sh` ones print `--trace -` and run `--verify-determinism` separately (the two cannot share an invocation). Their prose claims are unchecked; three are stale today (measured for this plan, below).
- Bazel 9.3.0 (`.bazelversion`); no `sh_test`, `sh_binary` or `rules_shell` load anywhere in the repo. `rules_shell` 0.6.1 is already resolved transitively (`MODULE.bazel.lock` lines 210-214; `MODULE.bazel.lock` is not tracked). Its `sh_test` (`@rules_shell//shell:sh_test.bzl`, `shell/private/sh_executable.bzl`): runfiles `collect_default = True` (so a `data` binary's own runfiles, here every map, come along), `env` values are location-expanded against `data` with short paths (`$(rootpath //tools/scene_viewer:scene_trace)` is `tools/scene_viewer/scene_trace`), and the entry point is a symlink made with `is_executable = True`, so the source script must be mode 755.
- A test runs with its working directory at the runfiles root of the main repository; `scene_trace` finds maps through `platform::resolveRuntimePath` (`src/unbound/platform/paths.hpp:18-24`: exe dir, `$RUNFILES_DIR/_main` or `<exe>.runfiles/_main`, then `.`), which `scene_viewer_smoke_test` already relies on when it spawns `scene_trace` from a test.
- `docs/status/maps.md` "Scene viewer" bullet describes `scene_trace`, `--trace`, `--digest`; nothing about expectations.
- Issues touched (not closed): `docs/issues/low-26-12-11-25-decide-mine-blast-ignores-friendly-fire.md` (mines are team-less; their blast hurts the placer's teammates), `docs/issues/low-26-12-11-24-decide-mine-arming-time.md` (3 s arming per suit). Neither decision is pinned by an expectation here.

Measured for this plan (the checked-out `bazel-bin/tools/scene_viewer/scene_trace`, built 2026-12-11 19:48 from `main`; no commit after 19:40 touches `src/unbound/physics`, `unbound/{physics,kinematics,state,game}` or `tools/scene_viewer`; HEAD `547e739`), each run with `--trace -` piped into `awk`:

| Scene | Observation |
|---|---|
| `trace_f_mine_alert.sh`, walker team 1 and walker team 2 (both identical) | deployable `1` (`mine`, x 2000, z 50) first at 670 ms with `armed` 0; `armed` 1 from 3660 ms; at 4010 ms `event explosion 0 <id> mine 2000 0 50`, `event deployable_destroyed 0 1` and `event damage 0 1 300 explosion` (walker's shield 500 to 200); last record 6010 ms (the `move:f:2000@4000` action ends at 6000 ms) |
| `trace_g_aim_lead.sh` (`aim_lead:1`) | `event damage 0 1` at 980, 1130, 1280, 1440, 2210 ms, `event death 0 1` at 2210 ms; digest `kill t_ms=2200 ... weapon=impaler_m`; `--digest - --verify-determinism` exit 0 |
| same with `aim_lead:1:120` | 20 `event fire`, no `event damage`, no `event death` |
| new fall: `--map flat --suit <s> --spawn-xy 0,0,60000 --until 6000` | light: armor 500 to 383 (23.4 % lost), top speed 32 747 mm/s at 3540 ms, one `event damage 0 0 117 environment` at 3550 ms; medium: 1500 to 1140 (24.0 %), 33 203 mm/s; heavy: 3500 to 2651 (24.3 %), 33 387 mm/s; shield untouched, no death, agent present to the last record (6010 ms) |
| `ski_board_e_lock_steer.sh` args | `ski_locked` 1 at every record 2500..3000 ms (first lock 1270 ms, last 3880 ms); z 19 799 mm at 3000, 16 277 at 4000, 14 249 at 4500, 14 118 at 5000, 14 134 at 5500 ms; lowest z of the run 14 000 mm (4740 ms); `skiing` 1 at every record 4000..5500 ms; `--verify-determinism` exit 0; the whole run (map load included) about 0.1 s |

Stale prose found by these runs (the coder corrects it in step 4):
- `trace_f_mine_alert.sh` says no `event damage` lands on the walker; the trace has `event damage 0 1 300 explosion` (mines are team-less, ISSUE 26-12-11-25).
- `ski_board_e_lock_steer.sh` gives z 19.3, 15.4, 14.0, 14.9, 14.4 m at 3000..5500 ms and "a little way up the far wall" at 5000 ms; the run gives 19.8, 16.3, 14.2, 14.1, 14.1 m and the suit stays on the floor after 4500 ms.

## Design

### Decisions

1. **Expectations are evaluated on the trace text**, parsed back from `appendTrace`'s lines, not on `WorldState`. The trace is the documented, human-read contract; the engine is a pure function of text, testable with hand-built traces, and depends on nothing but `std`. Drift between the field table and `appendTrace` is caught by a test that compares samples with the stepped world (test contract).
2. **`scene_trace` strips `--expect`/`--expect-tag` from argv before `parseSceneArgs`**, so `scene_script.hpp` (the grammar `scene_viewer` and `scene_replay` share) does not change and both keep refusing the flags with exit 2.
3. **Exit 6** means "an expectation failed". An authoring error (unreadable file, no applicable line, parse error, a time with no trace record) is exit 2 like any bad argument. Order when several apply: 2 for argv and file errors (before any run), 5, 4, then 2 for an `ERROR` result, then 6, else 0. A diverging run (4) wins over expectation results because they mean nothing then.
4. **Report on stderr, one line per applicable expectation**, pass lines included, so stdout stays free for `--trace -` and `--digest -`.
5. **Tags select variants.** `# expect:` lines apply to every `--expect` run of the file; `# expect[<tag>]:` lines only to runs given `--expect-tag <tag>`. Every expectation line of the file is parsed in every run (a typo in another variant's line still fails), only the applicable ones are evaluated. A run must evaluate at least one line: without a tag the file needs one untagged line, with tag `t` one line tagged `t`.
6. **Bands and relations only.** The grammar has no notion of a tuning constant; the scenes here use relations between samples, scene-time windows taken from the scene's own action times, and bands around a playtest step's stated design intent ("about a quarter"), never a value copied from a `suits.hpp` or `weapons.hpp` row.
7. **Bazel: `sh_test` from `rules_shell`**, added as a direct `bazel_dep` at the already-resolved 0.6.1 (no new download, no lock churn in git). A C++ spawner like `scene_viewer_smoke_test` would avoid the module dep but adds a compiled runner per test for what is `exec bash`. Linux only (`target_compatible_with`), like the smoke test.
8. **The test runs the scene script itself**, so the staging lives once, in the script. The macro sets `SCENE_TRACE` (the runfiles path of `scene_trace`) and `SCENE_SCRIPT`; the runner refuses a script with no `# expect` line or no `--expect` argument (a scene test that checks nothing must not pass). With `SCENE_TRACE` set a script skips its `git` `cd` and stops after its `--expect` runs, before any `scene_viewer` call (no GPU in a test).
9. **Determinism rides along**: expectation runs pass `--verify-determinism` in the same invocation (allowed: the report is on stderr).
10. The parsed expression tree is `std::variant` nodes evaluated with `std::visit` (GUIDELINES: no runtime polymorphism), private to `scene_expect.cpp`.

### Files

| File | Change |
|---|---|
| `MODULE.bazel` | `bazel_dep(name = "rules_shell", version = "0.6.1")` with a one-line comment (the `sh_test` behind `scene_trace_test`) |
| `tools/scene_viewer/scene_expect.hpp`, `.cpp` | new, std only |
| `tools/scene_viewer/scene_trace.cpp` | flags, trace pass also for `--expect`, report, exit codes, file comment |
| `tools/scene_viewer/BUILD.bazel` | `:scene_expect` library, `scene_trace` dep, `load` of the macro, four test targets |
| `tools/scene_viewer/scene_test.bzl` | new: `scene_trace_test` |
| `tools/scene_viewer/run_scene_test.sh` | new, mode 755 |
| `tools/scene_viewer/scenes/trace_f_mine_alert.sh`, `trace_g_aim_lead.sh`, `ski_board_e_lock_steer.sh` | expectation shape, `# expect` lines, prose fixes |
| `tools/scene_viewer/scenes/trace_h_fall_landing.sh` | new, mode 755 |

No new first-party dependency edge (`scene_expect` is std only, used inside `tools/scene_viewer`); `scripts/dependency_rules.txt` and MAP.md unchanged.

### The Bazel macro and runner

`tools/scene_viewer/scene_test.bzl`:

```python
load("@rules_shell//shell:sh_test.bzl", "sh_test")

def scene_trace_test(name, scene, size = "small", **kwargs):
    """A test that runs the scene script `scene` with SCENE_TRACE set; it passes when the script exits 0.

    The script must hold at least one `# expect` line and call scene_trace with `--expect` on itself
    (run_scene_test.sh refuses it otherwise); scene_trace exits 6 on a failed expectation.
    """
    sh_test(
        name = name,
        srcs = ["//tools/scene_viewer:run_scene_test.sh"],
        data = [scene, "//tools/scene_viewer:scene_trace"],
        env = {
            "SCENE_SCRIPT": "$(rootpath %s)" % scene,
            "SCENE_TRACE": "$(rootpath //tools/scene_viewer:scene_trace)",
        },
        size = size,
        target_compatible_with = ["@platforms//os:linux"],
        **kwargs
    )
```

`tools/scene_viewer/run_scene_test.sh` (mode 755; copyright line as in every script):

```bash
#!/usr/bin/env bash
# The test main of scene_trace_test (scene_test.bzl): runs the scene script SCENE_SCRIPT with
# SCENE_TRACE pointing at scene_trace, after checking that it states and checks expectations.
set -euo pipefail
scene="${SCENE_SCRIPT:?SCENE_SCRIPT is not set}"
if ! grep -Eq '^# expect(\[[a-z0-9_]+\])?: ' "$scene"; then
    echo "run_scene_test: $scene has no '# expect:' line" >&2
    exit 1
fi
if ! grep -q -e '--expect ' "$scene"; then
    echo "run_scene_test: $scene never passes --expect to scene_trace" >&2
    exit 1
fi
exec bash "$scene"
```

Targets in `tools/scene_viewer/BUILD.bazel` (after `load("//tools/scene_viewer:scene_test.bzl", "scene_trace_test")`): `trace_f_mine_alert_expect_test`, `trace_g_aim_lead_expect_test`, `trace_h_fall_landing_expect_test`, `ski_board_e_lock_steer_expect_test`, each `scene_trace_test(name = ..., scene = "scenes/<stem>.sh")`, size `small` (each run is well under a second).

### The expectation-scene shape

Every scene with expectations has this preamble and calls `scene_trace` like this; a mixed scene keeps its pictures after the test-mode exit:

```bash
set -euo pipefail
scene="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)/$(basename "${BASH_SOURCE[0]}")"
if [[ -z "${SCENE_TRACE:-}" ]]; then
    cd "$(git rev-parse --show-toplevel)"
fi
trace="${SCENE_TRACE:-bazel-bin/tools/scene_viewer/scene_trace}"

args=( ... )
"$trace" --out /dev/null "${args[@]}" --expect "$scene" --verify-determinism

# Pictures and the printed trace need a display or a reader; a test stops here.
if [[ -n "${SCENE_TRACE:-}" ]]; then
    exit 0
fi
bazel-bin/tools/scene_viewer/scene_viewer --out "$out" "${args[@]}"
```

The `# expect` lines sit in the top comment block next to the prose `Correct:` they make checkable; the prose keeps what the art critic judges and drops the numbers the lines now carry.

### The four scenes (lines verbatim; each holds on the measured runs above)

`trace_f_mine_alert.sh`: loop `for walker_team in 1 2`, the walker spec becoming `--agent "suit=light,team=${walker_team},x=8000"`, one `--expect` run per team; the by-hand `--trace -` print of team 1 moves after the test-mode exit. Prose: the sentence "no `event damage` lands on it" becomes "the blast lands on the walker too: mines are team-less (ISSUE 26-12-11-25)"; the rest stays.

```
# expect: first(deployable1.armed == 0 during start..end) < first(deployable1.armed == 1 during start..end)
# expect: first(explosion[weapon=mine] during start..end) > first(deployable1.armed == 1 during start..end)
# expect: first(explosion[weapon=mine] during start..end) in [4000ms, 4100ms]
# expect: count(deployable_destroyed[deployable_id=1] during start..end) == 1
```
(Margins: placed unarmed at 670 ms, armed at 3660, blast at 4010, one tick after the walker's retreat starts at the scene's own 4000 ms action; for both teams.)

`trace_g_aim_lead.sh`: two runs, `--expect-tag lead` with the existing args (keeps `--digest -`) and `--expect-tag lag` with `aim_lead:1:120` in place of `aim_lead:1` (no digest). Prose: "Correct" gains the lag sentence of P-REP-19 ("with `:120` the bolts trail the strafer and miss: the lag trails a crossing target by design").

```
# expect[lead]: count(death[killer=0,victim=1] during start..end) == 1
# expect[lag]: count(fire[owner=0] during start..end) >= 1
# expect[lag]: count(damage[source_owner=0,target_agent=1] during start..end) == 0
```

`trace_h_fall_landing.sh` (new; prose: "Each suit falls from rest 60 m above the flat floor (`--spawn-xy 0,0,60000`, as after jetting straight up 60 m) and lands flat without ski. Correct: about a quarter of the armor gone at about 33 m/s, alive. Wrong: dead. Over-corrected: nothing lost."): loop `for suit in light medium heavy`, args `--map flat --suit "$suit" --spawn-xy 0,0,60000 --until 6000`, one `--expect` run per suit, no pictures.

```
# expect: (agent0.armor@start - agent0.armor@end) / agent0.armor@start in [20%, 30%]
# expect: max(agent0.speed during start..end) in [30m/s, 36m/s]
# expect: count(death during start..end) == 0
```
(Measured 23.4 / 24.0 / 24.3 % and 32.7 / 33.2 / 33.4 m/s; 36 m/s lies above the drag-free 34.3 m/s of a 60 m fall.)

`ski_board_e_lock_steer.sh`: one shared `args` array (everything but `--out`), the expect run, the test-mode exit, then the existing `scene_viewer` call with `--out "$out" "${args[@]}"`. Prose: the sentence listing z values goes; "Correct/Wrong" stay.

```
# expect: always agent0.ski_locked == 1 during 2500..3000
# expect: agent0.z@3000 > agent0.z@4000
# expect: agent0.z@4000 > agent0.z@4500
# expect: agent0.z@4500 - min(agent0.z during start..end) < 1m
# expect: never agent0.ski_locked == 1 during 4000..5500
# expect: always agent0.skiing == 1 during 4000..5500
```
(Margins: z 19.8 > 16.3 > 14.2 m; 249 mm above the run's lowest point; last lock 3880 ms.)

### Public API sketch

`tools/scene_viewer/scene_expect.hpp` (namespace `unbound::tools`; std only):

```cpp
// Expectations a scene script states about its own scene_trace run, and their check.
//
// Lines. In the scene file, a line that starts (column 0) with `# expect:` or `# expect[<tag>]:`
// (`<tag>` is [a-z0-9_]+) followed by one space holds one expectation, the rest of the line. Any
// other line is ignored (`# Expect ...`, `#expect:`, ` # expect:`, `# expected ...` included). A
// line that starts with `# expect[` but has a malformed tag is a parse error.
//
// Records. The trace (appendTrace, scene_runner.hpp) is read as records: each `tick <ns>` line
// opens a record at time ns / 1'000'000 ms; the lines up to the next `tick` belong to it. Record
// times are 10, 20, ... ms. `start` is the first record's time, `end` the last one's. An event line
// happens at its record's time. Lines before the first `tick` and lines with another first word
// are ignored.
//
// Subjects and fields (positional fields of appendTrace's lines, named). A subject is written with
// its number attached: `agent<id>` (the line's id), `deployable<id>` (the line's id), `flag<index>`
// (the line's index). Token fields (marked T) hold a word, all others a number.
//   agent:      team x y z vx vy vz armor shield energy slot weapon(T) items_ready arm_item(T)
//               skiing ski_locked ski_lock_assisting ski_preparing axis_x axis_y axis_z, and the
//               derived speed = sqrt(vx² + vy² + vz²), hspeed = sqrt(vx² + vy²)
//   deployable: owner kind(T) x y z hitpoints armed
//   flag:       team phase(T) holder x y z
// Events, `<kind>` then its fields in trace order:
//   damage: source_owner target_agent amount source(T)      death: killer victim
//   fire: owner projectile_id weapon(T)                     explosion: owner projectile_id weapon(T) x y z
//   despawn: owner projectile_id weapon(T)                  melee: owner
//   deployable_damage: source_owner deployable_id amount    deployable_destroyed: killer deployable_id
//   flag: kind(T) agent flag_team agent_team                buckler_block: source_owner target_agent
//                                                             absorbed weapon(T) x y z dropped
// Units are the trace's: mm, mm/s, ms (times), plain counts and 0/1.
//
// Grammar (whitespace between tokens is free; keywords lowercase):
//   expectation := relation | ("always" | "never" | "ever") relation "during" window
//   relation    := expr cmp expr | expr "in" "[" expr "," expr "]"        (inclusive band)
//   cmp         := "<" | "<=" | ">" | ">=" | "==" | "!="
//   expr        := term { ("+" | "-") term }       term := unary { ("*" | "/") unary }
//   unary       := "-" unary | primary
//   primary     := number | "(" expr ")" | sample | aggregate | word
//   number      := digits ["." digits] [unit]       (unit attached, no space; a "." must be
//                                                    followed by a digit, so 4000..4100 is a window)
//   unit        := "mm" | "m" (×1000) | "mm/s" | "m/s" (×1000) | "km/h" (×1000/3.6)
//                | "ms" | "s" (×1000) | "%" (×0.01)  (longest match; no dimension check)
//   sample      := subject "." field ["@" time]     ("@" is required outside a quantified relation
//                                                    and outside first/last; inside them a sample
//                                                    without "@" reads the record being tested;
//                                                    the `subject.field` and `event.field` inside
//                                                    min/max/sum take no "@")
//   aggregate   := ("min" | "max") "(" subject "." field "during" window ")"
//                | "count" "(" event "during" window ")"
//                | ("sum" | "min" | "max") "(" event "." field "during" window ")"
//                | ("first" | "last") "(" (event | relation) "during" window ")"
//   event       := kind ["[" filter {"," filter} "]"]     filter := field "=" value
//   window      := time ".." time                   time := number (bare, "ms" or "s") | "start" | "end"
//   word        := [a-z_][a-z0-9_]* that is no keyword (a token literal)
// Inside first/last, an event kind name as the first token starts an event; anything else a relation.
//
// Static rules (parse errors): an unknown subject kind, field, event kind or filter field; a token
// field in arithmetic, in min/max/sum or with < <= > >=; a token compared with a number; a word
// compared with a word; a word anywhere but as an operand of == or != against a token field; a time
// that is not a whole multiple of 10 ms after its unit, or with a unit other than ms or s; a number
// with an unknown unit or with a letter right after its unit; a sample without "@" where "@" is
// required; a window whose two numeric ends are in the wrong order; anything left after the
// expectation.
//
// Values. Numbers are doubles. A value can be absent: a sample of a subject missing from its record,
// min/max over no record or no event, first/last with no match, a division by zero; arithmetic
// with an absent operand is absent. count and sum over nothing are 0. first/last give the matching
// record's time in ms. A filter matches when the event's field text equals the value text exactly.
// A token field compares as text.
//
// Truth. A relation with an absent operand is false. `always R during W` holds when R holds at every
// record of W, `never` when it holds at none, `ever` when it holds at one at least. A window selects
// the records whose time t satisfies a <= t <= b (`start`/`end` resolved first).

/// \brief scene_trace's own two flags, split off its argv before `parseSceneArgs` sees the rest.
struct ExpectArgs {
    /// `--expect <path>`; empty when not given.
    std::string path;
    /// `--expect-tag <tag>`; empty when not given.
    std::string tag;
    /// Every other argument, in its original order.
    std::vector<std::string_view> rest;
};

/// \brief Removes `--expect <path>` and `--expect-tag <tag>` (each anywhere, in any order) from
///   `args`.
/// \detail The argument after a flag is its value whatever it looks like. Errors, as the returned
///   string: a flag as the last argument `"'--expect' needs a value"` / `"'--expect-tag' needs a
///   value"`; a flag given twice `"--expect given twice"` / `"--expect-tag given twice"`; a tag
///   that is not [a-z0-9_]+ `"invalid --expect-tag '<v>'"`; `--expect-tag` without `--expect`
///   `"--expect-tag needs --expect"`. Pure.
/// \pre None; every input either splits or returns an error.
[[nodiscard]] std::variant<ExpectArgs, std::string> splitExpectArgs(
    std::vector<std::string_view> const& args);

/// \brief Where and why parsing an expectation file failed.
struct ExpectParseError {
    /// 1-based line of the file; 0 for a whole-file error.
    int line = 0;
    std::string message;
};

/// \brief The parsed expectations of one file that apply to one run, in file order.
/// \detail Opaque; its representation is scene_expect.cpp's.
class ExpectationSet {
public:
    /// \brief How many expectations apply to the run (at least one for a parsed set).
    [[nodiscard]] std::size_t size() const;
    // private: the parsed lines (line number, text, tree), filled by parseExpectations
};

/// \brief Parses every expectation line of `file_text` and keeps the ones that apply to a run with
///   `tag` (empty: no tag): untagged lines always, lines tagged `tag` when `tag` is not empty.
/// \detail Every expectation line is parsed, applicable or not; the first error in file order is
///   returned with its line. Whole-file errors (line 0): without a tag and no untagged line
///   `"no '# expect:' line"`; with a tag and no line tagged with it `"no '# expect[<tag>]:' line"`.
///   An expectation's text is the line after the `: ` with trailing whitespace removed. Pure.
/// \pre `tag` is empty or [a-z0-9_]+ (splitExpectArgs guarantees it).
[[nodiscard]] std::variant<ExpectationSet, ExpectParseError> parseExpectations(
    std::string_view file_text, std::string_view tag);

/// \brief The outcome of one expectation.
enum class ExpectVerdict : std::uint8_t {
    k_pass,
    /// The relation or quantifier does not hold on the trace.
    k_fail,
    /// The expectation cannot be evaluated on this trace: a sample time with no record, a window
    /// selecting no record, `start` after `end` in a window, an empty trace.
    k_error,
};

/// \brief One evaluated expectation.
struct ExpectResult {
    /// 1-based line in the file.
    int line = 0;
    /// The expectation text as parsed.
    std::string text;
    ExpectVerdict verdict = ExpectVerdict::k_pass;
    /// Empty for a pass; for a fail or an error a non-empty human-readable reason (the compared
    /// values, the first offending record's time, or which operand was absent).
    std::string detail;
};

/// \brief Evaluates `set` on `trace` (appendTrace's text): one result per expectation, in file
///   order.
/// \detail Semantics as in the file comment. Pure.
/// \pre `trace` is appendTrace output (or hand-built in its format); field counts per line as
///   listed in the file comment.
[[nodiscard]] std::vector<ExpectResult> evaluateExpectations(ExpectationSet const& set,
                                                             std::string_view trace);

/// \brief The report line scene_trace prints on stderr for `result`, without a newline:
///   `scene_trace: <path>:<line>: pass: <text>`, `scene_trace: <path>:<line>: FAIL: <text>
///   (<detail>)` or `scene_trace: <path>:<line>: ERROR: <text> (<detail>)`. Pure.
[[nodiscard]] std::string formatExpectResult(std::string_view path, ExpectResult const& result);
```

`scene_trace` (file comment of `scene_trace.cpp`, the binary contract the tester pins through `scene_viewer_smoke_test`):
- `--expect <path>` reads the file at `path` (as given, relative to the working directory) and checks its applicable expectations on this run's trace; `--expect-tag <tag>` selects the tagged lines. Both are split off before the scene grammar, so `scene_viewer` refuses them as unknown arguments (exit 2).
- With `--expect` the scene is stepped and traced even without `--trace` or `--digest`.
- Messages: `scene_trace: cannot read '<path>'` (exit 2); a parse error `scene_trace: <path>:<line>: <message>` or, for line 0, `scene_trace: <path>: <message>` (exit 2), both before the map loads; after the run one `formatExpectResult` line per applicable expectation on stderr, in file order, before the determinism check.
- Exit codes: 0 success; 2 bad argument, unreadable or unparsable expectation file, or an expectation `ERROR`; 4 the two runs diverged; 5 map, config or write failure; 6 an expectation failed. When several apply: argv and file errors (2) first, then 5, then 4, then an `ERROR` (2), then 6.

### Blast radius

| Changed | Target | Dependents (`bazel query 'rdeps(//..., <target>)' \| wc -l`) |
|---|---|---|
| `scene_trace.cpp` | `//tools/scene_viewer:scene_trace` | 2 today (itself, `scene_viewer_smoke_test`); 6 after the four expect tests |
| `scene_expect.hpp` (new) | `//tools/scene_viewer:scene_expect` | 0 today; `scene_trace`, its dependents and the tester's `scene_expect_test` after |
| `MODULE.bazel` | the root module | re-analysis of the whole graph once, no rebuild (rules_shell is already the resolved version) |

No shared header changes: `scene_runner.hpp` (27 dependents, `//:smoke` among them) and `scene_script.hpp` stay untouched. Size: 12 files (4 of them scene scripts), one module subtree plus `MODULE.bazel`, about 100-130 coder turns.

### Derived data

None: no sim, trace, wire, snapshot, map or kernel-hash change. The four scenes' expectations depend on today's mine, lead-aim, fall-damage and ski-lock behaviour; a later change of that behaviour that breaks a band fails the scene's test, which is the point.

## Acceptance criteria

- `bazel test //tools/scene_viewer:all` passes, including `trace_f_mine_alert_expect_test`, `trace_g_aim_lead_expect_test`, `trace_h_fall_landing_expect_test` and `ski_board_e_lock_steer_expect_test`; `tools/run_tests.sh`, `python3 scripts/unused_deps.py --check`, `scripts/dependency-graph.sh --check` and `python3 scripts/check_docs_refs.py --check` pass.
- Each of the four scenes holds its `# expect` lines exactly as in "The four scenes", calls `scene_trace` with `--expect "$scene" --verify-determinism` (`trace_g` once per tag), and follows the expectation-scene shape; `trace_f` runs both walker teams, `trace_h` all three suits.
- `scene_trace.cpp`'s file comment lists `--expect`, `--expect-tag`, exit 6 and the precedence of "Public API sketch"; `scene_trace` evaluates expectations from `scene_expect.hpp` only (no second parser).
- `run_scene_test.sh` and `trace_h_fall_landing.sh` are mode 755 in git; `run_scene_test.sh` exits 1 with its message for a script without an `# expect` line or without `--expect`.
- After `bazel build //tools/scene_viewer:scene_trace`, each of the four scripts run from the repo root with no environment set exits 0 (the three non-pictures scripts entirely in the sandbox; `ski_board_e_lock_steer.sh` reaches its `scene_viewer` call only outside it).
- The stale prose of "Current state" is gone: `trace_f` names the walker's damage and ISSUE 26-12-11-25; `ski_board_e` lists no z values.
- `MODULE.bazel` has `bazel_dep(name = "rules_shell", version = "0.6.1")`; no other module change.
- `scene_runner.hpp`, `scene_script.hpp`, `scene_runner.cpp` and `scene_viewer.cpp` are unchanged.

## Test contract

The tester writes `tools/scene_viewer/scene_expect_test.cc` (`cc_test` `scene_expect_test`, deps `:scene_expect`, plus `:scene_runner`, `:scene_script`, `//src/unbound/config`, `//src/unbound/testing:map_fixtures` for the drift test) and adds `scene_trace` cases to `scene_viewer_smoke_test.cc`. Traces are hand-built strings in appendTrace's format unless stated.

`splitExpectArgs`:
- no flag: `path` and `tag` empty, `rest` equals `args`;
- `--expect p` first, in the middle, last pair; with `--expect-tag t` before or after it: both removed, `rest` keeps the others' order;
- each documented error, with its exact string: `--expect` last, `--expect-tag` last, either twice, tag `Bad`, tag `a-b`, empty tag, `--expect-tag` alone.

`parseExpectations`:
- line selection: `# expect:` counts; `# Expect:`, `#expect:`, ` # expect:`, `# expected x` do not (a file with only those is the line-0 error); untagged lines apply with and without a tag; `# expect[a]:` applies only with tag `a`; `size()` counts the applicable lines;
- whole-file errors: no untagged line without a tag; tag `b` with no `[b]` line although `[a]` and untagged lines exist;
- a syntax error in a line of another tag fails the run with that line's number;
- static rules, one case each, with the 1-based line: unknown subject (`robot0.z@10`), unknown field (`agent0.height@10`), unknown event kind, unknown filter field, `agent0.weapon@10 + 1`, `agent0.weapon@10 < disc`, `agent0.weapon@10 == 3`, `disc == disc`, time `@15`, time `@1m`, unit `3q`, `agent0.z > 1` (no `@` outside a quantifier), window `200..100`, trailing `== 1 1`, malformed tag `# expect[A]: 1 == 1`;
- accepted forms (parse succeeds): every grammar production at least once, `4000..4100`, `4.1s`, `150km/h`, `20%`, a filter list, `first(<relation> during ...)`, a word against a token field with `==` and `!=`.

`evaluateExpectations`:
- comparators: each of `< <= > >= == !=` true and false on integer fields; a band holds at both edges and fails one unit outside each (integer mm values, e.g. edge `1000`, cases 999, 1000, 1001 against `[1000, 2000]`; and 1999/2000/2001);
- units: `1m` equals a 1000 mm field; `36km/h` equals a 10000 mm/s velocity; `20%` equals `0.2`; `1s` and `1000ms` name the same record;
- samples: `@start`, `@end`, a middle time; a time between records or past `end` is `k_error`; a subject missing at its time (agent line absent) gives `k_fail` with a non-empty detail;
- derived fields: `speed` and `hspeed` from a 3-4-12 velocity (13 and 5);
- aggregates: `count`/`sum` with no match are 0; `min`/`max` over records and over event fields; `first`/`last` of an event and of a relation return the record time; no match gives `k_fail`; filters match by exact text (`target_agent=1` does not match `11`);
- event time is the preceding `tick` line's record (two events in one record share its time);
- quantifiers: `always`/`never`/`ever` true and false cases; a subject absent at some record fails `always` and passes `never`;
- arithmetic: precedence (`1 + 2 * 3 == 7`), unary minus, parentheses; division by zero is absent, so the relation fails;
- tokens: `agent0.weapon@end == disc` and `!=`, `flag0.phase@end == dropped`, `explosion[weapon=mine]` filter;
- windows: `start..end`, a window selecting no record is `k_error`, a window that resolves to `start` after `end` is `k_error`; an empty trace gives `k_error` for every expectation;
- results: one per applicable expectation, in file order, with the file's line numbers and the parsed text; `detail` empty exactly for passes;
- drift guard (real trace): build a flat scene with `buildSceneSetup` (two agents, a `--flags` or `--flag-ahead` flag, a placed mine via `throw_hold` on `--grenade ground_mine:explosive`), step it with `stepScene` and `appendTrace`, then for each numeric agent, deployable and flag field the expectation `<subject>.<field>@end == <value read from the final WorldState>` (the value formatted into the line) passes.

`formatExpectResult`: the three exact shapes for pass, fail and error.

`scene_trace` through the binary (`scene_viewer_smoke_test`, expectation files written to `testing::TempDir()`, `--map flat`): a passing file exits 0 with one `pass` line per applicable expectation on stderr and nothing extra on stdout; one failing line exits 6 and its stderr line starts `scene_trace: <path>:<line>: FAIL: `; a parse error exits 2 naming `<path>:<line>`; an unreadable path exits 2; an `ERROR` (sample past `end`) exits 2; a tagged run evaluates untagged plus its tag's lines only; `--expect` with `--trace -` writes the trace to stdout and the report to stderr; `scene_viewer` given `--expect` exits 2.

Smoke scenario: the four `*_expect_test` targets are the end-to-end path (macro, runner, script, `scene_trace`, engine, exit code) and need no extra test.

Do not test: the detail wording beyond non-empty; the parsed tree or any internal type; exact damage, speed or arming values of the game (the scenes' bands are the scenes' business, not the engine's); determinism by calling a pure function twice.

## Playtest steps

No new step: everything this plan delivers is checked by tests.

Supersedes, for the orchestrator to apply at merge:
- P-MOV-25: delete bullet 1 ("Jet straight up about 60 m and fall flat onto open ground ...") whole; `trace_h_fall_landing_expect_test` asserts it for light, medium and heavy.
- P-WPN-02: delete the clause "a teammate or enemy stepping in then out detonates it as they leave;" from bullet 1; `trace_f_mine_alert_expect_test` asserts it for a teammate and an enemy. The rest of the bullet (no placer grace, standing on it, pistol shot, chain, the 3 s judgement for ISSUE 26-12-11-24) stays.
- P-REP-19: drop "the digest reads a `kill` line (Alpha kills Bravo with impaler_m at about 2.2 s)" and, in Correct, "and the bolts trail the target and miss (no kill)"; `trace_g_aim_lead_expect_test` asserts both outcomes. The scene_viewer pictures (lead turn-in, smoothing with `:120`, Wrong, Over-corrected) stay for the art critic.

## Sequencing

1. **Bazel plumbing.** `MODULE.bazel` dep; `scene_test.bzl`; `run_scene_test.sh` (mode 755); the `load` line in `tools/scene_viewer/BUILD.bazel`. No test target yet. Green: `bazel build //tools/scene_viewer/...`.
2. **Engine.** `scene_expect.hpp/.cpp` and the `cc_library` `scene_expect` (no `testonly` needed; `visibility` like the siblings). The tester can start once the header is final.
3. **`scene_trace` wiring.** `:scene_expect` in its deps; `splitExpectArgs` before `parseSceneArgs`; read and parse the file before the map loads; trace pass also when `--expect` is set; report; exit codes; file comment.
4. **Scenes and targets**, one commit each, the target added with its scene: `trace_h_fall_landing.sh` (new), `trace_g_aim_lead.sh`, `trace_f_mine_alert.sh`, `ski_board_e_lock_steer.sh`, each with its prose correction.

Every step builds on its own. Disjoint from PA-1 (`scripts/check_docs_refs.py`); conflicts only with a plan that edits `MODULE.bazel` or `tools/scene_viewer/BUILD.bazel` at the same time.

Docs the orchestrator updates at merge: `docs/status/maps.md` "Scene viewer" bullet (expectations, `--expect`/`--expect-tag`, exit 6, `scene_trace_test` and the expectation-scene shape, `SCENE_TRACE`); the runway's state line (PA-2 landed; PA-12 can convert route (a) steps).

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises carry a probe result: the four scenes' expectations were measured on the current binary (table in "Current state"); no geometry premise beyond them. Derived data listed (none).
- [x] Playtest steps hold only what a human must see, in absolute terms, and name the steps they supersede.
- [x] Playtest and issue IDs are free or exist; scene shot times are 10 ms multiples; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (pure `stepWorld`, fixed-point state, affine time).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
