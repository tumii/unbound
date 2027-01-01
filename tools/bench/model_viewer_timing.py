#!/usr/bin/env python3
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

"""The model viewer's timing gate: starts the real client in --model-view mode on one GPU, plays the
browser's part over one kept-open connection and judges five measures against fixed limits.

usage: python3 tools/bench/model_viewer_timing.py --gpu {igpu,dgpu} [--no-build] [--out DIR]

Run it from the repo root, outside the sandbox, on a quiet machine. Every frame time is from sending
the request to having read the whole picture.

  boot    process start to ready file, the median of BOOTS starts
  orbit   the camera turning round each of the nine bodies; p95 per body, the worst judged
  switch  the medium merc changing between melee and default in hand; p95
  change  CHANGES new worlds, each with another suit than the one before; the largest
  memory  growth of the viewer's VmRSS over further new worlds and orbit frames

Prints one line per measure, "<name> <value> <unit> limit <limit> PASS|FAIL", with the p50 and p95 per
body before the verdicts of orbit and change, and the medians of the viewer's own update and draw
times. The same goes to timing.json in --out (a temporary directory without it, its path printed),
beside the viewer's logs.
Exit codes: 0 every limit held, 1 a limit missed, 2 usage, 3 refused (busy machine, no /dev/dri,
wrong GPU), 4 the build, the viewer or the script failed, 130 interrupted with Ctrl-C.
"""

import argparse
import http.client
import itertools
import json
import math
import os
import statistics
import subprocess
import sys
import tempfile
import time

from perf_gate import GPUS, REPO_ROOT, device_from_log, environment_refusal, gpu_matches

TARGET = "//src/unbound/app:main"
VIEWER = os.path.join(REPO_ROOT, "bazel-bin/src/unbound/app/main")
PANEL_PORT = 9

SUITS = ("light", "medium", "heavy")
TEAMS = ("merc", "core", "deep")
VARIANTS = ({"gender": "male", "flag": "none"}, {"gender": "female", "flag": "none"},
            {"gender": "male", "flag": "core"})

BOOTS = 3
ORBIT_WARM_UP_FRAMES = 30
ORBIT_FRAMES = 300
ORBIT_STEP_DEG = 2
ORBIT_DISTANCE_MM = 3500
CAMERA_HEIGHT_MM = 1600
SWITCH_FRAMES = 600
SWITCH_EVERY_FRAMES = 60
CHANGES = len(SUITS) * len(TEAMS) * len(VARIANTS)
MEMORY_CHANGES = 200
MEMORY_ORBIT_FRAMES = 3000

# Measure -> (limit, unit); a value on the limit holds it.
# ISSUE 27-01-01-07 Model viewer start: back to 10 s once the suits are baked
LIMITS = {"boot": (60000.0, "ms"), "orbit": (33.3, "ms"), "switch": (33.3, "ms"),
          "change": (500.0, "ms"), "memory": (100.0, "MB")}

BOOT_TIMEOUT_S = 120
REQUEST_TIMEOUT_S = 30
STOP_TIMEOUT_S = 10

EXIT_HELD, EXIT_MISSED, EXIT_USAGE, EXIT_REFUSED, EXIT_FAILED = range(5)
EXIT_INTERRUPTED = 130


class Stop(Exception):
    """Ends the run with exit status `code`."""

    def __init__(self, message, code):
        super().__init__(message)
        self.code = code


def percentile(values, percent):
    """The nearest-rank percentile: the smallest of `values` that at least `percent` % of them do not
    exceed. Pre: `values` is not empty and 0 < percent <= 100."""
    ordered = sorted(values)
    return ordered[math.ceil(len(ordered) * percent / 100) - 1]


def spec_text(keys):
    """The request body of one frame: a "key = value" line per item of `keys`, in its order."""
    return "".join(f"{key} = {value}\n" for key, value in keys.items())


def orbit_camera(step):
    """camera_at after `step` frames of the orbit: ORBIT_DISTANCE_MM from the suit's axis, turned by
    ORBIT_STEP_DEG a frame, in front of the suit at step 0."""
    angle = math.radians(step * ORBIT_STEP_DEG % 360)
    return (f"{ORBIT_DISTANCE_MM * math.sin(angle):.3f},{ORBIT_DISTANCE_MM * math.cos(angle):.3f},"
            f"{CAMERA_HEIGHT_MM}")


def bodies():
    """The nine (suit, team) pairs, the teams outermost."""
    return [(suit, team) for team in TEAMS for suit in SUITS]


def orbit_requests(suit, team, frames):
    """The key dicts of `frames` successive orbit frames round `suit` of `team`."""
    return [{"suit": suit, "team": team, "camera_at": orbit_camera(step)} for step in range(frames)]


def switch_requests():
    """The SWITCH_FRAMES key dicts of the slot switch: the medium merc with `melee` in hand for
    SWITCH_EVERY_FRAMES frames, then `default` for as many, and so on."""
    return [{"suit": "medium", "team": "merc",
             "in_hand": ("melee", "default")[frame // SWITCH_EVERY_FRAMES % 2]}
            for frame in range(SWITCH_FRAMES)]


def change_requests():
    """The CHANGES key dicts of `change`: VARIANTS outermost, then TEAMS, then SUITS, so each has
    another suit than the one before it, and the first another than the last."""
    return [{"suit": suit, "team": team, **variant}
            for variant in VARIANTS for team in TEAMS for suit in SUITS]


def verdict(name, value):
    """The result line of measure `name` (a key of LIMITS) and whether its limit held.

    The unrounded value is judged. It is printed with two decimals, and a missed limit with as many
    more as it takes for the printed value to lie above the limit."""
    limit, unit = LIMITS[name]
    held = value <= limit
    decimals = 2
    while not held and float(f"{value:.{decimals}f}") <= limit:
        decimals += 1
    return f"{name} {value:.{decimals}f} {unit} limit {limit:g} {'PASS' if held else 'FAIL'}", held


def exit_code(values):
    """EXIT_HELD when every measure of LIMITS is in `values` ({name: value}) and within its limit,
    else EXIT_MISSED."""
    held = all(name in values and verdict(name, values[name])[1] for name in LIMITS)
    return EXIT_HELD if held else EXIT_MISSED


def parse_micros(text):
    """The (update, draw) microseconds of an X-Frame-Micros value "<update>,<draw>". ValueError for
    anything else."""
    update, draw = text.split(",")
    return int(update), int(draw)


def rss_mb(status_text):
    """VmRSS of a /proc/<pid>/status text in MB (1024 kB). ValueError when it has no such line."""
    for line in status_text.splitlines():
        if line.startswith("VmRSS:"):
            return int(line.split()[1]) / 1024
    raise ValueError("no VmRSS line")


class Viewer:
    """One running viewer process, from its start to `stop`. Pre of everything but `start` and `stop`:
    `start` returned."""

    def __init__(self, gpu, work, log_path):
        self.gpu = gpu
        self.ready_path = os.path.join(work, "ready")
        self.config_dir = os.path.join(work, "configs")
        self.log_path = log_path
        self.process = None
        self.connection = None

    def start(self):
        """Starts the process; the milliseconds until its ready file named a port."""
        environment = dict(os.environ, MESA_VK_DEVICE_SELECT=GPUS[self.gpu][0],
                           MESA_VK_DEVICE_SELECT_FORCE_DEFAULT_DEVICE="1")
        command = [VIEWER, "--config-dir", self.config_dir, "--model-view", "--panel-port",
                   str(PANEL_PORT), "--ready-file", self.ready_path]
        if os.path.exists(self.ready_path):
            os.remove(self.ready_path)
        began = time.perf_counter()
        with open(self.log_path, "w", encoding="utf-8") as log:
            try:
                self.process = subprocess.Popen(command, cwd=REPO_ROOT, env=environment,
                                                stdout=subprocess.DEVNULL, stderr=log)
            except OSError as error:
                raise Stop(f"cannot start the viewer: {error}", EXIT_FAILED) from error
        while not os.path.exists(self.ready_path):
            if self.process.poll() is not None:
                raise Stop(f"the viewer ended with {self.process.returncode}, log {self.log_path}",
                           EXIT_FAILED)
            if time.perf_counter() - began > BOOT_TIMEOUT_S:
                raise Stop(f"no ready file after {BOOT_TIMEOUT_S} s, log {self.log_path}",
                           EXIT_FAILED)
            time.sleep(0.002)
        boot_ms = (time.perf_counter() - began) * 1000
        with open(self.ready_path, encoding="utf-8") as handle:
            word, _, rest = handle.read().strip().partition(" ")
        if word != "port":
            raise Stop(f"the viewer says: {word} {rest}", EXIT_FAILED)
        self.connection = http.client.HTTPConnection("127.0.0.1", int(rest),
                                                     timeout=REQUEST_TIMEOUT_S)
        return boot_ms

    def check_device(self):
        """The GPU's name from the log. Stop with EXIT_REFUSED when it is not the asked one."""
        with open(self.log_path, encoding="utf-8", errors="replace") as log:
            device = device_from_log(log.read())
        if not gpu_matches(self.gpu, device):
            shown = "no device line" if device is None else f"'{device}'"
            raise Stop(f"ran on {shown}, expected {self.gpu}", EXIT_REFUSED)
        return device

    def frame(self, keys):
        """Asks for one picture; (milliseconds, update microseconds, draw microseconds)."""
        body = spec_text(keys).encode()
        headers = {"Origin": f"http://127.0.0.1:{PANEL_PORT}", "Content-Type": "text/plain"}
        began = time.perf_counter()
        try:
            self.connection.request("POST", "/frame", body, headers)
            answer = self.connection.getresponse()
            picture = answer.read()
        except (OSError, http.client.HTTPException) as error:
            raise Stop(f"no answer from the viewer ({error!r}), log {self.log_path}",
                       EXIT_FAILED) from error
        took_ms = (time.perf_counter() - began) * 1000
        if answer.status != 200:
            raise Stop(f"the viewer answered {answer.status}: {picture[:200]!r}", EXIT_FAILED)
        try:
            pixels = int(answer.headers["X-Frame-Width"]) * int(answer.headers["X-Frame-Height"])
            update_us, draw_us = parse_micros(answer.headers["X-Frame-Micros"])
        except (TypeError, ValueError, AttributeError) as error:
            raise Stop(f"the viewer's answer lacks its frame headers ({error})",
                       EXIT_FAILED) from error
        if len(picture) != pixels * 4:
            raise Stop(f"a picture of {len(picture)} bytes for {pixels} pixels", EXIT_FAILED)
        return took_ms, update_us, draw_us

    def rss_mb(self):
        """The process's present VmRSS in MB."""
        try:
            with open(f"/proc/{self.process.pid}/status", encoding="utf-8") as handle:
                return rss_mb(handle.read())
        except (OSError, ValueError) as error:
            raise Stop(f"cannot read the viewer's memory ({error})", EXIT_FAILED) from error

    def end(self):
        """`stop`, with a Stop of EXIT_FAILED when the process had to be killed."""
        if not self.stop():
            raise Stop(f"the viewer did not end within {STOP_TIMEOUT_S} s of SIGTERM", EXIT_FAILED)

    def stop(self):
        """Ends the process with SIGTERM; False when it had to be killed. True without a process."""
        if self.connection is not None:
            self.connection.close()
        if self.process is None:
            return True
        self.process.terminate()
        try:
            self.process.wait(STOP_TIMEOUT_S)
            return True
        except subprocess.TimeoutExpired:
            self.process.kill()
            self.process.wait()
            return False


def body_rows(samples):
    """{"<suit> <team>": {"p50", "p95" (ms), "update_us", "draw_us" (medians)}} from {(suit, team):
    [frame() results]}, in the order of `samples`."""
    return {f"{suit} {team}": {"p50": percentile([row[0] for row in rows], 50),
                               "p95": percentile([row[0] for row in rows], 95),
                               "update_us": statistics.median(row[1] for row in rows),
                               "draw_us": statistics.median(row[2] for row in rows)}
            for (suit, team), rows in samples.items()}


def body_line(name, body, row):
    """The printed line of one body_rows() entry of measure `name`."""
    return (f"  {name} {body}: p50 {row['p50']:.1f} ms, p95 {row['p95']:.1f} ms, median update "
            f"{row['update_us']:.0f} us, draw {row['draw_us']:.0f} us")


def measure_boot(gpu, work, out):
    """(the last of BOOTS started viewers, still running, its device name, every boot time in ms)."""
    boots = []
    for index in range(1, BOOTS + 1):
        viewer = Viewer(gpu, work, os.path.join(out, f"viewer_{index}.log"))
        try:
            boots.append(viewer.start())
            device = viewer.check_device()
        except BaseException:
            viewer.stop()
            raise
        if index < BOOTS:
            viewer.end()
    return viewer, device, boots


def measure_frames(viewer):
    """The result dict of orbit, switch, change and memory: "values" ({name: judged value}) and the
    rows behind them ("orbit", "change": body_rows(); "switch": one such row)."""
    orbit = {}
    for suit, team in bodies():
        rows = [viewer.frame(keys)
                for keys in orbit_requests(suit, team, ORBIT_WARM_UP_FRAMES + ORBIT_FRAMES)]
        orbit[(suit, team)] = rows[ORBIT_WARM_UP_FRAMES:]
    orbit_rows = body_rows(orbit)

    viewer.frame({"suit": "medium", "team": "merc"})
    switch_rows = body_rows({("medium", "merc"): [viewer.frame(keys) for keys in switch_requests()]})

    change = {}
    for keys in change_requests():
        change.setdefault((keys["suit"], keys["team"]), []).append(viewer.frame(keys))

    before_mb = viewer.rss_mb()
    for keys in itertools.islice(itertools.cycle(change_requests()), MEMORY_CHANGES):
        viewer.frame(keys)
    for keys in orbit_requests("medium", "merc", MEMORY_ORBIT_FRAMES):
        viewer.frame(keys)
    after_mb = viewer.rss_mb()

    return {"values": {"orbit": max(row["p95"] for row in orbit_rows.values()),
                       "switch": switch_rows["medium merc"]["p95"],
                       "change": max(row[0] for rows in change.values() for row in rows),
                       "memory": after_mb - before_mb},
            "orbit": orbit_rows, "switch": switch_rows, "change": body_rows(change),
            "memory": {"before_mb": before_mb, "after_mb": after_mb}}


def report(result):
    """Prints the result lines of `result`: the rows of orbit, switch and change, each before its
    measure's verdict."""
    for name in LIMITS:
        if name in ("orbit", "switch", "change"):
            for body, row in result[name].items():
                print(body_line(name, body, row))
        print(verdict(name, result["values"][name])[0])


def build():
    """Runs `bazel build` of the client; True on success."""
    return subprocess.run(["bazel", "build", TARGET], cwd=REPO_ROOT, check=False).returncode == 0


def run(args):
    """Measures on args.gpu and writes timing.json; the exit status. Stop for a refusal or failure."""
    refusal = environment_refusal()
    if refusal is not None:
        raise Stop(refusal, EXIT_REFUSED)
    if not os.path.isdir("/dev/dri"):
        raise Stop("no /dev/dri; run outside the sandbox", EXIT_REFUSED)
    if not args.no_build and not build():
        raise Stop(f"bazel build {TARGET} failed", EXIT_FAILED)
    out = os.path.abspath(args.out) if args.out else tempfile.mkdtemp(prefix="model_viewer_timing_")
    os.makedirs(out, exist_ok=True)
    print(f"results in {out}")
    with tempfile.TemporaryDirectory(prefix="model_viewer_") as work:
        viewer, device, boots = measure_boot(args.gpu, work, out)
        try:
            result = measure_frames(viewer)
        except BaseException:
            viewer.stop()
            raise
        viewer.end()
    result["values"]["boot"] = statistics.median(boots)
    result.update(gpu=device, boot=boots, limits=LIMITS)
    status = exit_code(result["values"])
    result["exit"] = status
    with open(os.path.join(out, "timing.json"), "w", encoding="utf-8") as handle:
        json.dump(result, handle, indent=1)
        handle.write("\n")
    print(f"gpu {device}")
    report(result)
    return status


def main(argv=None):
    """The command line; returns the exit status (argparse exits with 2 on a usage error)."""
    parser = argparse.ArgumentParser(description="The live model viewer's timing gate.")
    parser.add_argument("--gpu", required=True, choices=sorted(GPUS))
    parser.add_argument("--no-build", action="store_true", help="use the client already built")
    parser.add_argument("--out", help="directory for timing.json and the viewer's logs")
    args = parser.parse_args(argv)
    try:
        return run(args)
    except Stop as stop:
        print(f"model_viewer_timing: {stop}", file=sys.stderr)
        return stop.code
    except KeyboardInterrupt:
        print("model_viewer_timing: interrupted", file=sys.stderr)
        return EXIT_INTERRUPTED
    except Exception as error:
        print(f"model_viewer_timing: {error!r}", file=sys.stderr)
        return EXIT_FAILED


if __name__ == "__main__":
    sys.exit(main())
