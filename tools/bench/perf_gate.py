#!/usr/bin/env python3
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

"""The CPU perf gate: the bench scenarios, K runs each, judged on the mean against a stored
per-machine baseline with compare.py --stats mean.

usage: python3 tools/bench/perf_gate.py {check,record} MACHINE [--no-build] [--keep DIR]
                                         [--baselines DIR]

`check` answers pass or regressed against tools/bench/baselines/MACHINE; `record` stores a baseline
only when its own runs agree. Run it from the repo root. Exit codes: 0 pass or recorded, 1
regressed, 2 usage or missing baseline, 3 environment refused (other machine, busy, too noisy to
record), 4 build or scenario failure.
"""

import argparse
import copy
import json
import os
import re
import shutil
import statistics
import subprocess
import sys
import tempfile

SCENARIOS = ("skatepark_baseline", "skatepark_debris", "skatepark_firefight",
             "skatepark_knowledge", "skatepark_laser")
RUNS = 3
UNTIL_MS = 30000
THRESHOLD_PERCENT = 10.0
FLOOR_US = 50.0
STAT_KEYS = ("mean", "p50", "p95", "p99", "max")

HERE = os.path.dirname(os.path.abspath(__file__))
REPO_ROOT = os.path.dirname(os.path.dirname(HERE))
DEFAULT_BASELINES = os.path.join(HERE, "baselines")
MACHINE_PATTERN = re.compile(r"[a-z0-9][a-z0-9-]*")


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


def run_compare(base_dir, new_dir, capture):
    """Runs compare.py with the gate's rule; (exit status, its stdout when `capture`, else None)."""
    command = [sys.executable, os.path.join(HERE, "compare.py"), base_dir, new_dir, "--stats", "mean",
               "--threshold-percent", str(THRESHOLD_PERCENT), "--floor-us", str(FLOOR_US)]
    done = subprocess.run(command, check=False, stdout=subprocess.PIPE if capture else None, text=True)
    return done.returncode, done.stdout


def run_all(work, runs_per_scenario):
    """Runs every scenario `runs_per_scenario` times into work/<scenario>/run<i>; {scenario:
    [summaries]}, or None when a run failed."""
    result = {}
    for scenario in SCENARIOS:
        result[scenario] = []
        for i in range(1, runs_per_scenario + 1):
            summary = run_scenario_once(scenario, os.path.join(work, scenario, f"run{i}"))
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


def command_check(args):
    """The `check` command after its argument checks; returns the exit status.

    Baseline layout: <args.baselines>/<args.machine>/machine.json and
    <args.baselines>/<args.machine>/<scenario>/summary.json for every scenario. In order: a missing
    baseline file exits 2 naming it, and so does one that is not valid JSON; then another CPU or
    CPU count than machine.json records exits 3; then a busy machine exits 3; then `bazel build
    //tools/bench` (skipped by --no-build), a failure exiting 4. Only then is the work directory
    created and the scenarios run: a failing scenario exits 4, a compare.py exit of 2 exits 2, a
    regression exits 1, otherwise 0.
    """
    base_root = os.path.join(args.baselines, args.machine)
    machine_path = os.path.join(base_root, "machine.json")
    if not os.path.isfile(machine_path):
        print(f"perf_gate: missing {machine_path}", file=sys.stderr)
        return 2
    for scenario in SCENARIOS:
        path = os.path.join(base_root, scenario, "summary.json")
        if not os.path.isfile(path):
            print(f"perf_gate: missing {path}", file=sys.stderr)
            return 2
    paths = [machine_path] + [os.path.join(base_root, scenario, "summary.json") for scenario in SCENARIOS]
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
    refusal = environment_refusal()
    if refusal:
        print(refusal, file=sys.stderr)
        return 3
    if not args.no_build and not build_bench():
        print("perf_gate: bazel build //tools/bench failed", file=sys.stderr)
        return 4
    work = prepare_work(args.keep)
    try:
        return run_check(args, base_root, work)
    finally:
        if args.keep is None:
            shutil.rmtree(work, ignore_errors=True)


def run_check(args, base_root, work):
    """The measuring half of `check` in `work`; returns the exit status."""
    runs = run_all(work, RUNS)
    if runs is None:
        return 4
    regressed = []
    for scenario in SCENARIOS:
        median_dir = os.path.join(work, scenario, "median")
        write_json(os.path.join(median_dir, "summary.json"), median_summary(runs[scenario]))
        print(f"=== {scenario}")
        sys.stdout.flush()
        status, _ = run_compare(os.path.join(base_root, scenario), median_dir, False)
        if status == 2:
            return 2
        if status == 1:
            regressed.append(scenario)
    if regressed:
        print(f"perf_gate: REGRESSED in {', '.join(regressed)}")
        return 1
    print(f"perf_gate: PASS ({len(SCENARIOS)} scenarios on {args.machine})")
    return 0


def command_record(args):
    """The `record` command after its argument checks; returns the exit status."""
    refusal = environment_refusal()
    if refusal:
        print(refusal, file=sys.stderr)
        return 3
    if not args.no_build and not build_bench():
        print("perf_gate: bazel build //tools/bench failed", file=sys.stderr)
        return 4
    work = prepare_work(args.keep)
    try:
        return run_record(args, work)
    finally:
        if args.keep is None:
            shutil.rmtree(work, ignore_errors=True)


def run_record(args, work):
    """The measuring half of `record` in `work`; returns the exit status."""
    runs = run_all(work, 2 * RUNS)
    if runs is None:
        return 4
    noisy = []
    for scenario in SCENARIOS:
        halves = (median_summary(runs[scenario][:RUNS]), median_summary(runs[scenario][RUNS:]))
        dirs = []
        for name, half in zip(("first", "second"), halves):
            half_dir = os.path.join(work, scenario, name)
            write_json(os.path.join(half_dir, "summary.json"), half)
            dirs.append(half_dir)
        for base_dir, new_dir in (dirs, dirs[::-1]):
            status, _ = run_compare(base_dir, new_dir, True)
            if status == 2:
                return 2
            if status == 1 and scenario not in noisy:
                noisy.append(scenario)
    if noisy:
        print(f"perf_gate: too noisy to record: {', '.join(noisy)}", file=sys.stderr)
        return 3
    base_root = os.path.join(args.baselines, args.machine)
    for scenario in SCENARIOS:
        write_json(os.path.join(base_root, scenario, "summary.json"), median_summary(runs[scenario]))
    identity = this_machine()
    write_json(os.path.join(base_root, "machine.json"),
               {"cpu": identity["cpu"], "nproc": identity["nproc"], "until_ms": UNTIL_MS, "runs": RUNS})
    print(f"perf_gate: recorded {len(SCENARIOS)} scenarios for {args.machine}")
    return 0


def main(argv):
    """The command line above; returns the exit status."""
    parser = argparse.ArgumentParser(description="The CPU perf gate over the bench scenarios.")
    parser.add_argument("command", choices=("check", "record"))
    parser.add_argument("machine")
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
