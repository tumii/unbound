# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

"""The HUD sets config.sh writes for footage: complete, and without the follow-only elements."""

import pathlib
import re
import subprocess
import tempfile
import unittest

# The runfiles root, or the repo root when run by hand: config.sh reads configs/ below it.
ROOT = pathlib.Path(__file__).absolute().parents[3]
CONFIG_SH = "tools/capture/advent/config.sh"
SETS = ("ego", "spot", "keys", "voice")
ELEMENT = re.compile(r"((?:hud|spectator)_element_\d+) = (.*)")


def elements(path):
    """The element lines of a HUD file as {key: value}; a key given twice is an error."""
    found = {}
    for line in path.read_text().splitlines():
        match = ELEMENT.fullmatch(line)
        if match:
            if match[1] in found:
                raise AssertionError(f"{path.name}: {match[1]} twice")
            found[match[1]] = match[2]
    return found


class CaptureHudSetsTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        tmp = tempfile.TemporaryDirectory()
        cls.addClassCleanup(tmp.cleanup)
        cls.dir = pathlib.Path(tmp.name) / "config"
        subprocess.run(
            ["bash", "-euc", f'source {CONFIG_SH}; advent_config "$1"; voice_hud "$1"', "bash",
             str(cls.dir)],
            cwd=ROOT, check=True)
        cls.shipped = elements(ROOT / "configs/default.hud.cfg")

    def test_the_shipped_file_has_follow_only_elements_to_blank(self):
        self.assertTrue(any("when=follow" in value for value in self.shipped.values()))

    def test_no_set_draws_a_follow_only_element(self):
        for name in SETS:
            with self.subTest(set=name):
                self.assertNotIn("when=follow", (self.dir / f"{name}.hud.cfg").read_text())

    def test_every_set_has_all_64_lines_of_both_layouts(self):
        for name in SETS:
            with self.subTest(set=name):
                keys = list(elements(self.dir / f"{name}.hud.cfg"))
                self.assertEqual(sum(key.startswith("hud_") for key in keys), 64)
                self.assertEqual(sum(key.startswith("spectator_") for key in keys), 64)

    def test_every_player_element_left_is_the_shipped_one(self):
        for name in SETS:
            with self.subTest(set=name):
                left = {key: value for key, value in elements(self.dir / f"{name}.hud.cfg").items()
                        if key.startswith("hud_") and value}
                self.assertTrue(left)
                self.assertEqual(left, {key: self.shipped[key] for key in left})


if __name__ == "__main__":
    unittest.main()
