#!/usr/bin/env python3
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

"""dist/BUILD.bazel's :layout_test -- the portable zip's layout test.

Opens the Linux-buildable :data_zip and checks its entry list is exactly:
unbound/unbound.portable, unbound/tools/import_t2_voices.py, unbound/LICENSE.md,
unbound/THIRD-PARTY-NOTICES.txt, one unbound/maps/<name>.map.ubd
per file the test's own //maps:default data dep provides plus
unbound/maps/internal_maps.txt from its //maps:internal_maps data dep, one
unbound/sounds/<path> per .wav file its own //sounds:voice_samples data dep provides
(<path> relative to sounds/, at any depth, e.g. voice/<pack>/<stem>.wav), and one
unbound/configs/<name> per file its own //configs:default_cfgs data dep
provides -- so the expected list tracks those targets instead of being
pinned here. The two licence files hold the bytes of LICENSE.md and of
//dist/notices:third_party_notices.
"""
import os
import unittest
import zipfile


class LayoutTest(unittest.TestCase):
    def test_data_zip_contains_exactly_the_portable_folder_layout(self):
        with zipfile.ZipFile("dist/data_zip.zip") as archive:
            entries = {name for name in archive.namelist() if not name.endswith("/")}

        expected_maps = {"unbound/maps/" + name for name in os.listdir("maps") if name.endswith(".map.ubd") or name == "internal_maps.txt"}
        expected_configs = {
            "unbound/configs/" + name
            for name in os.listdir("configs")
            if (name.startswith("default.") and name.endswith(".cfg"))
            or name in ("rabbit.server.cfg", "ftdm.server.cfg", "competitive.server.cfg",
                        "tutorial.loadouts.cfg",
                        "low.graphics.cfg", "medium.graphics.cfg", "high.graphics.cfg")
        }
        expected_sounds = {
            "unbound/sounds/" + os.path.relpath(os.path.join(root, name), "sounds")
            for root, _, names in os.walk("sounds")
            for name in names
            if name.endswith(".wav")
        }
        self.assertTrue(expected_maps, "maps/ data dep produced no .map.ubd files")
        self.assertTrue(expected_sounds, "sounds/ data dep produced no .wav files")
        self.assertTrue(expected_configs, "configs/ data dep produced no config files")

        fixed = {
            "unbound/unbound.portable",
            "unbound/tools/import_t2_voices.py",
            "unbound/LICENSE.md",
            "unbound/THIRD-PARTY-NOTICES.txt",
        }
        expected = expected_maps | expected_sounds | expected_configs | fixed
        self.assertEqual(entries, expected)

    def test_licence_files_are_the_repositorys(self):
        with zipfile.ZipFile("dist/data_zip.zip") as archive:
            for name, source in (("LICENSE.md", "LICENSE.md"),
                                 ("THIRD-PARTY-NOTICES.txt", "dist/notices/THIRD-PARTY-NOTICES.txt")):
                with self.subTest(name=name):
                    with open(source, "rb") as f:
                        want = f.read()
                    self.assertEqual(archive.read("unbound/" + name), want)


if __name__ == "__main__":
    unittest.main()
