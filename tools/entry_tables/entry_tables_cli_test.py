# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.
"""entry_tables' command line, run as a subprocess: which seconds extract refuses."""

import os
import subprocess
import tempfile
import unittest

TOOL = os.path.join(os.path.dirname(os.path.abspath(__file__)), "entry_tables")


class ExtractSecondsTest(unittest.TestCase):
    def setUp(self):
        directory = tempfile.TemporaryDirectory()
        self.addCleanup(directory.cleanup)
        self.out = os.path.join(directory.name, "out.agents.ubd")
        self.replay = os.path.join(directory.name, "no_such_replay")

    def extract(self, start, duration, exit_code):
        """What the tool prints for a replay that is not there; it must write nothing."""
        result = subprocess.run(
            [TOOL, "extract", self.replay, self.out, start, duration],
            capture_output=True,
            text=True,
            check=False,
        )
        self.assertEqual(result.returncode, exit_code)
        self.assertFalse(os.path.exists(self.out))
        return result.stdout + result.stderr

    def test_seconds_that_are_no_time_print_the_usage(self):
        for bad in ("nan", "inf", "-inf", "-1", "1e30", "x", "", "12,5", "1s", "1 2"):
            for start, duration in ((bad, "1"), ("0", bad)):
                with self.subTest(start=start, duration=duration):
                    self.assertIn("usage:", self.extract(start, duration, 2))

    def test_usable_seconds_get_as_far_as_the_missing_replay(self):
        for start, duration in (("0", "1"), ("12.5", "0.25")):
            with self.subTest(start=start, duration=duration):
                printed = self.extract(start, duration, 1)
                self.assertNotIn("usage:", printed)
                self.assertIn(self.replay, printed)


if __name__ == "__main__":
    unittest.main()
