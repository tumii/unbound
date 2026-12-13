# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

"""perf_gate.py against its docstrings: median_summary's per-field median in the first summary's
shape, machine_identity's cpuinfo parsing, the busy rule, and main's refusals before any build
(bad machine name, missing or invalid baseline, other CPU, existing --keep, unknown subcommand),
with --keep not created by a refused check; the render scenes, device-log parsing, GPU
matching, the drew-every-frame rule and --render refusals."""
import contextlib
import copy
import io
import json
import os
import shutil
import sys
import tempfile
import unittest
import unittest.mock

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import perf_gate  # noqa: E402

KEYS = ("mean", "p50", "p95", "p99", "max")


def stats(base):
    """Five distinct statistics derived from `base`."""
    return {key: base + offset for offset, key in enumerate(KEYS)}


def summary(frame, scopes, thread="main", extra=None):
    """A one-thread summary; `scopes` is a list of (name, base) pairs."""
    data = {"threads": [{
        "name": thread,
        "frame_us": stats(frame),
        "scopes": [{"name": name, "per_frame_us": stats(base)} for name, base in scopes],
    }]}
    if extra:
        data.update(extra)
    return data


class MedianSummaryTest(unittest.TestCase):
    def test_one_summary_returns_an_equal_copy(self):
        data = summary(100.0, [("step", 10.0)], extra={"label": "x"})
        result = perf_gate.median_summary([data])
        self.assertEqual(result, data)
        self.assertIsNot(result, data)

    def test_three_summaries_give_per_field_median_of_frame_and_scope(self):
        inputs = [summary(300.0, [("step", 30.0)]), summary(100.0, [("step", 50.0)]),
                  summary(200.0, [("step", 10.0)])]
        result = perf_gate.median_summary(inputs)
        thread = result["threads"][0]
        self.assertEqual(thread["frame_us"], stats(200.0))
        self.assertEqual(thread["scopes"][0]["per_frame_us"], stats(30.0))

    def test_scope_missing_from_one_summary_takes_median_of_the_others(self):
        inputs = [summary(100.0, [("step", 10.0), ("draw", 40.0)]), summary(100.0, [("step", 10.0)]),
                  summary(100.0, [("step", 10.0), ("draw", 60.0)])]
        result = perf_gate.median_summary(inputs)
        draw = [s for s in result["threads"][0]["scopes"] if s["name"] == "draw"]
        self.assertEqual(len(draw), 1)
        self.assertEqual(draw[0]["per_frame_us"], stats(50.0))

    def test_thread_or_scope_absent_from_first_summary_is_absent(self):
        first = summary(100.0, [("step", 10.0)])
        second = summary(100.0, [("step", 10.0), ("extra", 5.0)])
        second["threads"].append(summary(1.0, [], thread="worker")["threads"][0])
        result = perf_gate.median_summary([first, second, copy.deepcopy(second)])
        self.assertEqual([t["name"] for t in result["threads"]], ["main"])
        self.assertEqual([s["name"] for s in result["threads"][0]["scopes"]], ["step"])

    def test_same_scope_name_twice_is_matched_by_occurrence(self):
        inputs = [summary(100.0, [("tick", 10.0), ("tick", 1000.0)]),
                  summary(100.0, [("tick", 20.0), ("tick", 2000.0)]),
                  summary(100.0, [("tick", 30.0), ("tick", 3000.0)])]
        scopes = perf_gate.median_summary(inputs)["threads"][0]["scopes"]
        self.assertEqual([s["per_frame_us"] for s in scopes], [stats(20.0), stats(2000.0)])

    def test_empty_list_raises_value_error(self):
        with self.assertRaises(ValueError):
            perf_gate.median_summary([])

    def test_inputs_are_unchanged(self):
        inputs = [summary(300.0, [("step", 30.0)]), summary(100.0, [("step", 50.0)]),
                  summary(200.0, [("step", 10.0)])]
        before = copy.deepcopy(inputs)
        perf_gate.median_summary(inputs)
        self.assertEqual(inputs, before)


class MachineIdentityTest(unittest.TestCase):
    def test_first_model_name_line_stripped(self):
        text = ("processor\t: 0\nmodel name\t:  Alpha CPU 9000  \nprocessor\t: 1\n"
                "model name\t: Beta CPU\n")
        self.assertEqual(perf_gate.machine_identity(text, 8)["cpu"], "Alpha CPU 9000")

    def test_without_model_name_is_unknown(self):
        self.assertEqual(perf_gate.machine_identity("processor\t: 0\n", 4)["cpu"], "unknown")

    def test_nproc_passes_through(self):
        self.assertEqual(perf_gate.machine_identity("", 12)["nproc"], 12)


class BusyTest(unittest.TestCase):
    def test_load_at_half_nproc_is_not_busy(self):
        self.assertFalse(perf_gate.busy(4.0, 8))

    def test_load_just_above_half_nproc_is_busy(self):
        self.assertTrue(perf_gate.busy(4.01, 8))

    def test_zero_load_is_not_busy(self):
        self.assertFalse(perf_gate.busy(0.0, 8))


ORDER = ("empty", "core16_face", "core16_back", "core16_body", "core16_far", "deep16_face",
         "core16_face_720", "drydock_third", "drydock_top")
GRID = ("core16_face", "core16_back", "core16_body", "core16_far", "deep16_face", "core16_face_720")
FLAT = ("empty",) + GRID


def option_values(arguments, option):
    """Every value following `option` in an argument list."""
    return [arguments[i + 1] for i, arg in enumerate(arguments[:-1]) if arg == option]


def agent_field(agent, field):
    """The value of `field` in a comma-separated key=value --agent spec."""
    return dict(part.split("=", 1) for part in agent.split(","))[field]


class RenderScenariosTest(unittest.TestCase):
    def setUp(self):
        self.scenes = perf_gate.render_scenarios()

    def test_scene_order(self):
        self.assertEqual(tuple(self.scenes), ORDER)

    def test_one_size_each_720p_only_for_core16_face_720(self):
        for name, arguments in self.scenes.items():
            with self.subTest(scene=name):
                expected = "1280x720" if name == "core16_face_720" else "1920x1080"
                self.assertEqual(option_values(arguments, "--size"), [expected])

    def test_sixteen_agents_in_grid_scenes_none_elsewhere(self):
        for name, arguments in self.scenes.items():
            with self.subTest(scene=name):
                self.assertEqual(len(option_values(arguments, "--agent")),
                                 16 if name in GRID else 0)

    def test_agent_x_sign(self):
        for name in GRID:
            for agent in option_values(self.scenes[name], "--agent"):
                with self.subTest(scene=name, agent=agent):
                    x = float(agent_field(agent, "x"))
                    if name == "core16_back":
                        self.assertLess(x, 0)
                    else:
                        self.assertGreater(x, 0)

    def test_agent_team(self):
        for name in GRID:
            for agent in option_values(self.scenes[name], "--agent"):
                with self.subTest(scene=name, agent=agent):
                    self.assertEqual(agent_field(agent, "team"),
                                     "2" if name == "deep16_face" else "1")

    def test_suit_model(self):
        for name in FLAT:
            with self.subTest(scene=name):
                expected = "body" if name == "core16_body" else "mesh"
                self.assertEqual(option_values(self.scenes[name], "--suit-model"), [expected])

    def test_no_out_or_bench_frames(self):
        for name, arguments in self.scenes.items():
            with self.subTest(scene=name):
                self.assertNotIn("--out", arguments)
                self.assertNotIn("--bench-frames", arguments)


MOVING_ORDER = ("core16_moving", "core16_moving_body")
HELD = ("move", "ski", "jet", "fire_hold", "thrust_z", "laser", "attach", "melee_hold")


def do_actions(arguments):
    """(name, fields, at) per element of every --do value; fields excludes the name and any
    `<i>:` agent prefix. A comma inside an element (aim_point's x,y,z) does not split it: every
    element ends in `@<ms>`."""
    actions = []
    for value in option_values(arguments, "--do"):
        elements, pending = [], []
        for piece in value.split(","):
            pending.append(piece)
            if "@" in piece:
                elements.append(",".join(pending))
                pending = []
        if pending:
            raise AssertionError(f"--do element without @<ms>: {','.join(pending)}")
        for element in elements:
            spec, at = element.rsplit("@", 1)
            fields = spec.split(":")
            if fields[0].isdigit():
                fields = fields[1:]
            actions.append((fields[0], fields[1:], int(at)))
    return actions


class MovingScenariosTest(unittest.TestCase):
    def setUp(self):
        self.scenes = perf_gate.moving_scenarios()

    def test_scene_order(self):
        self.assertEqual(tuple(self.scenes), MOVING_ORDER)

    def test_one_full_hd_size_each(self):
        for name, arguments in self.scenes.items():
            with self.subTest(scene=name):
                self.assertEqual(option_values(arguments, "--size"), ["1920x1080"])

    def test_suit_model_mesh_then_body(self):
        self.assertEqual([option_values(arguments, "--suit-model") for arguments in
                          self.scenes.values()], [["mesh"], ["body"]])

    def test_lists_equal_apart_from_suit_model(self):
        mesh, body = self.scenes.values()
        self.assertEqual(len(mesh), len(body))
        differ = [i for i, (a, b) in enumerate(zip(mesh, body)) if a != b]
        self.assertEqual(len(differ), 1)
        self.assertEqual(mesh[differ[0] - 1], "--suit-model")

    def test_sixteen_heavies_first_eight_team_1_last_eight_team_2(self):
        for name, arguments in self.scenes.items():
            with self.subTest(scene=name):
                agents = option_values(arguments, "--agent")
                self.assertEqual(len(agents), 16)
                self.assertEqual([agent_field(agent, "suit") for agent in agents], ["heavy"] * 16)
                self.assertEqual([agent_field(agent, "team") for agent in agents],
                                 ["1"] * 8 + ["2"] * 8)

    def test_one_until_and_one_bench_from(self):
        for name, arguments in self.scenes.items():
            with self.subTest(scene=name):
                self.assertEqual(option_values(arguments, "--until"),
                                 [str(perf_gate.MOVING_UNTIL_MS)])
                self.assertEqual(option_values(arguments, "--bench-from"),
                                 [str(perf_gate.MOVING_FROM_MS)])

    def test_no_out_bench_frames_or_at(self):
        for name, arguments in self.scenes.items():
            with self.subTest(scene=name):
                for option in ("--out", "--bench-frames", "--at"):
                    self.assertNotIn(option, arguments)

    def test_every_action_on_the_tick_grid_and_ended_by_until(self):
        until = perf_gate.MOVING_UNTIL_MS
        for name, arguments in self.scenes.items():
            actions = do_actions(arguments)
            self.assertTrue(actions, name)
            for action, fields, at in actions:
                with self.subTest(scene=name, action=action, fields=fields, at=at):
                    self.assertEqual(at % 10, 0)
                    self.assertLessEqual(at, until)
                    if action in HELD:
                        self.assertLessEqual(at + int(fields[-1]), until)

    def test_timed_ticks_equal_render_frames(self):
        self.assertEqual(
            (perf_gate.MOVING_UNTIL_MS - perf_gate.MOVING_FROM_MS) // 10 + 1, perf_gate.RENDER_FRAMES)


class RenderSuiteNamesTest(unittest.TestCase):
    def test_static_scenes_then_moving_scenes(self):
        self.assertEqual(tuple(perf_gate.render_suite("igpu").names), ORDER + MOVING_ORDER)


RX = "AMD Radeon RX 7700 XT (RADV NAVI32) (radv)"
IGPU = "AMD Ryzen 7 7800X3D 8-Core Processor (RADV RAPHAEL_MENDOCINO) (radv)"


class DeviceFromLogTest(unittest.TestCase):
    def test_device_line_among_others(self):
        text = f"[app] starting\n[render] GPU device: {RX}\n[render] ready\n"
        self.assertEqual(perf_gate.device_from_log(text), RX)

    def test_two_device_lines_give_the_first(self):
        text = f"[render] GPU device: {RX}\n[render] GPU device: {IGPU}\n"
        self.assertEqual(perf_gate.device_from_log(text), RX)

    def test_no_device_line_is_none(self):
        self.assertIsNone(perf_gate.device_from_log("[app] starting\n[render] ready\n"))

    def test_empty_text_is_none(self):
        self.assertIsNone(perf_gate.device_from_log(""))


class GpuMatchesTest(unittest.TestCase):
    def test_dgpu_matches_rx(self):
        self.assertTrue(perf_gate.gpu_matches("dgpu", RX))

    def test_igpu_matches_raphael(self):
        self.assertTrue(perf_gate.gpu_matches("igpu", IGPU))

    def test_crossed_is_false(self):
        self.assertFalse(perf_gate.gpu_matches("dgpu", IGPU))
        self.assertFalse(perf_gate.gpu_matches("igpu", RX))

    def test_none_is_false(self):
        for gpu in ("dgpu", "igpu"):
            with self.subTest(gpu=gpu):
                self.assertFalse(perf_gate.gpu_matches(gpu, None))


def render_summary(frames, frames_with=None, thread="main"):
    """A one-thread summary with `frames`, and a render.world scope when frames_with is set."""
    scopes = []
    if frames_with is not None:
        scopes.append({"name": "render.world", "frames_with": frames_with,
                       "per_frame_us": stats(10.0)})
    return {"threads": [{"name": thread, "frames": frames, "frame_us": stats(100.0),
                         "scopes": scopes}]}


class DrewEveryFrameTest(unittest.TestCase):
    def test_every_frame_drawn_is_true(self):
        self.assertTrue(perf_gate.drew_every_frame(render_summary(300, 300)))

    def test_one_frame_short_is_false(self):
        self.assertFalse(perf_gate.drew_every_frame(render_summary(300, 299)))

    def test_missing_render_world_is_false(self):
        self.assertFalse(perf_gate.drew_every_frame(render_summary(300)))

    def test_missing_main_thread_is_false(self):
        self.assertFalse(perf_gate.drew_every_frame(render_summary(300, 300, thread="worker")))

    def test_zero_frames_is_false(self):
        self.assertFalse(perf_gate.drew_every_frame(render_summary(0, 0)))


STUB = """#!/usr/bin/env python3
import json, os, sys
out = sys.argv[sys.argv.index("--out") + 1]
frames = int(sys.argv[sys.argv.index("--bench-frames") + 1])
if os.environ.get("STUB_DEVICE"):
    print("[render] GPU device: " + os.environ["STUB_DEVICE"], file=sys.stderr)
os.makedirs(os.path.join(out, "bench"), exist_ok=True)
scope = {"name": "render.world", "frames_with": frames, "per_frame_us": {"mean": 1.0}}
with open(os.path.join(out, "bench", "summary.json"), "w") as handle:
    json.dump({"threads": [{"name": "main", "frames": frames, "frame_us": {"mean": 2.0},
                            "scopes": [scope]}]}, handle)
sys.exit(int(os.environ.get("STUB_EXIT", "0")))
"""


class RenderSuiteRunOnceTest(unittest.TestCase):
    """render_suite's run_once against a stub scene_viewer that prints STUB_DEVICE and exits
    STUB_EXIT."""

    def setUp(self):
        self.dir = tempfile.mkdtemp()
        stub = os.path.join(self.dir, "scene_viewer")
        with open(stub, "w", encoding="utf-8") as handle:
            handle.write(STUB)
        os.chmod(stub, 0o755)
        patches = [unittest.mock.patch.object(perf_gate, "SCENE_VIEWER", stub),
                   unittest.mock.patch.dict(os.environ, {"STUB_DEVICE": "", "STUB_EXIT": "0"})]
        for patch in patches:
            patch.start()
            self.addCleanup(patch.stop)
        self.addCleanup(shutil.rmtree, self.dir)

    def run_once(self, suite, device, exit_code=0):
        os.environ["STUB_DEVICE"] = device
        os.environ["STUB_EXIT"] = str(exit_code)
        err = io.StringIO()
        with contextlib.redirect_stderr(err):
            result = suite.run_once("empty", os.path.join(self.dir, "out"))
        return result, err.getvalue()

    def test_matching_device_returns_the_summary(self):
        result, _ = self.run_once(perf_gate.render_suite("dgpu"), RX)
        self.assertTrue(perf_gate.drew_every_frame(result))

    def test_wrong_gpu_refuses_with_3(self):
        with self.assertRaises(perf_gate.Refusal) as caught:
            self.run_once(perf_gate.render_suite("dgpu"), IGPU)
        self.assertEqual(caught.exception.code, 3)

    def test_device_other_than_baseline_refuses_with_3(self):
        other = RX.replace("(radv)", "(other driver)")
        suite = perf_gate.render_suite("dgpu", expected_device=other)
        with self.assertRaises(perf_gate.Refusal) as caught:
            self.run_once(suite, RX)
        self.assertEqual(caught.exception.code, 3)

    def test_baseline_mismatch_message_names_baseline_and_both_devices(self):
        other = RX.replace("(radv)", "(other driver)")
        suite = perf_gate.render_suite("dgpu", expected_device=other, baseline_name="dev-dgpu")
        with self.assertRaises(perf_gate.Refusal) as caught:
            self.run_once(suite, RX)
        message = str(caught.exception)
        for part in ("dev-dgpu", other, RX):
            self.assertIn(part, message)

    def test_zero_exit_without_device_line_refuses_with_3(self):
        with self.assertRaises(perf_gate.Refusal) as caught:
            self.run_once(perf_gate.render_suite("igpu"), "")
        self.assertEqual(caught.exception.code, 3)
        self.assertIn("no device line", str(caught.exception))

    def test_failing_run_without_device_line_returns_none(self):
        result, _ = self.run_once(perf_gate.render_suite("igpu"), "", exit_code=1)
        self.assertIsNone(result)

    def test_failing_run_on_right_device_returns_none(self):
        result, _ = self.run_once(perf_gate.render_suite("igpu"), IGPU, exit_code=1)
        self.assertIsNone(result)

    def test_warm_up_returns_the_device(self):
        os.environ["STUB_DEVICE"] = IGPU
        work = os.path.join(self.dir, "work")
        self.assertEqual(perf_gate.render_suite("igpu").warm_up(work), IGPU)

    def test_warm_up_failure_refuses_with_4(self):
        os.environ["STUB_DEVICE"] = IGPU
        os.environ["STUB_EXIT"] = "1"
        with self.assertRaises(perf_gate.Refusal) as caught, \
                contextlib.redirect_stderr(io.StringIO()):
            perf_gate.render_suite("igpu").warm_up(os.path.join(self.dir, "work"))
        self.assertEqual(caught.exception.code, 4)


ARGV_STUB = """#!/usr/bin/env python3
import json, os, sys
with open(os.environ["STUB_ARGV"], "w") as handle:
    json.dump(sys.argv[1:], handle)
out = sys.argv[sys.argv.index("--out") + 1]
print("[render] GPU device: " + os.environ["STUB_DEVICE"], file=sys.stderr)
os.makedirs(os.path.join(out, "bench"), exist_ok=True)
scope = {"name": "render.world", "frames_with": 3, "per_frame_us": {"mean": 1.0}}
with open(os.path.join(out, "bench", "summary.json"), "w") as handle:
    json.dump({"threads": [{"name": "main", "frames": 3, "frame_us": {"mean": 2.0},
                            "scopes": [scope]}]}, handle)
"""


class RenderSuiteArgumentsTest(unittest.TestCase):
    """render_suite's run_once command line, recorded by a stub scene_viewer."""

    def setUp(self):
        self.dir = tempfile.mkdtemp()
        self.addCleanup(shutil.rmtree, self.dir)
        stub = os.path.join(self.dir, "scene_viewer")
        with open(stub, "w", encoding="utf-8") as handle:
            handle.write(ARGV_STUB)
        os.chmod(stub, 0o755)
        self.argv_path = os.path.join(self.dir, "argv.json")
        patches = [unittest.mock.patch.object(perf_gate, "SCENE_VIEWER", stub),
                   unittest.mock.patch.dict(os.environ, {"STUB_DEVICE": IGPU,
                                                         "STUB_ARGV": self.argv_path})]
        for patch in patches:
            patch.start()
            self.addCleanup(patch.stop)

    def argv_of(self, scene):
        err = io.StringIO()
        with contextlib.redirect_stderr(err):
            result = perf_gate.render_suite("igpu").run_once(scene, os.path.join(self.dir, scene))
        self.assertIsNotNone(result, err.getvalue())
        with open(self.argv_path, encoding="utf-8") as handle:
            return json.load(handle)

    def test_static_scene_gets_bench_frames_render_frames(self):
        argv = self.argv_of("core16_face")
        self.assertEqual(option_values(argv, "--bench-frames"), [str(perf_gate.RENDER_FRAMES)])

    def test_moving_scenes_get_no_bench_frames(self):
        for scene in MOVING_ORDER:
            with self.subTest(scene=scene):
                argv = self.argv_of(scene)
                self.assertNotIn("--bench-frames", argv)
                self.assertEqual(option_values(argv, "--bench-from"),
                                 [str(perf_gate.MOVING_FROM_MS)])


class MainTest(unittest.TestCase):
    def setUp(self):
        self.dir = tempfile.mkdtemp()

    def tearDown(self):
        shutil.rmtree(self.dir)

    def run_main(self, *argv):
        out, err = io.StringIO(), io.StringIO()
        with contextlib.redirect_stdout(out), contextlib.redirect_stderr(err):
            status = perf_gate.main(list(argv))
        return status, out.getvalue() + err.getvalue()

    def test_bad_machine_names_exit_2(self):
        for name in ("Dev", "a/b", ""):
            with self.subTest(name=name):
                status, _ = self.run_main("check", name, "--baselines", self.dir)
                self.assertEqual(status, 2)

    def test_check_without_baseline_exits_2_naming_machine_json(self):
        status, output = self.run_main("check", "dev", "--baselines", self.dir)
        self.assertEqual(status, 2)
        self.assertIn(os.path.join(self.dir, "dev", "machine.json"), output)

    def write_baseline(self, cpu_suffix=" (another CPU)"):
        """A complete baseline for machine `dev` recorded on another CPU; returns its directory."""
        root = os.path.join(self.dir, "dev")
        os.makedirs(root)
        here = perf_gate.this_machine()
        with open(os.path.join(root, "machine.json"), "w", encoding="utf-8") as handle:
            json.dump({"cpu": here["cpu"] + cpu_suffix, "nproc": here["nproc"]}, handle)
        for scenario in perf_gate.SCENARIOS:
            os.makedirs(os.path.join(root, scenario))
            with open(os.path.join(root, scenario, "summary.json"), "w", encoding="utf-8") as handle:
                json.dump(summary(100.0, [("step", 10.0)]), handle)
        return root

    def test_check_against_other_cpu_exits_3(self):
        self.write_baseline()
        status, output = self.run_main("check", "dev", "--baselines", self.dir, "--no-build")
        self.assertEqual(status, 3, output)

    def test_invalid_machine_json_exits_2_naming_it(self):
        path = os.path.join(self.write_baseline(), "machine.json")
        with open(path, "w", encoding="utf-8") as handle:
            handle.write("{not json")
        status, output = self.run_main("check", "dev", "--baselines", self.dir, "--no-build")
        self.assertEqual(status, 2, output)
        self.assertIn(path, output)

    def test_invalid_summary_json_exits_2_naming_it(self):
        path = os.path.join(self.write_baseline(), perf_gate.SCENARIOS[0], "summary.json")
        with open(path, "w", encoding="utf-8") as handle:
            handle.write("{not json")
        status, output = self.run_main("check", "dev", "--baselines", self.dir, "--no-build")
        self.assertEqual(status, 2, output)
        self.assertIn(path, output)

    def test_keep_directory_not_created_when_check_refuses(self):
        self.write_baseline()
        keep = os.path.join(self.dir, "keep")
        status, output = self.run_main("check", "dev", "--baselines", self.dir, "--no-build",
                                       "--keep", keep)
        self.assertEqual(status, 3, output)
        self.assertFalse(os.path.exists(keep))

    def test_keep_directory_not_created_when_baseline_missing(self):
        keep = os.path.join(self.dir, "keep")
        status, output = self.run_main("check", "dev", "--baselines", self.dir, "--keep", keep)
        self.assertEqual(status, 2, output)
        self.assertFalse(os.path.exists(keep))

    def test_keep_on_existing_directory_exits_2(self):
        status, _ = self.run_main("check", "dev", "--baselines", self.dir, "--keep", self.dir)
        self.assertEqual(status, 2)

    def test_unknown_render_gpu_exits_2(self):
        status, _ = self.run_main("check", "m", "--render", "tpu", "--baselines", self.dir)
        self.assertEqual(status, 2)

    def test_render_check_without_baseline_exits_2_naming_gpu_machine_json(self):
        status, output = self.run_main("check", "m", "--render", "igpu", "--baselines", self.dir)
        self.assertEqual(status, 2, output)
        self.assertIn(os.path.join(self.dir, "m-igpu", "machine.json"), output)

    def test_render_check_against_other_cpu_exits_3(self):
        root = os.path.join(self.dir, "m-igpu")
        os.makedirs(root)
        here = perf_gate.this_machine()
        with open(os.path.join(root, "machine.json"), "w", encoding="utf-8") as handle:
            json.dump({"cpu": here["cpu"] + " (another CPU)", "nproc": here["nproc"], "gpu": IGPU},
                      handle)
        for scene in perf_gate.render_suite("igpu").names:
            os.makedirs(os.path.join(root, scene))
            with open(os.path.join(root, scene, "summary.json"), "w", encoding="utf-8") as handle:
                json.dump(render_summary(300, 300), handle)
        status, output = self.run_main("check", "m", "--render", "igpu", "--baselines", self.dir,
                                       "--no-build")
        self.assertEqual(status, 3, output)

    def test_render_check_missing_a_moving_scene_exits_2_naming_it(self):
        root = os.path.join(self.dir, "m-igpu")
        os.makedirs(root)
        here = perf_gate.this_machine()
        with open(os.path.join(root, "machine.json"), "w", encoding="utf-8") as handle:
            json.dump({"cpu": here["cpu"], "nproc": here["nproc"], "gpu": IGPU}, handle)
        for scene in perf_gate.render_suite("igpu").names:
            if scene == "core16_moving_body":
                continue
            os.makedirs(os.path.join(root, scene))
            with open(os.path.join(root, scene, "summary.json"), "w", encoding="utf-8") as handle:
                json.dump(render_summary(300, 300), handle)
        status, output = self.run_main("check", "m", "--render", "igpu", "--baselines", self.dir,
                                       "--no-build")
        self.assertEqual(status, 2, output)
        self.assertIn(os.path.join(root, "core16_moving_body", "summary.json"), output)

    def test_unknown_subcommand_exits_2(self):
        status, _ = self.run_main("measure", "dev", "--baselines", self.dir)
        self.assertEqual(status, 2)


if __name__ == "__main__":
    unittest.main()
