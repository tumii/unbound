#!/usr/bin/env python3
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

"""Tests for maps/tools/map_editor_server.py."""
import io
import json
import os
import re
import shutil
import struct
import sys
import tempfile
import threading
import time
import unittest
import zipfile
import zlib
from pathlib import Path
from types import SimpleNamespace

sys.path.insert(0, str(Path(__file__).resolve().parent))

import map_editor_server as s
import map_pack


# --- small local fixtures, mirroring map_pack_test.py's helpers -----------------

def _chunk(tag, data):
    body = tag + data
    return struct.pack(">I", len(data)) + body + struct.pack(">I", zlib.crc32(body) & 0xFFFFFFFF)


def _png(width, height, bit_depth, fill=0):
    """A minimal single-IDAT grayscale PNG, bit_depth 8 or 16, every sample `fill`."""
    ihdr = struct.pack(">IIBBBBB", width, height, bit_depth, 0, 0, 0, 0)
    sample = struct.pack(">H", fill) if bit_depth == 16 else struct.pack(">B", fill)
    raw = b"".join(b"\x00" + sample * width for _ in range(height))
    return (
        map_pack._PNG_SIGNATURE
        + _chunk(b"IHDR", ihdr)
        + _chunk(b"IDAT", zlib.compress(raw, 9))
        + _chunk(b"IEND", b"")
    )


def _manifest_bytes(layers=None, cell_size_mm=1000):
    manifest = {
        "cell_size_mm": cell_size_mm,
        "layers": layers if layers is not None else [
            {"heightmap": "l0.png", "z_zero_mm": 0, "z_step_mm": 1}
        ],
    }
    return json.dumps(manifest).encode("utf-8")


def _zip_bytes(entries):
    """A zip (not necessarily a safe/valid map bundle) of {entry name: bytes}."""
    buffer = io.BytesIO()
    with zipfile.ZipFile(buffer, "w", zipfile.ZIP_DEFLATED) as zf:
        for name, data in entries.items():
            zf.writestr(name, data)
    return buffer.getvalue()


def _valid_bundle_bytes(stem, extra=None):
    """A minimal valid single-layer bundle for map `stem`."""
    entries = {
        f"{stem}.json": _manifest_bytes(),
        "l0.png": _png(4, 4, 16),
    }
    if extra:
        entries.update(extra)
    return _zip_bytes(entries)


def _snapshot(root):
    """{relative path: bytes} for every file under root, or None if root is absent."""
    if not os.path.isdir(root):
        return None
    contents = {}
    for dirpath, _dirs, filenames in os.walk(root):
        for filename in filenames:
            full = os.path.join(dirpath, filename)
            rel = os.path.relpath(full, root).replace(os.sep, "/")
            with open(full, "rb") as f:
                contents[rel] = f.read()
    return contents


def _wait_until(predicate, timeout=2.0, interval=0.01):
    deadline = time.time() + timeout
    while time.time() < deadline:
        if predicate():
            return True
        time.sleep(interval)
    return predicate()


class _FakeRunner:
    """Records calls and returns a canned (returncode, stdout); can be told to
    block until released, to test BakeJob's one-at-a-time behaviour."""

    def __init__(self, returncode=0, stdout=""):
        self.returncode = returncode
        self.stdout = stdout
        self.calls = []
        self._release = threading.Event()
        self._release.set()

    def block(self):
        self._release.clear()

    def release(self):
        self._release.set()

    def __call__(self, argv, cwd=None, stdout=None, stderr=None, text=None):
        self.calls.append({"argv": argv, "cwd": cwd})
        self._release.wait(timeout=5)
        return SimpleNamespace(returncode=self.returncode, stdout=self.stdout)


# --- list_map_sources -------------------------------------------------------

class ListMapSourcesTest(unittest.TestCase):

    def _make_tree(self, root):
        os.makedirs(os.path.join(root, "a_source"))
        with open(os.path.join(root, "a_source", "a.json"), "w") as f:
            f.write("{}")
        os.makedirs(os.path.join(root, "b_source"))
        os.makedirs(os.path.join(root, "c_source"))
        with open(os.path.join(root, "c_source", "x.json"), "w") as f:
            f.write("{}")
        with open(os.path.join(root, "c_source", "y.json"), "w") as f:
            f.write("{}")
        os.makedirs(os.path.join(root, "classic_import"))
        with open(os.path.join(root, "d_source"), "w") as f:
            f.write("not a directory")

    def test_classes(self):
        with tempfile.TemporaryDirectory() as tmp:
            self._make_tree(tmp)
            self.assertEqual(s.list_map_sources(tmp), ["a"])

    def test_missing_dir_is_empty(self):
        with tempfile.TemporaryDirectory() as tmp:
            self.assertEqual(s.list_map_sources(os.path.join(tmp, "nope")), [])

    def test_editor_json_beside_manifest_still_one_manifest(self):
        with tempfile.TemporaryDirectory() as tmp:
            self._make_tree(tmp)
            with open(os.path.join(tmp, "a_source", "editor.json"), "w") as f:
                f.write("{}")
            self.assertEqual(s.list_map_sources(tmp), ["a"])


# --- source_dir_for ----------------------------------------------------------

class SourceDirForTest(unittest.TestCase):

    def test_valid_name(self):
        self.assertEqual(
            s.source_dir_for("maps", "ubdev_testbed"), os.path.join("maps", "ubdev_testbed_source")
        )

    def test_invalid_names(self):
        for bad in ["Test", "a-b", "a/b", "..", ""]:
            with self.subTest(bad=bad):
                self.assertIsNone(s.source_dir_for("maps", bad))


# --- route ---------------------------------------------------------------

class RouteTest(unittest.TestCase):

    def test_root_is_index_html(self):
        self.assertEqual(s.route("GET", "/"), ("static", "index.html"))

    def test_table(self):
        cases = [
            (("GET", "/"), ("static", "index.html")),
            (("GET", "/editor.js"), ("static", "editor.js")),
            (("GET", "/../x"), ("not_found", None)),
            (("GET", "/a/b.js"), ("not_found", None)),
            (("GET", "/api/maps"), ("maps_list", None)),
            (("GET", "/maps/ubdev_testbed.unbmap"), ("bundle_get", "ubdev_testbed")),
            (("PUT", "/maps/ubdev_testbed.unbmap"), ("bundle_put", "ubdev_testbed")),
            (("GET", "/maps/Bad-Name.unbmap"), ("not_found", None)),
            (("GET", "/maps/x.zip"), ("not_found", None)),
            (("POST", "/api/bake/ubdev_testbed"), ("bake_post", "ubdev_testbed")),
            (("GET", "/api/bake"), ("bake_get", None)),
            (("DELETE", "/api/maps"), ("method_not_allowed", None)),
            (("GET", "/api/maps?x=1"), ("maps_list", None)),
        ]
        for (method, path), expected in cases:
            with self.subTest(method=method, path=path):
                self.assertEqual(s.route(method, path), expected)


# --- bundle_bytes ----------------------------------------------------------

class BundleBytesTest(unittest.TestCase):

    def test_equals_pack_dir_on_testbed(self):
        self.assertEqual(
            s.bundle_bytes("maps", "ubdev_testbed"),
            map_pack.pack_dir(os.path.join("maps", "ubdev_testbed_source")),
        )

    def test_missing_dir_raises_file_not_found(self):
        with tempfile.TemporaryDirectory() as tmp:
            with self.assertRaises(FileNotFoundError):
                s.bundle_bytes(tmp, "nope")

    def test_two_manifests_raises_value_error(self):
        with tempfile.TemporaryDirectory() as tmp:
            source = os.path.join(tmp, "twomanifest_source")
            os.makedirs(source)
            with open(os.path.join(source, "a.json"), "w") as f:
                f.write("{}")
            with open(os.path.join(source, "b.json"), "w") as f:
                f.write("{}")
            with self.assertRaises(ValueError):
                s.bundle_bytes(tmp, "twomanifest")


# --- save_bundle -------------------------------------------------------------

class SaveBundleTest(unittest.TestCase):

    def test_round_trip_identical_to_fixture(self):
        fixture = os.path.join("maps", "ubdev_testbed_source")
        data = map_pack.pack_dir(fixture)
        with tempfile.TemporaryDirectory() as tmp:
            written = s.save_bundle(tmp, "ubdev_testbed", data)
            expected = map_pack.unpack_bytes(data)
            self.assertEqual(written, len(expected))
            result_dir = os.path.join(tmp, "ubdev_testbed_source")
            self.assertEqual(_snapshot(result_dir), expected)
            # gen_testbed.py is not referenced by the manifest but pack_dir walks
            # the whole tree, so it must round-trip too.
            with open(os.path.join(fixture, "gen_testbed.py"), "rb") as f:
                fixture_gen = f.read()
            with open(os.path.join(result_dir, "gen_testbed.py"), "rb") as f:
                self.assertEqual(f.read(), fixture_gen)

    def test_pregenerated_file_not_in_bundle_survives_save(self):
        data = _valid_bundle_bytes("ubdev_testbed")
        with tempfile.TemporaryDirectory() as tmp:
            dest = os.path.join(tmp, "ubdev_testbed_source")
            os.makedirs(dest)
            gen_path = os.path.join(dest, "gen_testbed.py")
            gen_contents = b"# generator, not part of the uploaded bundle\n"
            with open(gen_path, "wb") as f:
                f.write(gen_contents)
            written = s.save_bundle(tmp, "ubdev_testbed", data)
            self.assertEqual(written, 2)
            with open(gen_path, "rb") as f:
                self.assertEqual(f.read(), gen_contents)

    def test_new_map_creates_dir_with_nested_entry(self):
        data = _valid_bundle_bytes("newmap", extra={"skybox/deco.png": b"deco"})
        with tempfile.TemporaryDirectory() as tmp:
            dest = os.path.join(tmp, "newmap_source")
            self.assertFalse(os.path.exists(dest))
            written = s.save_bundle(tmp, "newmap", data)
            self.assertEqual(written, 3)
            self.assertTrue(os.path.isfile(os.path.join(dest, "newmap.json")))
            self.assertTrue(os.path.isfile(os.path.join(dest, "l0.png")))
            with open(os.path.join(dest, "skybox", "deco.png"), "rb") as f:
                self.assertEqual(f.read(), b"deco")

    def test_non_zip_bytes_raises_and_writes_nothing(self):
        with tempfile.TemporaryDirectory() as tmp:
            before = _snapshot(os.path.join(tmp, "ubdev_testbed_source"))
            with self.assertRaises(ValueError):
                s.save_bundle(tmp, "ubdev_testbed", b"not a zip at all")
            self.assertEqual(_snapshot(os.path.join(tmp, "ubdev_testbed_source")), before)

    def test_manifest_name_mismatch_raises_and_writes_nothing(self):
        data = _valid_bundle_bytes("other")
        with tempfile.TemporaryDirectory() as tmp:
            before = _snapshot(os.path.join(tmp, "ubdev_testbed_source"))
            with self.assertRaises(ValueError):
                s.save_bundle(tmp, "ubdev_testbed", data)
            self.assertEqual(_snapshot(os.path.join(tmp, "ubdev_testbed_source")), before)

    def test_check_bundle_finding_raises_with_message_and_writes_nothing(self):
        data = _zip_bytes({
            "ubdev_testbed.json": _manifest_bytes(),
            "l0.png": _png(4, 4, 8),  # wrong bit depth: a check_bundle finding
        })
        with tempfile.TemporaryDirectory() as tmp:
            before = _snapshot(os.path.join(tmp, "ubdev_testbed_source"))
            with self.assertRaises(ValueError) as ctx:
                s.save_bundle(tmp, "ubdev_testbed", data)
            self.assertIn("bit depth", str(ctx.exception))
            self.assertEqual(_snapshot(os.path.join(tmp, "ubdev_testbed_source")), before)

    def test_unsafe_entry_raises_and_writes_nothing(self):
        data = _zip_bytes({
            "ubdev_testbed.json": _manifest_bytes(),
            "l0.png": _png(4, 4, 16),
            "../x": b"evil",
        })
        with tempfile.TemporaryDirectory() as tmp:
            before = _snapshot(os.path.join(tmp, "ubdev_testbed_source"))
            with self.assertRaises(ValueError) as ctx:
                s.save_bundle(tmp, "ubdev_testbed", data)
            self.assertIn("unsafe entry name", str(ctx.exception))
            self.assertEqual(_snapshot(os.path.join(tmp, "ubdev_testbed_source")), before)


# --- bake_command / tail_lines ------------------------------------------------

class BakeCommandTest(unittest.TestCase):

    def test_exact_list(self):
        self.assertEqual(
            s.bake_command("ubdev_testbed"), ["bazel", "build", "//maps:ubdev_testbed_ubdmap_gen"]
        )


class TailLinesTest(unittest.TestCase):

    def test_empty(self):
        self.assertEqual(s.tail_lines("", 20), "")

    def test_fewer_lines_than_count(self):
        self.assertEqual(s.tail_lines("a\nb\nc", 20), "a\nb\nc")

    def test_more_lines_than_count(self):
        text = "\n".join(f"line{i}" for i in range(25))
        expected = "\n".join(f"line{i}" for i in range(5, 25))
        self.assertEqual(s.tail_lines(text, 20), expected)

    def test_trailing_newline_no_empty_last_element(self):
        result = s.tail_lines("a\nb\nc\n", 20)
        self.assertEqual(result, "a\nb\nc")
        self.assertFalse(result.endswith("\n"))


# --- BakeJob -----------------------------------------------------------------

class BakeJobTest(unittest.TestCase):

    def test_idle_initially(self):
        job = s.BakeJob(runner=_FakeRunner())
        self.assertEqual(job.status(), {"state": "idle"})

    def test_start_calls_runner_and_reaches_done(self):
        fake = _FakeRunner(returncode=0, stdout="l1\nl2\n")
        job = s.BakeJob(runner=fake, tail_lines=20)
        started = job.start("ubdev_testbed", "/repo")
        self.assertTrue(started)
        self.assertTrue(_wait_until(lambda: job.status()["state"] == "done"))
        status = job.status()
        self.assertEqual(status["name"], "ubdev_testbed")
        self.assertEqual(status["exitCode"], 0)
        self.assertEqual(status["tail"], "l1\nl2")
        self.assertEqual(len(fake.calls), 1)
        self.assertEqual(fake.calls[0]["argv"], s.bake_command("ubdev_testbed"))
        self.assertEqual(fake.calls[0]["cwd"], "/repo")

    def test_start_while_running_returns_false_then_succeeds_after_done(self):
        fake = _FakeRunner(returncode=0, stdout="ok\n")
        fake.block()
        job = s.BakeJob(runner=fake)
        self.assertTrue(job.start("ubdev_testbed", "/repo"))
        self.assertTrue(_wait_until(lambda: job.status()["state"] == "running"))
        self.assertFalse(job.start("other", "/repo"))
        fake.release()
        self.assertTrue(_wait_until(lambda: job.status()["state"] == "done"))

        # Re-block so the second start's own background run does not race the
        # assertion below (a real bake never returns before the poller can
        # observe "running", but a fake that returns instantly can).
        fake.block()
        self.assertTrue(job.start("other", "/repo"))
        self.assertEqual(job.status()["state"], "running")
        self.assertEqual(job.status()["name"], "other")
        fake.release()
        self.assertTrue(_wait_until(lambda: job.status()["state"] == "done"))

    def test_raising_runner_still_reaches_done(self):
        def raising_runner(argv, cwd=None, stdout=None, stderr=None, text=None):
            raise FileNotFoundError("bazel: command not found")

        job = s.BakeJob(runner=raising_runner)
        self.assertTrue(job.start("ubdev_testbed", "/repo"))
        self.assertTrue(_wait_until(lambda: job.status()["state"] == "done"))
        status = job.status()
        self.assertEqual(status["exitCode"], -1)
        self.assertIn("bazel: command not found", status["tail"])
        # A raising runner must not wedge the job in "running" forever.
        self.assertTrue(job.start("ubdev_testbed", "/repo"))


# --- handle_request (the tested surface for the HTTP handler) ---------------

class HandleRequestTest(unittest.TestCase):

    def setUp(self):
        self._tmp = tempfile.TemporaryDirectory()
        self.maps_dir = os.path.join(self._tmp.name, "maps")
        os.makedirs(self.maps_dir)
        self.editor_dir = os.path.join(self._tmp.name, "editor")
        os.makedirs(self.editor_dir)
        with open(os.path.join(self.editor_dir, "index.html"), "w") as f:
            f.write("<html>hi</html>")
        self.repo_root = self._tmp.name

    def tearDown(self):
        self._tmp.cleanup()

    def _handle(self, bake_job, method, path, body=b""):
        return s.handle_request(
            self.maps_dir, self.editor_dir, bake_job, self.repo_root, method, path, body
        )

    def test_get_missing_bundle_is_404_json(self):
        status, headers, body = self._handle(s.BakeJob(runner=_FakeRunner()), "GET", "/maps/nope.unbmap")
        self.assertEqual(status, 404)
        self.assertEqual(headers["Content-Type"], "application/json; charset=utf-8")
        self.assertIn("error", json.loads(body))

    def test_put_bad_bundle_is_400_json_with_error(self):
        status, headers, body = self._handle(
            s.BakeJob(runner=_FakeRunner()), "PUT", "/maps/ubdev_testbed.unbmap", b"not a zip"
        )
        self.assertEqual(status, 400)
        self.assertEqual(headers["Content-Type"], "application/json; charset=utf-8")
        self.assertIn("error", json.loads(body))

    def test_bake_post_while_running_is_409(self):
        fake = _FakeRunner()
        fake.block()
        job = s.BakeJob(runner=fake)
        status, _headers, _body = self._handle(job, "POST", "/api/bake/x")
        self.assertEqual(status, 202)
        self.assertTrue(_wait_until(lambda: job.status()["state"] == "running"))
        status, headers, body = self._handle(job, "POST", "/api/bake/x")
        self.assertEqual(status, 409)
        self.assertIn("error", json.loads(body))
        fake.release()

    def test_static_index_html_ok_with_no_store(self):
        status, headers, body = self._handle(s.BakeJob(runner=_FakeRunner()), "GET", "/index.html")
        self.assertEqual(status, 200)
        self.assertEqual(headers["Content-Type"], "text/html")
        self.assertEqual(headers["Cache-Control"], "no-store")
        self.assertEqual(body, b"<html>hi</html>")

    def test_static_missing_file_is_404(self):
        status, _headers, _body = self._handle(s.BakeJob(runner=_FakeRunner()), "GET", "/nope.js")
        self.assertEqual(status, 404)


# --- Smoke: the whole loop without a socket or a browser --------------------

class SmokeTest(unittest.TestCase):
    """Smoke scenario."""

    def test_full_loop_without_browser(self):
        with tempfile.TemporaryDirectory() as tmp:
            maps_dir = os.path.join(tmp, "maps")
            os.makedirs(maps_dir)
            shutil.copytree(
                os.path.join("maps", "ubdev_testbed_source"), os.path.join(maps_dir, "ubdev_testbed_source")
            )
            editor_dir = os.path.join(tmp, "editor")
            os.makedirs(editor_dir)
            fake = _FakeRunner(returncode=0, stdout="bazel ok\n")
            bake_job = s.BakeJob(runner=fake)
            repo_root = tmp

            def handle(method, path, body=b""):
                return s.handle_request(maps_dir, editor_dir, bake_job, repo_root, method, path, body)

            status, _headers, body = handle("GET", "/api/maps")
            self.assertEqual(status, 200)
            self.assertEqual(
                json.loads(body),
                {"maps": [{
                    "name": "ubdev_testbed",
                    "dir": "maps/ubdev_testbed_source",
                    "bakeTarget": "//maps:ubdev_testbed_ubdmap_gen",
                }]},
            )

            status, _headers, bundle = handle("GET", "/maps/ubdev_testbed.unbmap")
            self.assertEqual(status, 200)

            status, _headers, body = handle("PUT", "/maps/ubdev_testbed.unbmap", bundle)
            self.assertEqual(status, 200)
            self.assertEqual(json.loads(body)["dir"], "maps/ubdev_testbed_source")

            status, _headers, _body = handle("POST", "/api/bake/ubdev_testbed")
            self.assertEqual(status, 202)

            self.assertTrue(_wait_until(lambda: bake_job.status()["state"] == "done"))
            status, _headers, body = handle("GET", "/api/bake")
            self.assertEqual(status, 200)
            self.assertEqual(json.loads(body)["state"], "done")
            self.assertEqual(json.loads(body)["exitCode"], 0)


class StructureStyleDefaultsTest(unittest.TestCase):
    """The browser editor's structure colour defaults (model.js) equal StructureStyle{}'s."""

    def _cpp_defaults(self):
        text = Path("unbound/structure/structure_style.hpp").read_text()
        out = {}
        for field in ("fill_color", "grid_color", "outline_color"):
            match = re.search(r"LayerRgba " + field + r"\{([^}]*)\}", text)
            self.assertIsNotNone(match, field)
            out[field] = [float(v.strip().rstrip("f")) for v in match.group(1).split(",")]
        return out

    def _js_defaults(self):
        text = Path("maps/tools/editor/model.js").read_text()
        out = {}
        for field, name in (("fill_color", "FILL"), ("grid_color", "GRID"), ("outline_color", "OUTLINE")):
            match = re.search(r"var DEFAULT_STRUCTURE_" + name + r"_COLOR = \[([^\]]*)\]", text)
            self.assertIsNotNone(match, name)
            out[field] = [float(v) for v in match.group(1).split(",")]
        return out

    def test_editor_defaults_match_structure_style(self):
        cpp = self._cpp_defaults()
        js = self._js_defaults()
        for field in cpp:
            self.assertEqual(len(js[field]), 4, field)
            for a, b in zip(js[field], cpp[field]):
                self.assertAlmostEqual(a, b, places=6, msg=field)


if __name__ == "__main__":
    unittest.main()
