#!/usr/bin/env python3
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

"""The perf gate: the CPU bench scenarios, or with --render the scene_viewer GPU frames, K runs
each, judged on the mean against a stored per-machine baseline with compare.py --stats mean.

usage: python3 tools/bench/perf_gate.py {check,record} MACHINE [--render {dgpu,igpu}] [--no-build]
                                         [--keep DIR] [--baselines DIR]

`check` answers pass or regressed against tools/bench/baselines/MACHINE (MACHINE-G with --render
G); `record` stores a baseline only when its own runs agree. Run it from the repo root. Exit codes:
0 pass or recorded, 1 regressed, 2 usage or missing baseline, 3 environment refused (other machine,
busy, too noisy to record; with --render also no /dev/dri, a run on the wrong GPU, or on a GPU other
than the baseline's), 4 build or scenario failure (with --render also a scene_viewer failure or a
scene that drew nothing).
"""

import argparse
import collections
import copy
import json
import os
import re
import shutil
import statistics
import subprocess
import sys
import tempfile

# ISSUE 26-12-22-71 the laser scenario's cost is not settled against its limit
SCENARIOS = ("skatepark_baseline", "skatepark_debris", "skatepark_firefight",
             "skatepark_knowledge", "skatepark_laser", "skatepark_rope")
RUNS = 3
UNTIL_MS = 30000
THRESHOLD_PERCENT = 10.0
FLOOR_US = 50.0
RENDER_FRAMES = 300
MOVING_FROM_MS = 1000   # first timed tick 100; ticks 0..99 are the warm-up
MOVING_UNTIL_MS = 3990  # last tick 399: (MOVING_UNTIL_MS - MOVING_FROM_MS) // 10 + 1 == RENDER_FRAMES
RENDER_THRESHOLD_PERCENT = 20.0
RENDER_FLOOR_US = 200.0
STAT_KEYS = ("mean", "p50", "p95", "p99", "max")

HERE = os.path.dirname(os.path.abspath(__file__))
REPO_ROOT = os.path.dirname(os.path.dirname(HERE))
DEFAULT_BASELINES = os.path.join(HERE, "baselines")
MACHINE_PATTERN = re.compile(r"[a-z0-9][a-z0-9-]*")

# G -> (MESA_VK_DEVICE_SELECT value, substring the device name must contain): machine facts of the
# developer's box.
GPUS = {"dgpu": ("1002:747e", "RX 7700 XT"), "igpu": ("1002:164e", "RAPHAEL_MENDOCINO")}

BUILD_FAILED = {None: "perf_gate: bazel build //tools/bench failed",
                "dgpu": "perf_gate: bazel build //tools/scene_viewer:scene_viewer failed",
                "igpu": "perf_gate: bazel build //tools/scene_viewer:scene_viewer failed"}

DEVICE_MARKER = "[render] GPU device: "
SCENE_VIEWER = "bazel-bin/tools/scene_viewer/scene_viewer"

FLAT = ["--map", "flat", "--suit", "light", "--spawn-xy", "-1500,0", "--camera", "free",
        "--camera-frame", "world", "--camera-at", "0,0,1700", "--look-at", "11000,0,1000",
        "--at", "100"]

# One measuring suite: scenario `names`, `run_once(name, out_dir)` (the summary, None after printing
# why not, or a Refusal raised), `build()`, the compare rule, the PASS line's noun `label`,
# `warm_up(work)` (None, or runs once and returns the device name), and `machine_fields(device)`
# (the extra machine.json fields of a record).
Suite = collections.namedtuple(
    "Suite", "names run_once build threshold_percent floor_us label warm_up machine_fields")


class Refusal(Exception):
    """An environment refusal raised while measuring; `code` is the exit status."""

    def __init__(self, message, code):
        super().__init__(message)
        self.code = code


def median_stats(rows):
    """The per-key median of the statistics dicts in `rows`, in the shape of rows[0]."""
    result = dict(rows[0])
    for key in STAT_KEYS:
        if key in rows[0]:
            result[key] = statistics.median(row[key] for row in rows)
    return result


def scope_key(thread, index):
    """The (name, occurrence index of that name in the thread) key of scope `index`."""
    name = thread["scopes"][index]["name"]
    occurrence = sum(1 for earlier in thread["scopes"][:index] if earlier["name"] == name)
    return (name, occurrence)


def median_summary(summaries):
    """The element-wise median of profile summaries, in the first summary's shape.

    Threads and scopes are those of summaries[0], in its order. A scope is matched across summaries
    by (thread name, scope name, occurrence index of that name in the thread). Each of mean, p50,
    p95, p99 and max of `frame_us` and of every `per_frame_us` is the median (statistics.median)
    over the summaries that hold the row. Every other field is copied from summaries[0]. The
    inputs are not modified.
    Pre: `summaries` is non-empty and each has the summary shape; otherwise ValueError.
    """
    if not summaries:
        raise ValueError("median_summary: no summaries")
    try:
        result = copy.deepcopy(summaries[0])
        for thread in result["threads"]:
            peers = []
            for summary in summaries:
                for other in summary["threads"]:
                    if other["name"] == thread["name"]:
                        peers.append(other)
                        break
            thread["frame_us"] = median_stats([peer["frame_us"] for peer in peers])
            indexed = [{scope_key(peer, i): scope for i, scope in enumerate(peer["scopes"])}
                       for peer in peers]
            for i, scope in enumerate(thread["scopes"]):
                key = scope_key(thread, i)
                rows = [index[key]["per_frame_us"] for index in indexed if key in index]
                scope["per_frame_us"] = median_stats(rows)
    except (KeyError, TypeError, IndexError, statistics.StatisticsError) as error:
        raise ValueError(f"median_summary: malformed summary ({error})") from error
    return result


def machine_identity(cpuinfo_text, nproc):
    """{"cpu": the value of the first `model name` line of /proc/cpuinfo text, stripped, or
    "unknown" when there is none; "nproc": nproc}."""
    cpu = "unknown"
    for line in cpuinfo_text.splitlines():
        if line.startswith("model name"):
            _, _, value = line.partition(":")
            cpu = value.strip()
            break
    return {"cpu": cpu, "nproc": nproc}


def busy(load_1min, nproc):
    """True when load_1min > nproc / 2. Pre: nproc >= 1."""
    return load_1min > nproc / 2


def this_machine():
    """The machine_identity of the running machine."""
    try:
        with open("/proc/cpuinfo", encoding="utf-8") as handle:
            text = handle.read()
    except OSError:
        text = ""
    return machine_identity(text, os.cpu_count() or 1)


def read_json(path):
    """The parsed JSON file at `path`."""
    with open(path, encoding="utf-8") as handle:
        return json.load(handle)


def write_json(path, data):
    """Writes `data` as JSON to `path`, creating its directory."""
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "w", encoding="utf-8") as handle:
        json.dump(data, handle, indent=1)
        handle.write("\n")


def build_bench():
    """Runs `bazel build //tools/bench`; True on success."""
    return subprocess.run(["bazel", "build", "//tools/bench"], cwd=REPO_ROOT, check=False).returncode == 0


def run_scenario_once(scenario, out_dir):
    """Runs one scenario script into out_dir; the summary on success, None after printing why not."""
    script = os.path.join(HERE, "scenarios", scenario + ".sh")
    env = dict(os.environ, UNTIL_MS=str(UNTIL_MS))
    done = subprocess.run([script, out_dir], cwd=REPO_ROOT, env=env, check=False,
                          stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
    summary_path = os.path.join(out_dir, "summary.json")
    if done.returncode != 0 or not os.path.isfile(summary_path):
        print(f"perf_gate: scenario {scenario} failed (exit {done.returncode}) in {out_dir}", file=sys.stderr)
        print(done.stdout[-2000:], file=sys.stderr)
        return None
    return read_json(summary_path)


CPU_SUITE = Suite(SCENARIOS, run_scenario_once, build_bench, THRESHOLD_PERCENT, FLOOR_US, "scenarios",
                  None, lambda device: {"until_ms": UNTIL_MS, "runs": RUNS})


def run_compare(base_dir, new_dir, capture, suite=CPU_SUITE):
    """Runs compare.py with the suite's rule; (exit status, its stdout when `capture`, else None)."""
    command = [sys.executable, os.path.join(HERE, "compare.py"), base_dir, new_dir, "--stats", "mean",
               "--threshold-percent", str(suite.threshold_percent), "--floor-us", str(suite.floor_us)]
    done = subprocess.run(command, check=False, stdout=subprocess.PIPE if capture else None, text=True)
    return done.returncode, done.stdout


def run_all(work, runs_per_scenario, suite=CPU_SUITE):
    """Runs every scenario of `suite` `runs_per_scenario` times into work/<scenario>/run<i>;
    {scenario: [summaries]}, or None when a run failed. A Refusal of the suite's run propagates."""
    result = {}
    for scenario in suite.names:
        result[scenario] = []
        for i in range(1, runs_per_scenario + 1):
            summary = suite.run_once(scenario, os.path.join(work, scenario, f"run{i}"))
            if summary is None:
                return None
            result[scenario].append(summary)
    return result


def prepare_work(keep):
    """The work directory: `keep` (created) or a fresh temporary one."""
    if keep is None:
        return tempfile.mkdtemp(prefix="perf_gate_")
    os.makedirs(keep)
    return keep


def environment_refusal():
    """The refusal message when this machine is busy, else None."""
    nproc = os.cpu_count() or 1
    load = os.getloadavg()[0]
    if busy(load, nproc):
        return f"perf_gate: machine busy (load {load:.2f} on {nproc} CPUs), not measuring"
    return None


def render_scenarios():
    """Scene name -> scene_viewer arguments (without --out and --bench-frames) of the static render
    scenes (the moving ones are moving_scenarios()), in run order:
    empty, core16_face, core16_back, core16_body, core16_far, deep16_face, core16_face_720,
    drydock_third, drydock_top. Every list holds exactly one --size: 1280x720 for core16_face_720,
    1920x1080 for the others. The six grid scenes (the names containing "16") hold 16 --agent
    values each, `empty` and the two drydock scenes none. Every grid agent's x is negative in
    core16_back and positive in the other grid scenes; its team is 2 in deep16_face and 1 in the
    others. The flat scenes carry --suit-model body in core16_body and --suit-model mesh in the
    others."""

    def grid(x0, team, sign):
        arguments = []
        for dx in (0, 1500, 3000, 4500):
            for y in (-2250, -750, 750, 2250):
                arguments += ["--agent", f"suit=heavy,team={team},x={sign * (x0 + dx)},y={y},yaw=180"]
        return arguments

    def flat(size, model, agents):
        return ["--size", size, "--suit-model", model] + FLAT + agents

    full = "1920x1080"
    return {
        "empty": flat(full, "mesh", []),
        "core16_face": flat(full, "mesh", grid(9000, 1, 1)),
        "core16_back": flat(full, "mesh", grid(9000, 1, -1)),
        "core16_body": flat(full, "body", grid(9000, 1, 1)),
        "core16_far": flat(full, "mesh", grid(40000, 1, 1)),
        "deep16_face": flat(full, "mesh", grid(9000, 2, 1)),
        "core16_face_720": flat("1280x720", "mesh", grid(9000, 1, 1)),
        "drydock_third": ["--size", full, "--map", "ta_drydock", "--camera", "third", "--at", "100"],
        "drydock_top": ["--size", full, "--map", "ta_drydock", "--camera", "top", "--distance",
                        "80000", "--at", "100"],
    }


def moving_scene_arguments():
    """The 16 --agent values and the one --do value shared by the moving render scenes.

    Agents 1..8 are team 1 and 9..16 team 2, all heavies, two rows of four per team facing the
    other team across y. Every non-skier strafes in 400 ms segments (200 ms first), the whole block
    moving the same world-x way; agents with (k - 1) % 8 in {0, 1, 5} hold ski throughout and
    alternate 200 ms runs (100 ms first) with 200 ms glides; agents with (k - 1) % 8 in {2, 4} jet
    at each segment start (100 ms first, then 200 ms); the column nearest the far end taps discs
    every 700 ms at ground 25 m out along its own lane; every other agent holds a chaingun from a
    staggered start. Every action time is a multiple of 10 ms and every action ends by
    MOVING_UNTIL_MS."""
    until = MOVING_UNTIL_MS
    flip = {"l": "r", "r": "l"}
    starts = [0] + list(range(200, until, 400))
    agents, actions = [], []
    for k in range(1, 17):
        i = (k - 1) % 8
        team1 = k <= 8
        back = i < 4
        col = i % 4
        x = 9000 + 1500 * col + (0 if back else 750)
        y = (-1 if team1 else 1) * (3500 if back else 2000)
        agents += ["--agent",
                   f"suit=heavy,team={1 if team1 else 2},x={x},y={y},yaw={90 if team1 else 270}"]
        p = f"{k}:"
        direction = "r" if team1 else "l"
        if i in (0, 1, 5):
            actions.append(f"{p}move:{direction}:100@0")
            direction = flip[direction]
            for at in range(300, until, 400):
                actions.append(f"{p}move:{direction}:{min(200, until - at)}@{at}")
                direction = flip[direction]
            actions.append(f"{p}ski:{until}@0")
        else:
            for s, at in enumerate(starts):
                end = starts[s + 1] if s + 1 < len(starts) else until
                actions.append(f"{p}move:{direction}:{end - at}@{at}")
                direction = flip[direction]
        if i in (2, 4):
            for s, at in enumerate(starts):
                length = 100 if s == 0 else 200
                if at + length <= until:
                    actions.append(f"{p}jet:{length}@{at}")
        if col == 3:
            actions += [f"{p}switch:3@0", f"{p}aim_point:25000,{y},0@0"]
            offset = (0 if team1 else 350) + (0 if back else 180)
            actions += [f"{p}fire@{at}" for at in range(500 + offset, until + 1, 700)]
        else:
            start = 500 + 10 * (k % 7)
            actions += [f"{p}switch:2@0", f"{p}fire_hold:{until - start}@{start}"]
    return agents + ["--do", ",".join(actions)]


def moving_scenarios():
    """Scene name -> scene_viewer arguments (without --out) of the moving render scenes, in run
    order: core16_moving (--suit-model mesh, the high-detail target), core16_moving_body
    (--suit-model body, the medium-detail target). The two lists are equal except for the
    --suit-model value. Each holds exactly one --size 1920x1080, one --until MOVING_UNTIL_MS, one
    --bench-from MOVING_FROM_MS, the flat map with the free camera of the static flat scenes, and
    moving_scene_arguments(); none holds --out, --bench-frames or --at."""
    def moving(model):
        return ["--size", "1920x1080", "--suit-model", model, "--map", "flat", "--suit", "light",
                "--spawn-xy", "-1500,0", "--camera", "free", "--camera-frame", "world",
                "--camera-at", "0,0,1700", "--look-at", "11000,0,1000",
                "--until", str(MOVING_UNTIL_MS), "--bench-from", str(MOVING_FROM_MS)] \
            + moving_scene_arguments()
    return {"core16_moving": moving("mesh"), "core16_moving_body": moving("body")}


def device_from_log(text):
    """The rest of the first line containing "[render] GPU device: " after that marker, stripped;
    None when no line has it."""
    for line in text.splitlines():
        _, marker, rest = line.partition(DEVICE_MARKER)
        if marker:
            return rest.strip()
    return None


def gpu_matches(gpu, device):
    """Whether `device` contains GPUS[gpu][1]; False for None. Pre: gpu is a key of GPUS."""
    return device is not None and GPUS[gpu][1] in device


def drew_every_frame(summary):
    """Whether the summary's `main` thread has a scope named `render.world` whose `frames_with`
    equals the thread's `frames` and is above 0. False when the thread or the scope is missing.
    (A free-camera bench without a pose returns before drawing, ISSUE 26-12-13-03.)"""
    try:
        for thread in summary["threads"]:
            if thread["name"] != "main":
                continue
            for scope in thread["scopes"]:
                if scope["name"] == "render.world":
                    return scope["frames_with"] == thread["frames"] and scope["frames_with"] > 0
            return False
    except (KeyError, TypeError):
        return False
    return False


def build_scene_viewer():
    """Runs `bazel build //tools/scene_viewer:scene_viewer`; True on success."""
    return subprocess.run(["bazel", "build", "//tools/scene_viewer:scene_viewer"], cwd=REPO_ROOT,
                          check=False).returncode == 0


def render_suite(gpu, expected_device=None, baseline_name=None):
    """The Suite of the render scenes on GPU `gpu` (a key of GPUS); `baseline_name` (e.g. dev-igpu)
    names the baseline in the refusal for a device other than `expected_device`.

    The suite's names are the nine render_scenarios() names in their order, then core16_moving and
    core16_moving_body (moving_scenarios()).
    run_once(scene, out_dir) runs scene_viewer with --bench-frames RENDER_FRAMES (only for a scene
    whose arguments hold no --bench-from) and the scene's arguments on the Mesa device
    GPUS[gpu][0], stderr saved to out_dir/log.txt. It returns the summary at
    out_dir/bench/summary.json. A non-zero exit, a missing summary or one for which
    drew_every_frame is false prints why and returns None. A device in the log that does not match
    `gpu`, or, when `expected_device` is not None, differs from it, raises Refusal with code 3; so does
    a run that exits 0 without a device line (the message says "no device line"). A failing run
    without a device line is not a refusal: it returns None.
    warm_up(work) runs the first scene once into work/warmup with the same checks and returns the
    device name; a failure there raises Refusal with code 4.
    """
    scenes = dict(render_scenarios(), **moving_scenarios())

    def run_once(scene, out_dir):
        os.makedirs(out_dir, exist_ok=True)
        log_path = os.path.join(out_dir, "log.txt")
        env = dict(os.environ, MESA_VK_DEVICE_SELECT=GPUS[gpu][0],
                   MESA_VK_DEVICE_SELECT_FORCE_DEFAULT_DEVICE="1")
        bench = [] if "--bench-from" in scenes[scene] else ["--bench-frames", str(RENDER_FRAMES)]
        command = [os.path.join(REPO_ROOT, SCENE_VIEWER), "--out", out_dir] + bench + scenes[scene]
        with open(log_path, "w", encoding="utf-8") as log:
            done = subprocess.run(command, cwd=REPO_ROOT, env=env, check=False,
                                  stdout=subprocess.DEVNULL, stderr=log)
        with open(log_path, encoding="utf-8", errors="replace") as log:
            device = device_from_log(log.read())
        if device is not None or done.returncode == 0:
            shown = "no device line" if device is None else f"'{device}'"
            if not gpu_matches(gpu, device):
                raise Refusal(f"perf_gate: ran on {shown}, expected {gpu}", 3)
            if expected_device is not None and device != expected_device:
                raise Refusal(f"perf_gate: baseline {baseline_name} was recorded on "
                              f"{expected_device}, this is {device}", 3)
        summary_path = os.path.join(out_dir, "bench", "summary.json")
        if done.returncode != 0 or not os.path.isfile(summary_path):
            print(f"perf_gate: scene {scene} failed (exit {done.returncode}), log {log_path}",
                  file=sys.stderr)
            return None
        summary = read_json(summary_path)
        if not drew_every_frame(summary):
            print(f"perf_gate: scene {scene} drew nothing (ISSUE 26-12-13-03), "
                  f"log {log_path}", file=sys.stderr)
            return None
        return summary

    def warm_up(work):
        first = next(iter(scenes))
        if run_once(first, os.path.join(work, "warmup")) is None:
            raise Refusal(f"perf_gate: warm-up run of scene {first} failed", 4)
        with open(os.path.join(work, "warmup", "log.txt"), encoding="utf-8", errors="replace") as log:
            return device_from_log(log.read())

    def machine_fields(device):
        return {"gpu": device, "frames": RENDER_FRAMES, "runs": RUNS}

    return Suite(tuple(scenes), run_once, build_scene_viewer, RENDER_THRESHOLD_PERCENT,
                 RENDER_FLOOR_US, "scenes", warm_up, machine_fields)


def suite_for(args, recorded=None):
    """The Suite of the command line: CPU_SUITE, or the render suite of args.render (judging
    against the GPU `recorded` names, a machine.json dict, when it is not None)."""
    if args.render is None:
        return CPU_SUITE
    return render_suite(args.render, None if recorded is None else recorded.get("gpu"),
                        os.path.basename(baseline_root(args)))


def baseline_root(args):
    """<args.baselines>/<args.machine>, with -<args.render> appended to the machine when set."""
    name = args.machine if args.render is None else f"{args.machine}-{args.render}"
    return os.path.join(args.baselines, name)


def no_dri_refusal(args):
    """The refusal message when --render is set and /dev/dri is missing, else None."""
    if args.render is not None and not os.path.isdir("/dev/dri"):
        return "perf_gate: no /dev/dri; run outside the sandbox"
    return None


def measure(args, suite, work, runner):
    """runner(args, suite, work) with the warm-up run first and a Refusal turned into its exit
    status; returns the exit status."""
    try:
        if suite.warm_up is not None:
            device = suite.warm_up(work)
        else:
            device = None
        return runner(args, suite, work, device)
    except Refusal as refusal:
        print(str(refusal), file=sys.stderr)
        return refusal.code


def command_check(args):
    """The `check` command after its argument checks; returns the exit status.

    Baseline layout: <baseline_root(args)>/machine.json and <baseline_root(args)>/<scenario>/
    summary.json for every scenario of the suite (the bench scripts, or with --render the render
    scenes). In order: a missing baseline file exits 2 naming it, and so does one that is not valid
    JSON; then another CPU or CPU count than machine.json records exits 3; then with --render a
    missing /dev/dri exits 3; then a busy machine exits 3; then the suite's build (`bazel build
    //tools/bench`, or the scene_viewer), skipped by --no-build, a failure exiting 4. Only then is
    the work directory created; with --render a warm-up run precedes the runs. A failing scenario
    exits 4, a wrong GPU or one other than machine.json's `gpu` exits 3, a compare.py exit of 2
    exits 2, a regression exits 1, otherwise 0.
    """
    base_root = baseline_root(args)
    suite = suite_for(args)
    names = suite.names
    machine_path = os.path.join(base_root, "machine.json")
    if not os.path.isfile(machine_path):
        print(f"perf_gate: missing {machine_path}", file=sys.stderr)
        return 2
    for scenario in names:
        path = os.path.join(base_root, scenario, "summary.json")
        if not os.path.isfile(path):
            print(f"perf_gate: missing {path}", file=sys.stderr)
            return 2
    paths = [machine_path] + [os.path.join(base_root, scenario, "summary.json") for scenario in names]
    for path in paths:
        try:
            parsed = read_json(path)
        except ValueError as error:
            print(f"perf_gate: {path} is not valid JSON: {error}", file=sys.stderr)
            return 2
        if path == machine_path:
            recorded = parsed
    if not isinstance(recorded, dict):
        print(f"perf_gate: {machine_path} is not a JSON object", file=sys.stderr)
        return 2
    here = this_machine()
    if recorded.get("cpu") != here["cpu"] or recorded.get("nproc") != here["nproc"]:
        print(f"perf_gate: baseline {args.machine} was recorded on {recorded.get('cpu')} "
              f"({recorded.get('nproc')} CPUs), this is {here['cpu']} ({here['nproc']} CPUs)",
              file=sys.stderr)
        return 3
    refusal = no_dri_refusal(args) or environment_refusal()
    if refusal:
        print(refusal, file=sys.stderr)
        return 3
    suite = suite_for(args, recorded)
    if not args.no_build and not suite.build():
        print(BUILD_FAILED[args.render], file=sys.stderr)
        return 4
    work = prepare_work(args.keep)
    try:
        return measure(args, suite, work, lambda a, s, w, device: run_check(a, s, w))
    finally:
        if args.keep is None:
            shutil.rmtree(work, ignore_errors=True)


def run_check(args, suite, work):
    """The measuring half of `check` in `work`; returns the exit status."""
    base_root = baseline_root(args)
    runs = run_all(work, RUNS, suite)
    if runs is None:
        return 4
    regressed = []
    for scenario in suite.names:
        median_dir = os.path.join(work, scenario, "median")
        write_json(os.path.join(median_dir, "summary.json"), median_summary(runs[scenario]))
        print(f"=== {scenario}")
        sys.stdout.flush()
        status, _ = run_compare(os.path.join(base_root, scenario), median_dir, False, suite)
        if status == 2:
            return 2
        if status == 1:
            regressed.append(scenario)
    if regressed:
        print(f"perf_gate: REGRESSED in {', '.join(regressed)}")
        return 1
    name = os.path.basename(base_root)
    print(f"perf_gate: PASS ({len(suite.names)} {suite.label} on {name})")
    return 0


def command_record(args):
    """The `record` command after its argument checks; returns the exit status. With --render a
    missing /dev/dri exits 3 first; then a busy machine exits 3; then the suite's build, skipped by
    --no-build, a failure exiting 4; with --render a warm-up run precedes the runs."""
    refusal = no_dri_refusal(args) or environment_refusal()
    if refusal:
        print(refusal, file=sys.stderr)
        return 3
    suite = suite_for(args)
    if not args.no_build and not suite.build():
        print(BUILD_FAILED[args.render], file=sys.stderr)
        return 4
    work = prepare_work(args.keep)
    try:
        return measure(args, suite, work, run_record)
    finally:
        if args.keep is None:
            shutil.rmtree(work, ignore_errors=True)


def run_record(args, suite, work, device):
    """The measuring half of `record` in `work`; `device` is the warm-up run's device name (None
    for the CPU suite); returns the exit status. machine.json holds cpu, nproc and the suite's
    machine fields."""
    runs = run_all(work, 2 * RUNS, suite)
    if runs is None:
        return 4
    noisy = []
    for scenario in suite.names:
        halves = (median_summary(runs[scenario][:RUNS]), median_summary(runs[scenario][RUNS:]))
        dirs = []
        for name, half in zip(("first", "second"), halves):
            half_dir = os.path.join(work, scenario, name)
            write_json(os.path.join(half_dir, "summary.json"), half)
            dirs.append(half_dir)
        for base_dir, new_dir in (dirs, dirs[::-1]):
            status, _ = run_compare(base_dir, new_dir, True, suite)
            if status == 2:
                return 2
            if status == 1 and scenario not in noisy:
                noisy.append(scenario)
    if noisy:
        print(f"perf_gate: too noisy to record: {', '.join(noisy)}", file=sys.stderr)
        return 3
    base_root = baseline_root(args)
    for scenario in suite.names:
        write_json(os.path.join(base_root, scenario, "summary.json"), median_summary(runs[scenario]))
    identity = this_machine()
    write_json(os.path.join(base_root, "machine.json"),
               dict({"cpu": identity["cpu"], "nproc": identity["nproc"]}, **suite.machine_fields(device)))
    print(f"perf_gate: recorded {len(suite.names)} {suite.label} for {os.path.basename(base_root)}")
    return 0


def main(argv):
    """The command line above; returns the exit status. A bad --render value or a missing one
    exits 2 like any argparse failure."""
    parser = argparse.ArgumentParser(description="The perf gate over the bench scenarios or the render scenes.")
    parser.add_argument("command", choices=("check", "record"))
    parser.add_argument("machine")
    parser.add_argument("--render", choices=tuple(GPUS), default=None)
    parser.add_argument("--no-build", action="store_true")
    parser.add_argument("--keep", default=None)
    parser.add_argument("--baselines", default=DEFAULT_BASELINES)
    try:
        args = parser.parse_args(argv)
    except SystemExit as exit_request:
        return exit_request.code if isinstance(exit_request.code, int) else 2
    if not MACHINE_PATTERN.fullmatch(args.machine):
        print(f"perf_gate: bad machine name '{args.machine}'", file=sys.stderr)
        return 2
    if args.keep is not None and os.path.exists(args.keep):
        print(f"perf_gate: --keep directory '{args.keep}' exists", file=sys.stderr)
        return 2
    return command_check(args) if args.command == "check" else command_record(args)


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
