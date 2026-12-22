#!/usr/bin/env python3
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

"""The structure colours of maps/tools/editor/model.js against unbound/structure/structure_style.hpp."""
import re
import unittest
from pathlib import Path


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
