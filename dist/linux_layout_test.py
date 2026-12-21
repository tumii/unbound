#!/usr/bin/env python3
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

"""dist/BUILD.bazel's :linux_layout_test -- the Linux tarball's layout test.

Opens :unbound_linux_tar and checks, against the contract in the target's comment:
its file entries are exactly unbound/unbound, unbound/libSDL3.so.0,
unbound/README.txt, unbound/unbound.portable, unbound/tools/import_t2_voices.py and the data part derived from the
test's own //maps:default, //maps:internal_maps, //sounds:voice_samples (every
.wav below sounds/ at any depth, as unbound/sounds/<path>) and //configs:default_cfgs
data deps; no path occurs twice; the client is owner-executable; the README holds
dist/README-linux.txt's bytes; and, unpacked, `ldd` resolves libSDL3.so.0 inside the
unpacked folder with nothing "not found".
"""
import os
import stat
import subprocess
import tarfile
import unittest

TARBALL = "dist/unbound-linux-x64.tar.gz"


def _expected_data():
    maps = {"unbound/maps/" + n for n in os.listdir("maps") if n.endswith(".map.ubd") or n == "internal_maps.txt"}
    sounds = {
        "unbound/sounds/" + os.path.relpath(os.path.join(root, n), "sounds")
        for root, _, names in os.walk("sounds")
        for n in names
        if n.endswith(".wav")
    }
    configs = {
        "unbound/configs/" + n
        for n in os.listdir("configs")
        if (n.startswith("default.") and n.endswith(".cfg")) or n in (
            "rabbit.server.cfg", "ftdm.server.cfg", "competitive.server.cfg",
            "tutorial.loadouts.cfg",
            "low.graphics.cfg", "medium.graphics.cfg", "high.graphics.cfg")
    }
    return maps, sounds, configs


class LinuxLayoutTest(unittest.TestCase):
    def setUp(self):
        self.archive = tarfile.open(TARBALL, "r:gz")
        self.addCleanup(self.archive.close)

    def test_file_entries_are_exactly_the_documented_set(self):
        entries = {m.name for m in self.archive.getmembers() if not m.isdir()}
        maps, sounds, configs = _expected_data()
        for label, part in (("maps", maps), ("sounds", sounds), ("configs", configs)):
            self.assertTrue(part, label + " data dep produced no files")
        expected = maps | sounds | configs | {
            "unbound/unbound",
            "unbound/libSDL3.so.0",
            "unbound/README.txt",
            "unbound/unbound.portable",
            "unbound/tools/import_t2_voices.py",
        }
        self.assertEqual(entries, expected)

    def test_no_path_occurs_twice(self):
        names = [m.name.rstrip("/") for m in self.archive.getmembers()]
        duplicates = sorted({n for n in names if names.count(n) > 1})
        self.assertEqual(duplicates, [])

    def test_client_is_owner_executable(self):
        client = self.archive.getmember("unbound/unbound")
        self.assertTrue(client.isfile())
        self.assertTrue(client.mode & stat.S_IXUSR)

    def test_readme_is_the_linux_readme(self):
        with open("dist/README-linux.txt", "rb") as f:
            want = f.read()
        self.assertEqual(self.archive.extractfile("unbound/README.txt").read(), want)

    def test_unpacked_client_resolves_sdl_beside_itself(self):
        dest = os.path.join(os.path.realpath(os.environ["TEST_TMPDIR"]), "unpacked")
        os.makedirs(dest, exist_ok=True)
        self.archive.extractall(dest)
        folder = os.path.join(dest, "unbound")
        env = {k: v for k, v in os.environ.items() if k != "LD_LIBRARY_PATH"}
        out = subprocess.run(
            ["ldd", os.path.join(folder, "unbound")], env=env, capture_output=True, text=True, check=True
        ).stdout
        self.assertNotIn("not found", out)
        sdl = [line for line in out.splitlines() if "libSDL3.so.0" in line]
        self.assertEqual(len(sdl), 1, out)
        resolved = sdl[0].split("=>", 1)[1].split("(")[0].strip()
        self.assertTrue(os.path.realpath(resolved).startswith(os.path.realpath(folder) + os.sep), out)


if __name__ == "__main__":
    unittest.main()
