#!/usr/bin/env python3
"""Tests for maps/tools/map_editor_server.py -- PLAN-map-editor-launcher.md's Test contract.

Skeleton: the coder wires the py_test target and one route() case so the target
exists and passes; the tester fills in the rest of the Test contract."""
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

import map_editor_server as s


class RouteTest(unittest.TestCase):

    def test_root_is_index_html(self):
        self.assertEqual(s.route("GET", "/"), ("static", "index.html"))


if __name__ == "__main__":
    unittest.main()
