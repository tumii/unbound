# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.
"""The route_search binary's final --out write: atomic, with no <out>.tmp left behind.

Runs the binary seeds-only on katabatic_ta as a subprocess from the runfiles root.
"""

import os
import re
import subprocess
import tempfile
import unittest

BINARY = os.path.join("tools", "route_search", "route_search")
ARGS = [
    "--map", "katabatic_ta", "--seeds", "plain", "--spawn-grid", "even",
    "--max-rollouts-per-start", "0", "--depth-bases", "0", "--jobs", "4",
]


def run(out_path):
    return subprocess.run([BINARY, *ARGS, "--out", out_path], capture_output=True, text=True,
                          check=False)


class FinalOutWrite(unittest.TestCase):
    def test_finished_run_leaves_the_route_and_no_tmp(self):
        tmp = os.environ.get("TEST_TMPDIR") or tempfile.mkdtemp()
        out = os.path.join(tmp, "r.json")
        proc = run(out)
        self.assertEqual(proc.returncode, 0, proc.stderr[-2000:])
        self.assertFalse(os.path.exists(out + ".tmp"))
        with open(out, encoding="utf-8") as f:
            text = f.read()
        self.assertTrue(text.strip())
        stdout_tier = re.search(r"\btier=(\d+)", proc.stdout)
        self.assertIsNotNone(stdout_tier, proc.stdout)
        file_tier = re.search(r'"tier"\s*:\s*(\d+)', text)
        self.assertIsNotNone(file_tier, text)
        self.assertEqual(file_tier.group(1), stdout_tier.group(1))

    def test_failed_rename_removes_the_tmp(self):
        # <out> is a non-empty directory, so renaming <out>.tmp onto it fails.
        tmp = tempfile.mkdtemp(dir=os.environ.get("TEST_TMPDIR"))
        out = os.path.join(tmp, "r.json")
        os.mkdir(out)
        with open(os.path.join(out, "keep"), "w", encoding="utf-8") as f:
            f.write("x")
        proc = run(out)
        self.assertNotEqual(proc.returncode, 0, proc.stderr[-2000:])
        self.assertIn(f"route_search: cannot write {out}\n", proc.stderr)
        self.assertFalse(os.path.exists(out + ".tmp"))
        self.assertTrue(os.path.isdir(out))


if __name__ == "__main__":
    unittest.main()
