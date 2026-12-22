#!/usr/bin/env python3
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

"""dist/BUILD.bazel's :server_layout_test -- the dedicated-server tarball's layout test.

Opens :unbound_server_linux_tar and checks, against the contract in the target's comment:
its file entries are exactly unbound-server/unbound-server, unbound-server/README.txt,
unbound-server/LICENSE.md, unbound-server/THIRD-PARTY-NOTICES.txt and
the data part derived from the test's own //maps:default, //maps:internal_maps and
//configs:default_cfgs data deps (so no sounds, marker or SDL); the directory
unbound-server/replays exists and is empty; no path occurs twice; the server is
owner-executable; the README holds dist/README-server.txt's bytes; the licence
files hold the bytes of LICENSE.md and //dist/notices:third_party_notices; and, unpacked, `ldd`
reports nothing "not found" and no libSDL3.
"""
import os
import stat
import subprocess
import tarfile
import unittest

TARBALL = "dist/unbound-server-linux-x64.tar.gz"
SERVER = "unbound-server/unbound-server"
REPLAYS = "unbound-server/replays"


def _expected_data():
    maps = {"unbound-server/maps/" + n for n in os.listdir("maps") if n.endswith(".map.ubd") or n == "internal_maps.txt"}
    configs = {
        "unbound-server/configs/" + n
        for n in os.listdir("configs")
        if (n.startswith("default.") and n.endswith(".cfg")) or n in (
            "rabbit.server.cfg", "ftdm.server.cfg", "competitive.server.cfg",
            "tutorial.loadouts.cfg",
            "low.graphics.cfg", "medium.graphics.cfg", "high.graphics.cfg")
    }
    return maps, configs


class ServerLayoutTest(unittest.TestCase):
    def setUp(self):
        self.archive = tarfile.open(TARBALL, "r:gz")
        self.addCleanup(self.archive.close)

    def test_file_entries_are_exactly_the_documented_set(self):
        entries = {m.name for m in self.archive.getmembers() if not m.isdir()}
        maps, configs = _expected_data()
        for label, part in (("maps", maps), ("configs", configs)):
            self.assertTrue(part, label + " data dep produced no files")
        expected = maps | configs | {
            SERVER,
            "unbound-server/README.txt",
            "unbound-server/LICENSE.md",
            "unbound-server/THIRD-PARTY-NOTICES.txt",
        }
        self.assertEqual(entries, expected)

    def test_replays_is_an_empty_directory(self):
        members = self.archive.getmembers()
        dirs = [m for m in members if m.isdir() and m.name.rstrip("/") == REPLAYS]
        self.assertEqual(len(dirs), 1, [m.name for m in members])
        inside = [m.name for m in members if m.name.startswith(REPLAYS + "/") and m.name.rstrip("/") != REPLAYS]
        self.assertEqual(inside, [])

    def test_no_path_occurs_twice(self):
        names = [m.name.rstrip("/") for m in self.archive.getmembers()]
        duplicates = sorted({n for n in names if names.count(n) > 1})
        self.assertEqual(duplicates, [])

    def test_server_is_owner_executable(self):
        server = self.archive.getmember(SERVER)
        self.assertTrue(server.isfile())
        self.assertTrue(server.mode & stat.S_IXUSR)

    def test_readme_is_the_server_readme(self):
        with open("dist/README-server.txt", "rb") as f:
            want = f.read()
        self.assertEqual(self.archive.extractfile("unbound-server/README.txt").read(), want)

    def test_licence_files_are_the_repositorys(self):
        for name, source in (("LICENSE.md", "LICENSE.md"),
                             ("THIRD-PARTY-NOTICES.txt", "dist/notices/THIRD-PARTY-NOTICES.txt")):
            with self.subTest(name=name):
                with open(source, "rb") as f:
                    want = f.read()
                self.assertEqual(self.archive.extractfile("unbound-server/" + name).read(), want)

    def test_unpacked_server_links_without_sdl(self):
        dest = os.path.join(os.path.realpath(os.environ["TEST_TMPDIR"]), "unpacked")
        os.makedirs(dest, exist_ok=True)
        self.archive.extractall(dest)
        env = {k: v for k, v in os.environ.items() if k != "LD_LIBRARY_PATH"}
        out = subprocess.run(
            ["ldd", os.path.join(dest, SERVER)], env=env, capture_output=True, text=True, check=True
        ).stdout
        self.assertNotIn("not found", out)
        self.assertNotIn("libSDL3", out)


if __name__ == "__main__":
    unittest.main()
