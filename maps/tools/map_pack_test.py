#!/usr/bin/env python3
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

"""Tests for maps/tools/map_pack.py."""
import io
import json
import os
import struct
import sys
import tempfile
import unittest
import zipfile
import zlib
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

import map_pack as m


def _chunk(tag, data):
    body = tag + data
    return struct.pack(">I", len(data)) + body + struct.pack(">I", zlib.crc32(body) & 0xFFFFFFFF)


def _png(width, height, bit_depth, fill=0):
    """A minimal single-IDAT grayscale PNG, bit_depth 8 or 16, every sample `fill`."""
    ihdr = struct.pack(">IIBBBBB", width, height, bit_depth, 0, 0, 0, 0)
    sample = struct.pack(">H", fill) if bit_depth == 16 else struct.pack(">B", fill)
    raw = b"".join(b"\x00" + sample * width for _ in range(height))
    return (
        m.PNG_SIGNATURE
        + _chunk(b"IHDR", ihdr)
        + _chunk(b"IDAT", zlib.compress(raw, 9))
        + _chunk(b"IEND", b"")
    )


def _manifest_bytes(layers=None, cell_size_mm=1000, skybox=None):
    manifest = {
        "cell_size_mm": cell_size_mm,
        "layers": layers if layers is not None else [{"heightmap": "l0.png", "z_zero_mm": 0,
                                                        "z_step_mm": 1}],
    }
    if skybox is not None:
        manifest["skybox"] = skybox
    return json.dumps(manifest).encode("utf-8")


def _valid_bundle():
    return {
        "x.json": _manifest_bytes(layers=[
            {"heightmap": "l0.png", "z_zero_mm": 0, "z_step_mm": 1},
            {"heightmap": "l1.png", "z_zero_mm": 0, "z_step_mm": 1},
        ]),
        "l0.png": _png(4, 4, 16),
        "l1.png": _png(4, 4, 16),
    }


class ManifestEntryNameTest(unittest.TestCase):

    def test_one_json(self):
        self.assertEqual(m.manifest_entry_name(["x.json"]), "x.json")

    def test_one_json_plus_editor(self):
        self.assertEqual(m.manifest_entry_name(["x.json", "editor.json"]), "x.json")

    def test_none_raises(self):
        with self.assertRaises(ValueError):
            m.manifest_entry_name(["editor.json", "a.png"])

    def test_two_raises(self):
        with self.assertRaises(ValueError):
            m.manifest_entry_name(["x.json", "y.json"])

    def test_subdirectory_json_alone_raises(self):
        with self.assertRaises(ValueError):
            m.manifest_entry_name(["sub/x.json"])


class ReadPngHeaderTest(unittest.TestCase):

    def test_16_bit_gray(self):
        self.assertEqual(m.read_png_header(_png(4, 3, 16)), (4, 3, 16, 0))

    def test_8_bit_gray(self):
        self.assertEqual(m.read_png_header(_png(4, 3, 8)), (4, 3, 8, 0))

    def test_non_png_raises(self):
        with self.assertRaises(ValueError):
            m.read_png_header(b"not a png at all")


class CheckBundleTest(unittest.TestCase):

    def test_valid_bundle_ok(self):
        self.assertEqual(m.check_bundle(_valid_bundle()), [])

    def test_missing_heightmap(self):
        bundle = _valid_bundle()
        del bundle["l0.png"]
        findings = m.check_bundle(bundle)
        self.assertTrue(any("l0.png" in f for f in findings))

    def test_8_bit_heightmap(self):
        bundle = _valid_bundle()
        bundle["l0.png"] = _png(4, 4, 8)
        findings = m.check_bundle(bundle)
        self.assertTrue(any("bit depth" in f for f in findings))

    def test_layer_dimension_mismatch(self):
        bundle = _valid_bundle()
        bundle["l1.png"] = _png(5, 5, 16)
        findings = m.check_bundle(bundle)
        self.assertTrue(any("dimensions" in f for f in findings))

    def _kind_mask_bundle(self, with_entries):
        bundle = _valid_bundle()
        bundle["x.json"] = _manifest_bytes(layers=[
            {"heightmap": "l0.png", "z_zero_mm": 0, "z_step_mm": 1, "kind_mask": "k0.png"},
            {"heightmap": "l1.png", "z_zero_mm": 0, "z_step_mm": 1},
            {"heightmap": "l1.png", "z_zero_mm": 0, "z_step_mm": 1, "kind_mask": "k2.png"},
        ])
        if with_entries:
            bundle["k0.png"] = _png(4, 4, 8)
            bundle["k2.png"] = _png(4, 4, 8)
        return bundle

    def _kind_mask_findings(self, findings):
        return [f for f in findings if "kind_mask: not supported" in f]

    def test_kind_mask_is_one_finding_per_layer_with_the_named_entry(self):
        found = self._kind_mask_findings(m.check_bundle(self._kind_mask_bundle(True)))
        self.assertEqual(sorted(found), ["layer 0 kind_mask: not supported",
                                         "layer 2 kind_mask: not supported"])

    def test_kind_mask_is_one_finding_per_layer_without_the_named_entry(self):
        found = self._kind_mask_findings(m.check_bundle(self._kind_mask_bundle(False)))
        self.assertEqual(sorted(found), ["layer 0 kind_mask: not supported",
                                         "layer 2 kind_mask: not supported"])

    def test_no_kind_mask_key_no_kind_mask_finding(self):
        self.assertEqual(self._kind_mask_findings(m.check_bundle(_valid_bundle())), [])

    def test_dotdot_path_is_a_finding(self):
        bundle = _valid_bundle()
        bundle["x.json"] = _manifest_bytes(layers=[
            {"heightmap": "../evil.png", "z_zero_mm": 0, "z_step_mm": 1},
        ])
        findings = m.check_bundle(bundle)
        self.assertTrue(any("unsafe" in f for f in findings))

    def test_two_manifests_one_finding(self):
        bundle = _valid_bundle()
        bundle["y.json"] = bundle["x.json"]
        findings = m.check_bundle(bundle)
        self.assertEqual(len(findings), 1)

    def test_unparsable_manifest_one_finding(self):
        bundle = _valid_bundle()
        bundle["x.json"] = b"{not json"
        findings = m.check_bundle(bundle)
        self.assertEqual(len(findings), 1)

    def test_cell_size_mm_zero(self):
        bundle = _valid_bundle()
        bundle["x.json"] = _manifest_bytes(cell_size_mm=0, layers=[
            {"heightmap": "l0.png", "z_zero_mm": 0, "z_step_mm": 1},
        ])
        bundle["l1.png"] = bundle["l0.png"]
        findings = m.check_bundle(bundle)
        self.assertTrue(any("cell_size_mm" in f for f in findings))

    def test_multiple_defects_multiple_findings(self):
        bundle = _valid_bundle()
        bundle["x.json"] = _manifest_bytes(cell_size_mm=0, layers=[
            {"heightmap": "missing.png", "z_zero_mm": 0, "z_step_mm": 1},
        ])
        findings = m.check_bundle(bundle)
        self.assertGreaterEqual(len(findings), 2)


class PackUnpackTest(unittest.TestCase):

    def _make_source_dir(self, root):
        os.makedirs(os.path.join(root, "skybox"))
        with open(os.path.join(root, "x.json"), "wb") as f:
            f.write(_manifest_bytes(layers=[
                {"heightmap": "l0.png", "z_zero_mm": 0, "z_step_mm": 1},
                {"heightmap": "l1.png", "z_zero_mm": 0, "z_step_mm": 1},
            ]))
        with open(os.path.join(root, "l0.png"), "wb") as f:
            f.write(_png(4, 4, 16))
        with open(os.path.join(root, "l1.png"), "wb") as f:
            f.write(_png(4, 4, 16))
        with open(os.path.join(root, "skybox", "sky.png"), "wb") as f:
            f.write(_png(2, 2, 8))
        with open(os.path.join(root, "gen.py"), "w") as f:
            f.write("# generator\n")
        os.makedirs(os.path.join(root, "__pycache__"))
        with open(os.path.join(root, "__pycache__", "gen.cpython.pyc"), "wb") as f:
            f.write(b"junk")

    def test_round_trip_identical_files(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = os.path.join(tmp, "x_source")
            os.makedirs(root)
            self._make_source_dir(root)
            data = m.pack_dir(root)
            files = m.unpack_bytes(data)
            expected = {
                "x.json", "l0.png", "l1.png", "skybox/sky.png", "gen.py",
            }
            self.assertEqual(set(files.keys()), expected)
            with open(os.path.join(root, "x.json"), "rb") as f:
                self.assertEqual(files["x.json"], f.read())

    def test_entries_sorted(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = os.path.join(tmp, "x_source")
            os.makedirs(root)
            self._make_source_dir(root)
            with zipfile.ZipFile(io.BytesIO(m.pack_dir(root))) as zf:
                names = zf.namelist()
            self.assertEqual(names, sorted(names))

    def test_pycache_excluded(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = os.path.join(tmp, "x_source")
            os.makedirs(root)
            self._make_source_dir(root)
            files = m.unpack_bytes(m.pack_dir(root))
            self.assertTrue(all("__pycache__" not in name for name in files))

    def test_pack_dir_deterministic(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = os.path.join(tmp, "x_source")
            os.makedirs(root)
            self._make_source_dir(root)
            self.assertEqual(m.pack_dir(root), m.pack_dir(root))

    def test_pack_dir_not_a_map_source_raises(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = os.path.join(tmp, "not_a_map")
            os.makedirs(root)
            with open(os.path.join(root, "notes.txt"), "w") as f:
                f.write("hi")
            with self.assertRaises(ValueError):
                m.pack_dir(root)

    def test_unpack_bytes_rejects_dotdot(self):
        buffer = io.BytesIO()
        with zipfile.ZipFile(buffer, "w") as zf:
            zf.writestr("../x.json", b"{}")
        with self.assertRaises(ValueError):
            m.unpack_bytes(buffer.getvalue())

    def test_unpack_bytes_skips_directory_entries(self):
        buffer = io.BytesIO()
        with zipfile.ZipFile(buffer, "w") as zf:
            zf.writestr("sub/", b"")
            zf.writestr("sub/x.json", b"{}")
        files = m.unpack_bytes(buffer.getvalue())
        self.assertNotIn("sub/", files)
        self.assertIn("sub/x.json", files)


class MainTest(unittest.TestCase):

    def _run(self, argv, cwd):
        old_cwd = os.getcwd()
        os.chdir(cwd)
        try:
            return m.main(argv)
        finally:
            os.chdir(old_cwd)

    def test_pack_non_map_dir_exits_2(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = os.path.join(tmp, "not_a_map")
            os.makedirs(root)
            with open(os.path.join(root, "notes.txt"), "w") as f:
                f.write("hi")
            self.assertEqual(self._run(["pack", root], tmp), 2)

    def test_check_bad_bundle_exits_1_and_prints_findings(self, ):
        with tempfile.TemporaryDirectory() as tmp:
            bundle_path = os.path.join(tmp, "bad.unbmap")
            buffer = io.BytesIO()
            with zipfile.ZipFile(buffer, "w") as zf:
                zf.writestr("x.json", b"{not json")
            with open(bundle_path, "wb") as f:
                f.write(buffer.getvalue())

            captured = io.StringIO()
            old_stdout = sys.stdout
            sys.stdout = captured
            try:
                code = self._run(["check", bundle_path], tmp)
            finally:
                sys.stdout = old_stdout
            self.assertEqual(code, 1)
            self.assertTrue(len(captured.getvalue().strip()) > 0)

    def test_unpack_without_force_then_with_force(self):
        with tempfile.TemporaryDirectory() as tmp:
            src = os.path.join(tmp, "x_source")
            os.makedirs(src)
            with open(os.path.join(src, "x.json"), "wb") as f:
                f.write(_manifest_bytes())
            with open(os.path.join(src, "l0.png"), "wb") as f:
                f.write(_png(4, 4, 16))
            bundle_path = os.path.join(tmp, "x.unbmap")
            with open(bundle_path, "wb") as f:
                f.write(m.pack_dir(src))

            dest = os.path.join(tmp, "existing_dest")
            os.makedirs(dest)
            with open(os.path.join(dest, "stale.txt"), "w") as f:
                f.write("stale")

            self.assertEqual(self._run(["unpack", bundle_path, "-o", dest], tmp), 2)
            self.assertEqual(
                self._run(["unpack", bundle_path, "-o", dest, "--force"], tmp), 0
            )
            self.assertTrue(os.path.exists(os.path.join(dest, "x.json")))
            self.assertTrue(os.path.exists(os.path.join(dest, "stale.txt")))


class MapSourceRoundTripTest(unittest.TestCase):
    """pack_dir then unpack_bytes over every real maps/*_source directory gives
    back each file's exact bytes under its '/'-separated relative name."""

    def _source_files(self, source_dir):
        files = {}
        for root, dirs, filenames in os.walk(source_dir):
            dirs[:] = [d for d in dirs if d != "__pycache__"]
            for filename in filenames:
                full = os.path.join(root, filename)
                rel = os.path.relpath(full, source_dir).replace(os.sep, "/")
                with open(full, "rb") as f:
                    files[rel] = f.read()
        return files

    # ISSUE 26-12-09-03 map_pack_test round-trips whatever *_source folders sit in the checkout
    def test_every_map_source_round_trips_byte_exact(self):
        sources = sorted(p for p in Path("maps").glob("*_source") if p.is_dir())
        self.assertGreater(len(sources), 0)
        for source_dir in sources:
            with self.subTest(source=source_dir.name):
                unpacked = m.unpack_bytes(m.pack_dir(str(source_dir)))
                self.assertEqual(unpacked, self._source_files(str(source_dir)))


if __name__ == "__main__":
    unittest.main()
