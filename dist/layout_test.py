#!/usr/bin/env python3
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

"""dist/BUILD.bazel's :layout_test -- the portable zip's layout test.

Opens the Linux-buildable :data_zip and checks its entry list is exactly:
unbound/unbound.portable, unbound/tools/import_t2_voices.py, one unbound/maps/<name>.ubdmap
per file the test's own //maps:default_ubdmaps data dep provides plus
unbound/maps/internal_maps.txt from its //maps:internal_maps data dep, one
unbound/sounds/<path> per .wav file its own //sounds:voice_samples data dep provides
(<path> relative to sounds/, at any depth, e.g. voice/<pack>/<stem>.wav), and one
unbound/configs/<name> per file its own //configs:default_cfgs data dep
provides -- so the expected list tracks those targets instead of being
pinned here.
"""
import os
import unittest
import zipfile


class LayoutTest(unittest.TestCase):
    def test_data_zip_contains_exactly_the_portable_folder_layout(self):
        with zipfile.ZipFile("dist/data_zip.zip") as archive:
            entries = {name for name in archive.namelist() if not name.endswith("/")}

        expected_maps = {"unbound/maps/" + name for name in os.listdir("maps") if name.endswith(".ubdmap") or name == "internal_maps.txt"}
        expected_configs = {
            "unbound/configs/" + name
            for name in os.listdir("configs")
            if (name.startswith("default.") and name.endswith(".cfg"))
            or name in ("rabbit.server.cfg", "ftdm.server.cfg", "tutorial.loadouts.cfg")
        }
        expected_sounds = {
            "unbound/sounds/" + os.path.relpath(os.path.join(root, name), "sounds")
            for root, _, names in os.walk("sounds")
            for name in names
            if name.endswith(".wav")
        }
        self.assertTrue(expected_maps, "maps/ data dep produced no .ubdmap files")
        self.assertTrue(expected_sounds, "sounds/ data dep produced no .wav files")
        self.assertTrue(expected_configs, "configs/ data dep produced no config files")

        fixed = {"unbound/unbound.portable", "unbound/tools/import_t2_voices.py"}
        expected = expected_maps | expected_sounds | expected_configs | fixed
        self.assertEqual(entries, expected)


if __name__ == "__main__":
    unittest.main()
