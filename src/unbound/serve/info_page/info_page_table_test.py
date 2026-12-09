# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

"""Tests the weapon table of the generated info page against the info_stats JSON it was built
from (the end-to-end form of make_info_page.py's weapon_table docstring), and its Slots card
against the suits' slot capacities."""

import html.parser
import json
import os
import re
import unittest


def generated(name):
    """The path of `name`, a generated file of //src/unbound/serve."""
    return os.path.join(os.environ['TEST_SRCDIR'], os.environ['TEST_WORKSPACE'], 'src', 'unbound',
                        'serve', name)


class Tables(html.parser.HTMLParser):
    """Every table of a page, as lists of rows of cell texts; header rows hold `th` cells."""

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
    global HEADER, ROWS, STATS
    with open(generated('info_stats.json')) as f:
        STATS = json.load(f)
    parser = Tables()
    with open(generated('info.html')) as f:
        parser.feed(f.read())
    table = next(t for t in parser.tables if t and 'TTK L' in t[0])
    HEADER, ROWS = table[0], [row for row in table[1:] if row]


def weapon_display(name):
    return next(w['display_name'] for w in STATS['weapons'] if w['name'] == name)


def notes_of(title):
    found = [row for row in ROWS if row[0] == title]
    assert len(found) == 1, title
    return found[0][-1]


class WeaponTableTest(unittest.TestCase):
    def test_only_notes_may_be_empty(self):
        self.assertTrue(ROWS)
        for row in ROWS:
            self.assertEqual(len(row), len(HEADER), row[0])
            self.assertNotIn('', row[:-1], row[0])

    def test_each_row_without_numbers_says_why(self):
        for title, reason in ((weapon_display('boom_blaster'), 'push damage per part'),
                              (weapon_display('shock_baton'), 'target energy'),
                              (weapon_display('railgun'), 'the pouch decides'),
                              (weapon_display('sword'), 'no DpS: hits only within reach'),
                              (weapon_display('speed_lance'), 'closing speed'),
                              (weapon_display('grapple'), 'no damage or push'),
                              ('Explosive payload', 'the pouch decides'),
                              ('Impulse payload', 'the pouch decides'),
                              ('Shock payload', 'the pouch decides'),
                              ('Rubber payload', 'no damage or push')):
            self.assertIn(reason, notes_of(title), title)

    def test_the_railgun_note_shows_the_json_pouch_and_refill(self):
        rail = next(w for w in STATS['weapons'] if w['name'] == 'railgun')
        self.assertEqual(len(rail['pouch_shots']), len(STATS['suits']))
        pouch = '/'.join(str(n) for n in rail['pouch_shots'])
        refill = f"{rail['pouch_refill_s']:g}\N{NO-BREAK SPACE}s"
        self.assertIn(f'pouch {pouch} shots, {refill} refill per shot',
                      notes_of(weapon_display('railgun')))


class WeaponGraphTest(unittest.TestCase):
    def page(self):
        with open(generated('info.html')) as f:
            return f.read()

    def test_no_two_graphed_weapons_share_colour_column_and_mark(self):
        text = self.page()
        start = text.index('id="weapon-graph-data">') + len('id="weapon-graph-data">')
        data = json.loads(text[start:text.index('</script>', start)])
        keys = [(w['color'], w['column'], w['marked']) for w in data['weapons']]
        self.assertEqual(len(keys), len(set(keys)), keys)

    def test_one_suit_box_per_suit(self):
        boxes = SuitBoxes()
        boxes.feed(self.page())
        self.assertEqual(sorted(boxes.suits), sorted(s['name'] for s in STATS['suits']))


class SlotsCardTest(unittest.TestCase):
    """The equipment tab's Slots card states the slot rule; the JSON's suit capacities keep it
    true."""

    def card_text(self):
        with open(generated('info.html')) as f:
            text = f.read()
        start = text.index('id="equipment-stat-slots"')
        card = text[start:text.index('</article>', start)]
        return ' '.join(re.sub(r'<[^>]+>', ' ', card).split())

    def test_the_card_states_the_slot_rule(self):
        text = self.card_text()
        self.assertIn('Every suit carries a sidearm and a small weapon', text)
        self.assertIn('larger suits add medium and large slots', text)
        self.assertIn('a larger slot also takes a smaller weapon, except a sidearm: it fits the '
                      'sidearm slot only', text)
        self.assertIn('Utility Arm is a slot of its own', text)

    def test_every_suit_has_a_sidearm_and_a_small_slot(self):
        for suit in STATS['suits']:
            self.assertGreaterEqual(suit['slots']['sidearm'], 1, suit['name'])
            self.assertGreaterEqual(suit['slots']['small'], 1, suit['name'])

    def test_larger_suits_add_medium_and_large_slots(self):
        slots = [suit['slots'] for suit in STATS['suits']]
        for size in ('medium', 'large'):
            counts = [s[size] for s in slots]
            self.assertEqual(counts, sorted(counts), size)
            self.assertGreater(counts[-1], 0, size)


class SuitBoxes(html.parser.HTMLParser):
    """The data-suit values of every input on a page."""

    def __init__(self):
        super().__init__()
        self.suits = []

    def handle_starttag(self, tag, attrs):
        attrs = dict(attrs)
        if tag == 'input' and 'data-suit' in attrs:
            self.suits.append(attrs['data-suit'])


if __name__ == '__main__':
    unittest.main()
