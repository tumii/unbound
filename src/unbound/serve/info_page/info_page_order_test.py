# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

"""Tests the stats tab's family order end to end: graph_rows on the real info_stats JSON lists
the LEAD_FAMILIES rows first, in that order, and the generated page's weapon table follows it."""

import html.parser
import json
import os
import sys
import unittest

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import make_info_page as m  # noqa: E402


def generated(name):
    """The path of `name`, a generated file of //src/unbound/serve."""
    return os.path.join(os.environ['TEST_SRCDIR'], os.environ['TEST_WORKSPACE'], 'src', 'unbound',
                        'serve', name)


class Tables(html.parser.HTMLParser):
    """Every table of a page, as lists of rows of cell texts."""

    def __init__(self):
        super().__init__(convert_charrefs=True)
        self.tables, self._cell = [], None

    def handle_starttag(self, tag, attrs):
        if tag == 'table':
            self.tables.append([])
        elif tag == 'tr' and self.tables:
            self.tables[-1].append([])
        elif tag in ('th', 'td') and self.tables and self.tables[-1]:
            self._cell = []

    def handle_endtag(self, tag):
        if tag in ('th', 'td') and self._cell is not None:
            self.tables[-1][-1].append(''.join(self._cell).strip())
            self._cell = None

    def handle_data(self, data):
        if self._cell is not None:
            self._cell.append(data)


def setUpModule():
    global WEAPONS, ROWS
    with open(generated('info_stats.json')) as f:
        WEAPONS = json.load(f)['weapons']
    ROWS = m.graph_rows(WEAPONS)


def lead_titles():
    """The family title of each LEAD_FAMILIES entry, from its graphed sized weapons in column
    order (S, M, L)."""
    shown = m.graphed_weapons(WEAPONS)
    order = {label: i for i, label in enumerate(m.GRAPH_COLUMNS)}
    titles = []
    for family in m.LEAD_FAMILIES:
        sized = [w for w in shown if w['family'] == family and w['category'] != 'sidearm']
        sized.sort(key=lambda w: order[m.graph_column(w)])
        if sized:
            titles.append(m.family_title(sized))
        else:  # a family of sidearms only: its row is titled by the sidearm's display name
            titles.append(next(w['display_name'] for w in shown if w['family'] == family))
    return titles


class GraphRowOrder(unittest.TestCase):

    def test_rows_start_with_lead_families_in_order(self):
        titles = [title for title, _ in ROWS]
        self.assertEqual(titles[:len(m.LEAD_FAMILIES)], lead_titles())

    def test_no_row_beyond_the_lead_families_while_none_other_is_graphed(self):
        shown = m.graphed_weapons(WEAPONS)
        row_keys = {m.SIDEARM_ROWS.get(w['name'], m.SIDEARM_ROWS.get(w['family'], w['family']))
                    for w in shown}
        self.assertLessEqual(row_keys, set(m.LEAD_FAMILIES))
        self.assertEqual(len(ROWS), len(m.LEAD_FAMILIES))

    def test_weapon_table_lists_graph_rows_first_in_matrix_order(self):
        parser = Tables()
        with open(generated('info.html')) as f:
            parser.feed(f.read())
        table = next(t for t in parser.tables if t and 'TTK L' in t[0])
        names = [row[0] for row in table[1:] if row]
        expected = [cells[c]['display_name'] for _, cells in ROWS
                    for c in m.GRAPH_COLUMNS if c in cells]
        self.assertEqual(names[:len(expected)], expected)


if __name__ == '__main__':
    unittest.main()
