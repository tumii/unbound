"""Tests for make_info_page.py's weapon viewer and weapon table, written from its docstrings.

Fixtures are hand-built minimal weapon dicts; SIDEARM_ROWS and LEAD_FAMILIES are patched to
fixture families wherever a test is not about them, so no test depends on the game's catalogue.
"""

import html.parser
import json
import os
import sys
import unittest
from unittest import mock

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import make_info_page as m  # noqa: E402

TICK_S = 0.01

SIZES = {'S': 'small', 'M': 'medium', 'L': 'large'}


def weapon(name, family=None, category='medium', **fields):
    """A weapon row with every stats field present and neutral."""
    row = {
        'name': name, 'display_name': name.replace('_', ' ').title(),
        'family': family or name, 'category': category,
        'projectile': 'bullet', 'projectile_display': 'Bullet',
        'behavior': 'impact', 'behavior_display': 'Impact',
        'payload': 'none', 'payload_display': 'None',
        'automatic': False, 'pellets': 1, 'cooldown_s': 0.1, 'speed_kmh': 1000,
        'lifetime_s': 1, 'hit_impulse': 10, 'magazine': 0, 'reload_s': 0, 'spinup_s': 0,
        'blast_radius_m': 0, 'blast_hp': 0, 'blast_push': 0, 'impact_hp': 10,
        'blast_delay_s': 0, 'shot_hp': 10, 'dps': 100, 'color': '#808080', 'graphed': True,
        'shot_ticks': [0, 10], 'blast_delay_ticks': 0, 'arm_delay_s': 0,
        'fuse_after_impact_s': 0, 'bounce_window_s': 0, 'hard_fuse_s': 0,
        'to_kill': [10, 20, 30], 'ttk_s': [0.9, 1.9, 2.9],
    }
    # Only sidearm and sized rows are graphed (graph_rows has a column for nothing else).
    row['graphed'] = category in ('sidearm', 'small', 'medium', 'large')
    row.update(fields)
    return row


def family(name, columns='SML'):
    return [weapon(f'{name}_{c.lower()}', name, SIZES[c]) for c in columns]


def sidearm(name, fam=None, **fields):
    return weapon(name, fam or name, 'sidearm', **fields)


def suits():
    return [{'name': n.lower(), 'display_name': n, 'kill_hp': hp}
            for n, hp in (('Light', 100), ('Medium', 200), ('Heavy', 300))]


def stats(weapons):
    return {'global': {'tick_s': TICK_S, 'full_falloff_fraction': 0.5},
            'suits': suits(), 'weapons': weapons}


def patched(sidearm_rows=None, lead=()):
    """Patches SIDEARM_ROWS and LEAD_FAMILIES to fixture values for one test."""
    return mock.patch.multiple(m, SIDEARM_ROWS=dict(sidearm_rows or {}), LEAD_FAMILIES=tuple(lead))


def names(row):
    return {col: w['name'] for col, w in row[1].items()}


class TableParser(html.parser.HTMLParser):
    """Collects the header cells and the body rows (lists of cell texts) of one table."""

    def __init__(self):
        super().__init__()
        self.header, self.rows = [], []
        self._section, self._cell = None, None

    def handle_starttag(self, tag, attrs):
        if tag in ('thead', 'tbody'):
            self._section = tag
        elif tag == 'tr' and self._section == 'tbody':
            self.rows.append([])
        elif tag in ('th', 'td'):
            self._cell = []

    def handle_endtag(self, tag):
        if tag in ('th', 'td') and self._cell is not None:
            text = ''.join(self._cell).strip()
            (self.header if self._section == 'thead' else self.rows[-1]).append(text)
            self._cell = None
        elif tag in ('thead', 'tbody'):
            self._section = None

    def handle_data(self, data):
        if self._cell is not None:
            self._cell.append(data)


def parse_table(markup):
    parser = TableParser()
    parser.feed(markup)
    return parser


class GraphRowsTest(unittest.TestCase):
    def catalogue_fixture(self):
        """Every SIDEARM_ROWS key as a sidearm and every SIDEARM_ROWS value and LEAD_FAMILIES
        entry as an S/M/L family, so the module's own constants are satisfied."""
        weapons = []
        families = list(dict.fromkeys(list(m.SIDEARM_ROWS.values()) + list(m.LEAD_FAMILIES)))
        for fam in families:
            weapons += family(fam)
        for key in m.SIDEARM_ROWS:
            weapons.append(sidearm(key))
        return weapons

    def test_a_listed_sidearm_joins_its_familys_row(self):
        rows = m.graph_rows(self.catalogue_fixture())
        for key, target in m.SIDEARM_ROWS.items():
            joined = [r for r in rows if names(r).get('SA') == key]
            self.assertEqual(len(joined), 1, key)
            self.assertEqual(names(joined[0]),
                             {'SA': key, 'S': f'{target}_s', 'M': f'{target}_m',
                              'L': f'{target}_l'})

    def test_thumper_and_grenade_launcher_share_a_row(self):
        weapons = family('grenade_launcher') + [sidearm('thumper')]
        with patched({'thumper': 'grenade_launcher'}):
            rows = m.graph_rows(weapons)
        self.assertEqual([names(r) for r in rows],
                         [{'SA': 'thumper', 'S': 'grenade_launcher_s',
                           'M': 'grenade_launcher_m', 'L': 'grenade_launcher_l'}])

    def test_a_sidearm_keyed_by_family_joins_too(self):
        weapons = family('blaster') + [sidearm('pea_shooter', 'peas')]
        with patched({'peas': 'blaster'}):
            rows = m.graph_rows(weapons)
        self.assertEqual(len(rows), 1)
        self.assertEqual(names(rows[0])['SA'], 'pea_shooter')

    def test_an_unlisted_sidearm_is_alone_in_its_row(self):
        weapons = family('blaster') + [sidearm('pistol')]
        with patched():
            rows = m.graph_rows(weapons)
        self.assertIn({'SA': 'pistol'}, [names(r) for r in rows])
        alone = [r for r in rows if names(r) == {'SA': 'pistol'}][0]
        self.assertEqual(alone[0], 'Pistol')

    def test_non_graphed_and_flag_weapons_are_absent(self):
        weapons = family('blaster') + [weapon('hidden_m', 'hidden', graphed=False),
                                        weapon('flag_m', 'flag')]
        with patched():
            rows = m.graph_rows(weapons)
        listed = {n for r in rows for n in names(r).values()}
        self.assertEqual(listed, {'blaster_s', 'blaster_m', 'blaster_l'})

    def test_a_missing_sidearm_rows_target_raises(self):
        weapons = family('blaster') + [sidearm('thumper')]
        with patched({'thumper': 'grenade_launcher'}):
            with self.assertRaises(ValueError):
                m.graph_rows(weapons)

    def test_a_missing_sidearm_rows_key_raises(self):
        with patched({'thumper': 'blaster'}):
            with self.assertRaises(ValueError):
                m.graph_rows(family('blaster'))

    def test_a_lead_family_without_graphed_weapons_raises(self):
        weapons = family('blaster') + [weapon('ghost_m', 'ghost', graphed=False)]
        with patched(lead=('ghost',)):
            with self.assertRaises(ValueError):
                m.graph_rows(weapons)

    def test_lead_families_come_first_in_their_order_then_first_appearance(self):
        weapons = family('alpha') + family('beta') + family('gamma') + family('delta')
        with patched(lead=('gamma', 'beta')):
            rows = m.graph_rows(weapons)
        self.assertEqual([names(r)['M'] for r in rows],
                         ['gamma_m', 'beta_m', 'alpha_m', 'delta_m'])

    def test_a_lone_sidearm_row_sits_at_its_sidearms_position(self):
        weapons = family('alpha') + [sidearm('pistol')] + family('beta')
        with patched():
            rows = m.graph_rows(weapons)
        self.assertEqual([sorted(names(r).values())[0] for r in rows],
                         ['alpha_l', 'pistol', 'beta_l'])


class PatternTtkTest(unittest.TestCase):
    def test_single_pellet_kills_on_shot_ceil_kill_over_shot_minus_one(self):
        w = weapon('w', impact_hp=30, shot_ticks=[0, 10])
        # ceil(100 / 30) - 1 = 3, so the fourth shot, on tick 30, kills.
        self.assertAlmostEqual(m.pattern_ttk(w, 100, TICK_S), 3 * 10 * TICK_S)

    def test_an_exact_multiple_kills_on_the_shot_that_reaches_it(self):
        w = weapon('w', impact_hp=25, shot_ticks=[0, 10])
        self.assertAlmostEqual(m.pattern_ttk(w, 100, TICK_S), 3 * 10 * TICK_S)

    def test_magazine_schedule_crosses_the_reload(self):
        # Three shots 5 ticks apart, then a reload gap: shot 3 leaves on tick 50.
        w = weapon('w', impact_hp=25, magazine=3, shot_ticks=[0, 5, 10, 50])
        self.assertAlmostEqual(m.pattern_ttk(w, 100, TICK_S), 50 * TICK_S)
        # The schedule repeats: shot 5 leaves on tick 60.
        self.assertAlmostEqual(m.pattern_ttk(w, 150, TICK_S), 60 * TICK_S)

    def test_every_pellet_counts(self):
        single = weapon('w', impact_hp=10, pellets=1, shot_ticks=[0, 10])
        multi = weapon('w', impact_hp=10, pellets=4, shot_ticks=[0, 10])
        self.assertAlmostEqual(m.pattern_ttk(multi, 100, TICK_S), 2 * 10 * TICK_S)
        self.assertLess(m.pattern_ttk(multi, 100, TICK_S), m.pattern_ttk(single, 100, TICK_S))

    def test_blast_lands_blast_delay_ticks_after_its_shot(self):
        w = weapon('w', impact_hp=1, blast_hp=99, blast_delay_ticks=7, shot_ticks=[0, 100])
        self.assertAlmostEqual(m.pattern_ttk(w, 100, TICK_S), 7 * TICK_S)

    def test_later_impacts_landing_before_an_earlier_blast_count(self):
        # Impacts on 0, 10, 20 and the first blast on 25 reach 160 on tick 25, before
        # the second shot's blast on 35.
        w = weapon('w', impact_hp=40, blast_hp=40, blast_delay_ticks=25, shot_ticks=[0, 10])
        self.assertAlmostEqual(m.pattern_ttk(w, 160, TICK_S), 25 * TICK_S)

    def test_zero_damage_never_kills(self):
        w = weapon('w', impact_hp=0, blast_hp=0)
        self.assertIsNone(m.pattern_ttk(w, 100, TICK_S))

    def test_a_schedule_of_one_entry_has_no_time(self):
        w = weapon('w', impact_hp=10, shot_ticks=[0])
        self.assertIsNone(m.pattern_ttk(w, 100, TICK_S))


class CheckGraphDataTest(unittest.TestCase):
    def consistent(self):
        # impact 30 every 10 ticks: kills 100/200/300 hp on ticks 30, 60, 90.
        return weapon('steady_m', 'steady', impact_hp=30, shot_ticks=[0, 10],
                      ttk_s=[0.3, 0.6, 0.9])

    def test_consistent_data_passes(self):
        with patched():
            self.assertIsNone(m.check_graph_data(stats([self.consistent()])))

    def test_within_half_a_tick_passes(self):
        w = self.consistent()
        w['ttk_s'] = [0.3 + 0.4 * TICK_S, 0.6, 0.9]
        with patched():
            self.assertIsNone(m.check_graph_data(stats([w])))

    def test_two_ticks_off_raises_naming_the_weapon(self):
        w = self.consistent()
        w['ttk_s'] = [0.3, 0.6 + 2 * TICK_S, 0.9]
        with patched():
            with self.assertRaisesRegex(ValueError, 'steady_m'):
                m.check_graph_data(stats([w]))

    def test_negative_entry_matches_only_no_time(self):
        dud = weapon('dud_m', 'dud', impact_hp=0, ttk_s=[-1, -1, -1])
        with patched():
            self.assertIsNone(m.check_graph_data(stats([dud])))
        w = self.consistent()
        w['ttk_s'] = [-1, 0.6, 0.9]
        with patched():
            with self.assertRaises(ValueError):
                m.check_graph_data(stats([w]))

    def test_non_graphed_weapons_are_not_checked(self):
        off = weapon('off_m', 'off', graphed=False, ttk_s=[5.0, 5.0, 5.0])
        with patched():
            self.assertIsNone(m.check_graph_data(stats([self.consistent(), off])))


class GraphJsonTest(unittest.TestCase):
    def test_parses_and_holds_only_graphed_weapons(self):
        weapons = family('blaster') + [weapon('hidden_m', 'hidden', graphed=False),
                                        weapon('flag_m', 'flag')]
        with patched():
            data = json.loads(m.graph_json(stats(weapons)))
        self.assertEqual({w['name'] for w in data['weapons']},
                         {'blaster_s', 'blaster_m', 'blaster_l'})
        self.assertEqual([s['name'] for s in data['suits']], ['light', 'medium', 'heavy'])

    def test_carries_each_weapons_column(self):
        weapons = family('blaster') + [sidearm('pistol')]
        with patched():
            data = json.loads(m.graph_json(stats(weapons)))
        self.assertEqual({w['name']: w['column'] for w in data['weapons']},
                         {'blaster_s': 'S', 'blaster_m': 'M', 'blaster_l': 'L', 'pistol': 'SA'})

    def test_a_script_end_tag_in_a_name_cannot_close_the_script(self):
        evil = weapon('evil_m', 'evil', display_name='Evil</script><b>')
        with patched():
            text = m.graph_json(stats([evil]))
        self.assertNotIn('</', text)
        self.assertEqual(json.loads(text)['weapons'][0]['display_name'], 'Evil</script><b>')


class WeaponTableTest(unittest.TestCase):
    def table(self, weapons, sidearm_rows=None, lead=()):
        with patched(sidearm_rows, lead):
            return parse_table(m.weapon_table(weapons, suits()))

    def row_named(self, table, name):
        found = [r for r in table.rows if r and r[0] == name]
        self.assertEqual(len(found), 1, name)
        return found[0]

    def test_header_has_the_twelve_columns_in_order(self):
        table = self.table(family('blaster'))
        self.assertEqual(table.header, ['Name', 'Cat', 'DpS', 'TTK L', 'TTK M', 'TTK H', 'V',
                                        'R', 'RoF', 'DpP', 'FpP', 'Notes'])

    def test_ttk_columns_follow_the_suits_given(self):
        two = [{'name': 'x', 'display_name': 'Xeno', 'kill_hp': 1},
               {'name': 'y', 'display_name': 'Yak', 'kill_hp': 2}]
        with patched():
            table = parse_table(m.weapon_table(family('blaster'), two))
        self.assertEqual([h for h in table.header if h.startswith('TTK')], ['TTK X', 'TTK Y'])

    def test_grenades_and_mines_merge_into_one_row_per_payload(self):
        payloads = ('explosive', 'impulse', 'shock', 'rubber')
        throwables = []
        for p in payloads:
            throwables.append(weapon(f'grenade_{p}', f'grenade_{p}', 'arm', projectile='grenade',
                                     payload=p, payload_display=p.title()))
            throwables.append(weapon(f'mine_{p}', f'mine_{p}', 'arm', projectile='mine',
                                     behavior='mine', behavior_display='Mine', payload=p,
                                     payload_display=p.title()))
        table = self.table(family('blaster') + throwables)
        payload_rows = [r for r in table.rows if r and r[0].endswith(' payload')]
        self.assertEqual(sorted(r[0] for r in payload_rows),
                         sorted(f'{p.title()} payload' for p in payloads))
        self.assertEqual(len(table.rows), 3 + len(payloads))
        self.assertIn('shock', self.row_named(table, 'Shock payload')[-1])
        self.assertNotIn('shock', self.row_named(table, 'Rubber payload')[-1])

    def test_notes_name_pellets_and_shock_but_not_impact(self):
        weapons = [weapon('plain_m', 'plain', behavior='impact', behavior_display='Impact'),
                   weapon('spray_m', 'spray', pellets=6),
                   weapon('zap_m', 'zap', payload='shock', payload_display='Shock')]
        table = self.table(weapons)
        names_col = {r[0]: r[-1] for r in table.rows}
        self.assertEqual(names_col['Plain M'], '')
        self.assertIn('pellets', names_col['Spray M'])
        self.assertIn('shock', names_col['Zap M'])

    def test_rows_follow_the_matrix_then_the_remaining_groups(self):
        weapons = ([weapon('knife', 'knife', 'melee', projectile='none', behavior='none')]
                   + [weapon('rail', 'rail', 'arm', projectile='slug')]
                   + family('alpha') + [sidearm('lone')]
                   + [weapon('quiet_m', 'quiet', graphed=False)]
                   + family('beta') + [sidearm('thumper')])
        table = self.table(weapons, {'thumper': 'beta'}, ('beta',))
        order = [r[0] for r in table.rows]
        self.assertEqual(order, ['Thumper', 'Beta S', 'Beta M', 'Beta L',
                                 'Alpha S', 'Alpha M', 'Alpha L', 'Lone',
                                 'Quiet M', 'Knife', 'Rail'])

    def test_raises_as_graph_rows_does(self):
        with self.assertRaises(ValueError):
            self.table(family('blaster'), {'thumper': 'grenade_launcher'})


if __name__ == '__main__':
    unittest.main()
