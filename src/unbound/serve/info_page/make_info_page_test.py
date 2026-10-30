"""Tests for make_info_page.py, written from its function docstrings."""

import os
import sys
import unittest

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import make_info_page as m  # noqa: E402


class GeneratorTest(unittest.TestCase):
    def test_exposes_the_weapon_viewer_functions(self):
        for name in ('graph_rows', 'pattern_ttk', 'check_graph_data', 'graph_json',
                     'weapon_table', 'SIDEARM_ROWS'):
            self.assertTrue(hasattr(m, name), name)


if __name__ == '__main__':
    unittest.main()
