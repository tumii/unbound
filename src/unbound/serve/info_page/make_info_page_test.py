# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

"""Tests for make_info_page.py's weapon viewer, weapon table and story tab, written from its
docstrings.

Fixtures are hand-built minimal weapon dicts; SIDEARM_ROWS and LEAD_FAMILIES are patched to
fixture families wherever a test is not about them, so no test depends on the game's catalogue.
"""

import base64
import contextlib
import html.parser
import io
import json
import os
import pathlib
import re
import sys
import tempfile
import unittest
from unittest import mock

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import make_info_page as m  # noqa: E402

TICK_S = 0.01

SIZES = {'S': 'small', 'M': 'medium', 'L': 'large'}


def weapon(name, family=None, category='medium', **fields):
    """A weapon row with every stats field present and neutral; only sidearm and sized rows are
    graphed, since graph_rows has a column for nothing else."""
    row = {
        'name': name, 'display_name': name.replace('_', ' ').title(),
        'family': family or name, 'category': category,
        'projectile': 'bullet', 'projectile_display': 'Bullet',
        'behavior': 'impact', 'behavior_display': 'Impact',
        'payload': 'none', 'payload_display': 'None',
        'automatic': False, 'pellets': 1, 'cooldown_s': 0.1, 'speed_kmh': 1000,
        'lifetime_s': 1, 'hit_impulse': 10, 'magazine': 0, 'reload_s': 0, 'spinup_s': 0,
        'blast_radius_m': 0, 'blast_hp': 0, 'blast_push': 0, 'impact_hp': 10,
        'blast_delay_s': 0, 'shot_hp': 10, 'dps': 100, 'splash_dps': 0,
        'color': '#808080', 'graphed': True,
        'shot_ticks': [0, 10], 'blast_delay_ticks': 0, 'impact_delay_ticks': 0,
        'arm_delay_s': 0, 'pouch_shots': [], 'pouch_refill_s': 0,
        'fuse_after_impact_s': 0, 'bounce_window_s': 0, 'hard_fuse_s': 0,
        'to_kill': [10, 20, 30], 'ttk_s': [0.9, 1.9, 2.9],
    }
    row['graphed'] = category in ('sidearm', 'small', 'medium', 'large')
    row.update(fields)
    return row


def family(name, columns='SML'):
    return [weapon(f'{name}_{c.lower()}', name, SIZES[c]) for c in columns]


def sidearm(name, fam=None, **fields):
    return weapon(name, fam or name, 'sidearm', **fields)


def suits():
    return [{'name': n.lower(), 'display_name': n, 'kill_hp': hp, 'armor': hp,
             'armor_damage_reduction': 0}
            for n, hp in (('Light', 100), ('Medium', 200), ('Heavy', 300))]


def stats(weapons):
    return {'global': {'tick_s': TICK_S, 'full_falloff_fraction': 0.5, 'shield': 0},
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


def ttk(w, armor):
    """pattern_ttk against no shield and `armor` with no reduction."""
    return m.pattern_ttk(w, {'armor': armor, 'armor_damage_reduction': 0}, 0, TICK_S)


class PatternTtkTest(unittest.TestCase):
    def test_single_pellet_kills_on_shot_ceil_kill_over_shot_minus_one(self):
        """ceil(100 / 30) - 1 = 3, so the fourth shot, on tick 30, kills."""
        w = weapon('w', impact_hp=30, shot_ticks=[0, 10])
        self.assertAlmostEqual(ttk(w, 100), 3 * 10 * TICK_S)

    def test_an_exact_multiple_kills_on_the_shot_that_reaches_it(self):
        w = weapon('w', impact_hp=25, shot_ticks=[0, 10])
        self.assertAlmostEqual(ttk(w, 100), 3 * 10 * TICK_S)

    def test_magazine_schedule_crosses_the_reload(self):
        """Three shots 5 ticks apart, then a reload gap: shot 3 leaves on tick 50, and as the
        schedule repeats, shot 5 leaves on tick 60."""
        w = weapon('w', impact_hp=25, magazine=3, shot_ticks=[0, 5, 10, 50])
        self.assertAlmostEqual(ttk(w, 100), 50 * TICK_S)
        self.assertAlmostEqual(ttk(w, 150), 60 * TICK_S)

    def test_every_pellet_counts(self):
        single = weapon('w', impact_hp=10, pellets=1, shot_ticks=[0, 10])
        multi = weapon('w', impact_hp=10, pellets=4, shot_ticks=[0, 10])
        self.assertAlmostEqual(ttk(multi, 100), 2 * 10 * TICK_S)
        self.assertLess(ttk(multi, 100), ttk(single, 100))

    def test_blast_lands_blast_delay_ticks_after_its_shot(self):
        w = weapon('w', impact_hp=1, blast_hp=99, blast_delay_ticks=7, shot_ticks=[0, 100])
        self.assertAlmostEqual(ttk(w, 100), 7 * TICK_S)

    def test_later_impacts_landing_before_an_earlier_blast_count(self):
        """Impacts on 0, 10, 20 and the first blast on 25 reach 160 on tick 25, before the
        second shot's blast on 35."""
        w = weapon('w', impact_hp=40, blast_hp=40, blast_delay_ticks=25, shot_ticks=[0, 10])
        self.assertAlmostEqual(ttk(w, 160), 25 * TICK_S)

    def test_an_impact_does_not_count_before_its_delay(self):
        w = weapon('w', impact_hp=100, impact_delay_ticks=7, shot_ticks=[0, 100])
        self.assertAlmostEqual(ttk(w, 100), 7 * TICK_S)

    def test_the_impact_delay_moves_every_shot(self):
        """The second shot of 50 leaves on tick 10 and lands on tick 17."""
        w = weapon('w', impact_hp=50, impact_delay_ticks=7, shot_ticks=[0, 10])
        self.assertAlmostEqual(ttk(w, 100), 17 * TICK_S)

    def test_a_blast_lands_its_delay_after_the_delayed_impact(self):
        w = weapon('w', impact_hp=1, blast_hp=99, impact_delay_ticks=5, blast_delay_ticks=3,
                   shot_ticks=[0, 100])
        self.assertAlmostEqual(ttk(w, 100), 8 * TICK_S)

    def test_impact_and_blast_share_the_delayed_tick_without_a_blast_delay(self):
        w = weapon('w', impact_hp=50, blast_hp=50, impact_delay_ticks=5, shot_ticks=[0, 100])
        self.assertAlmostEqual(ttk(w, 100), 5 * TICK_S)

    def test_the_first_shots_offset_counts(self):
        w = weapon('w', impact_hp=25, shot_ticks=[8, 18])
        self.assertAlmostEqual(ttk(w, 100), (8 + 3 * 10) * TICK_S)

    def test_zero_damage_never_kills(self):
        w = weapon('w', impact_hp=0, blast_hp=0)
        self.assertIsNone(ttk(w, 100))

    def test_a_schedule_of_one_entry_has_no_time(self):
        w = weapon('w', impact_hp=10, shot_ticks=[0])
        self.assertIsNone(ttk(w, 100))


class PatternTtkReductionTest(unittest.TestCase):
    def ttk(self, w, shield, armor, reduction):
        suit = {'armor': armor, 'armor_damage_reduction': reduction}
        return m.pattern_ttk(w, suit, shield, TICK_S)

    def test_without_a_reduction_the_shield_and_armor_add_up(self):
        w = weapon('w', impact_hp=30, shot_ticks=[0, 10])
        self.assertAlmostEqual(self.ttk(w, 50, 50, 0), 3 * 10 * TICK_S)

    def test_a_hit_exactly_equal_to_the_shield_pays_no_reduction(self):
        """Shot 0 only empties the shield of 50; shot 1 then demands 40 of the 40 armor. Were the
        reduction taken off the first hit, 10 shield would survive and shot 1 would not kill."""
        w = weapon('w', impact_hp=50, shot_ticks=[0, 10])
        self.assertAlmostEqual(self.ttk(w, 50, 40, 10), 10 * TICK_S)

    def test_a_hit_straddling_the_shield_pays_the_reduction_on_its_overflow(self):
        w = weapon('w', impact_hp=80, shot_ticks=[0, 10])
        self.assertAlmostEqual(self.ttk(w, 50, 20, 10), 0.0)
        self.assertAlmostEqual(self.ttk(w, 50, 21, 10), 10 * TICK_S)

    def test_a_many_pellet_weapon_pays_once_per_pellet(self):
        """Four pellets of 10 less 5 are 20 per shot, not 40 less 5, so 30 armor takes two."""
        w = weapon('w', impact_hp=10, pellets=4, shot_ticks=[0, 10])
        self.assertAlmostEqual(self.ttk(w, 0, 30, 5), 10 * TICK_S)

    def test_impact_and_blast_each_pay_the_reduction(self):
        w = weapon('w', impact_hp=20, blast_hp=20, blast_delay_ticks=5, shot_ticks=[0, 100])
        self.assertAlmostEqual(self.ttk(w, 0, 30, 5), 5 * TICK_S)

    def test_impacts_reach_the_shield_before_blasts_on_one_shots_tick(self):
        """The impact is all absorbed, so the blast overflows 30 less 5: 25, the whole armor."""
        w = weapon('w', impact_hp=10, blast_hp=30, blast_delay_ticks=0, shot_ticks=[0, 100])
        self.assertAlmostEqual(self.ttk(w, 10, 25, 5), 0.0)

    def test_a_later_shots_impact_comes_before_an_earlier_shots_blast_on_a_shared_tick(self):
        """Tick 10 holds shot 1's impact and shot 0's blast. Impact first leaves the blast 10 of
        the shield and an overflow of 20 less 5, the whole armor of 15."""
        w = weapon('w', impact_hp=10, blast_hp=30, blast_delay_ticks=10, shot_ticks=[0, 10])
        self.assertAlmostEqual(self.ttk(w, 30, 15, 5), 10 * TICK_S)

    def test_no_instance_above_the_reduction_never_kills(self):
        w = weapon('w', impact_hp=5, blast_hp=4, blast_delay_ticks=2, pellets=3)
        self.assertIsNone(self.ttk(w, 0, 100, 5))
        self.assertIsNone(self.ttk(w, 50, 100, 5))

    def test_one_instance_above_the_reduction_is_enough(self):
        w = weapon('w', impact_hp=1, blast_hp=6, blast_delay_ticks=0, shot_ticks=[0, 10])
        self.assertAlmostEqual(self.ttk(w, 0, 3, 5), 2 * 10 * TICK_S)

    def test_a_schedule_of_one_entry_has_no_time_with_a_reduction_too(self):
        w = weapon('w', impact_hp=50, shot_ticks=[0])
        self.assertIsNone(self.ttk(w, 0, 100, 5))

    def test_the_walk_runs_past_the_reload_when_trailing_blasts_cannot_demand_armor(self):
        """60 impacts and the first 30 blasts empty the shield of 960 exactly on tick 59; the
        other blasts sit at the reduction and demand nothing, so each impact of the next magazine,
        from tick 1000, takes 1 of the 13 armor, the 13th on tick 1012."""
        w = weapon('w', impact_hp=11, blast_hp=10, blast_delay_ticks=30,
                   shot_ticks=list(range(60)) + [1000])
        self.assertAlmostEqual(self.ttk(w, 960, 13, 10), 1012 * TICK_S)

    def test_a_schedule_that_does_not_advance_has_no_time(self):
        w = weapon('w', impact_hp=50, shot_ticks=[5, 5])
        self.assertIsNone(self.ttk(w, 0, 100, 5))


class ShotTickTest(unittest.TestCase):
    def test_repeats_the_schedule_by_its_period(self):
        schedule = [2, 7, 12, 40]
        self.assertEqual([m.shot_tick(schedule, k) for k in range(7)],
                         [2, 7, 12, 40, 45, 50, 78])


class CheckGraphDataTest(unittest.TestCase):
    def consistent(self):
        """Impact 30 every 10 ticks: kills 100/200/300 hp on ticks 30, 60, 90."""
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
            with self.assertRaisesRegex(ValueError, 'steady_m') as caught:
                m.check_graph_data(stats([w]))
        self.assertIn('medium', str(caught.exception))

    def test_negative_entry_matches_only_no_time(self):
        dud = weapon('dud_m', 'dud', impact_hp=0, ttk_s=[-1, -1, -1])
        with patched():
            self.assertIsNone(m.check_graph_data(stats([dud])))
        w = self.consistent()
        w['ttk_s'] = [-1, 0.6, 0.9]
        with patched():
            with self.assertRaises(ValueError):
                m.check_graph_data(stats([w]))

    def test_a_time_ignoring_the_impact_delay_raises(self):
        w = weapon('late_m', 'late', impact_hp=100, impact_delay_ticks=50, shot_ticks=[0, 100],
                   ttk_s=[0.5, 1.5, 2.5])
        with patched():
            self.assertIsNone(m.check_graph_data(stats([w])))
        w['ttk_s'] = [0.0, 1.0, 2.0]
        with patched():
            with self.assertRaisesRegex(ValueError, 'late_m'):
                m.check_graph_data(stats([w]))

    def test_non_graphed_weapons_are_not_checked(self):
        off = weapon('off_m', 'off', graphed=False, ttk_s=[5.0, 5.0, 5.0])
        with patched():
            self.assertIsNone(m.check_graph_data(stats([self.consistent(), off])))

    def test_the_check_uses_the_global_shield_and_each_suits_armor_and_reduction(self):
        """Impact 30 every 10 ticks on a shield of 30: the first shot is absorbed and each later
        one demands 20, so the three suits die on ticks 20, 30 and 40."""
        w = weapon('steady_m', 'steady', impact_hp=30, shot_ticks=[0, 10],
                   ttk_s=[0.2, 0.3, 0.4])
        data = stats([w])
        data['global']['shield'] = 30
        data['suits'] = [{'name': n, 'display_name': n, 'kill_hp': 1000, 'armor': armor,
                          'armor_damage_reduction': 10}
                         for n, armor in (('light', 40), ('medium', 60), ('heavy', 80))]
        with patched():
            self.assertIsNone(m.check_graph_data(data))


class GeneratorFailureTest(unittest.TestCase):
    def test_a_schedule_off_the_table_exits_1_naming_weapon_and_suit(self):
        w = weapon('steady_m', 'steady', impact_hp=30, shot_ticks=[0, 10],
                   ttk_s=[0.3, 0.6 + 2 * TICK_S, 0.9])
        with tempfile.TemporaryDirectory() as tmp:
            root = pathlib.Path(tmp)
            (root / 'page.html').write_text('')
            (root / 'timeline.json').write_text('[]')
            (root / 'logo.hpp').write_text('k_logo_word_svg = R"SVG(b)SVG"\n'
                                           'k_logo_mark_svg = R"SVG(c)SVG"\n')
            (root / 'stats.json').write_text(json.dumps(stats([w])))
            argv = ['--template', str(root / 'page.html'),
                    '--timeline', str(root / 'timeline.json'),
                    '--logo-hpp', str(root / 'logo.hpp'),
                    '--stats', str(root / 'stats.json'),
                    '--design', str(root / 'no-sheet.txt'),
                    '--background', str(root / 'no-doc.md')]
            errors = io.StringIO()
            with patched(), contextlib.redirect_stderr(errors):
                code = m.main(argv)
        self.assertEqual(code, 1)
        self.assertIn('steady_m', errors.getvalue())
        self.assertIn('medium', errors.getvalue())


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

    def test_holds_exactly_the_documented_keys_and_values(self):
        w = weapon('blaster_m', 'blaster', color='#123456', shot_ticks=[0, 5, 30], pellets=3,
                   impact_hp=7, blast_hp=9, blast_delay_ticks=4, blast_radius_m=2.5)
        with patched():
            data = json.loads(m.graph_json(stats([w])))
        self.assertEqual(set(data),
                         {'tick_s', 'full_falloff_fraction', 'shield', 'suits', 'weapons'})
        self.assertEqual(data['tick_s'], TICK_S)
        self.assertEqual(data['full_falloff_fraction'], 0.5)
        self.assertEqual(data['shield'], 0)
        self.assertEqual(data['suits'], suits())
        self.assertEqual(data['weapons'], [{
            'name': 'blaster_m', 'display_name': 'Blaster M', 'column': 'M', 'color': '#123456',
            'shot_ticks': [0, 5, 30], 'pellets': 3, 'impact_hp': 7, 'blast_hp': 9,
            'impact_delay_ticks': 0, 'blast_delay_ticks': 4, 'blast_radius_m': 2.5, 'marked': False}])

    def test_carries_the_impact_delay(self):
        with patched():
            data = json.loads(m.graph_json(stats([weapon('m_m', 'm', impact_delay_ticks=50)])))
        self.assertEqual(data['weapons'][0]['impact_delay_ticks'], 50)

    def test_carries_the_shield_and_each_suits_armor_and_reduction(self):
        data = stats(family('blaster'))
        data['global']['shield'] = 500
        data['suits'] = [{'name': n, 'display_name': n, 'kill_hp': armor + 500, 'armor': armor,
                          'armor_damage_reduction': reduction}
                         for n, armor, reduction in (('a', 100, 1), ('b', 200, 2))]
        with patched():
            out = json.loads(m.graph_json(data))
        self.assertEqual(out['shield'], 500)
        self.assertEqual(out['suits'], data['suits'])

    def test_a_script_end_tag_in_a_name_cannot_close_the_script(self):
        evil = weapon('evil_m', 'evil', display_name='Evil</script><b>')
        with patched():
            text = m.graph_json(stats([evil]))
        self.assertNotIn('</', text)
        self.assertEqual(json.loads(text)['weapons'][0]['display_name'], 'Evil</script><b>')


class MatrixParser(html.parser.HTMLParser):
    """Collects the checkboxes, the column head labels and the row head titles of the matrix."""

    def __init__(self):
        super().__init__()
        self.boxes, self.columns, self.row_heads = [], [], []
        self._button = None

    def handle_starttag(self, tag, attrs):
        attrs = dict(attrs)
        if tag == 'input':
            self.boxes.append(attrs)
        elif tag == 'button':
            self._button = self.columns if 'data-col' in attrs else self.row_heads

    def handle_data(self, data):
        if self._button is not None:
            self._button.append(data)
            self._button = None


class RenderGraphMatrixTest(unittest.TestCase):
    def matrix(self):
        weapons = family('grenade_launcher') + [sidearm('thumper'), sidearm('lone')]
        with patched({'thumper': 'grenade_launcher'}):
            markup = m.render_graph_matrix(weapons)
        parser = MatrixParser()
        parser.feed(markup)
        return parser

    def test_heads_are_the_four_columns_and_one_title_per_row(self):
        matrix = self.matrix()
        self.assertEqual(matrix.columns, ['SA', 'S', 'M', 'L'])
        self.assertEqual(len(matrix.row_heads), 2)
        self.assertEqual(matrix.row_heads[1], 'Lone')

    def test_every_weapon_has_a_checkbox_titled_with_its_full_name(self):
        boxes = {b['data-weapon']: b for b in self.matrix().boxes}
        self.assertEqual(set(boxes), {'thumper', 'lone', 'grenade_launcher_s',
                                      'grenade_launcher_m', 'grenade_launcher_l'})
        for name, box in boxes.items():
            full = name.replace('_', ' ').title()
            self.assertEqual(box['title'], full)
            self.assertEqual(box['aria-label'], full)

    def test_only_the_m_column_starts_checked(self):
        checked = [b['data-weapon'] for b in self.matrix().boxes if 'checked' in b]
        self.assertEqual(checked, ['grenade_launcher_m'])


class FamilyTitleTest(unittest.TestCase):
    def test_several_rows_lose_the_first_rows_size_suffix(self):
        for suffix in ('S', 'M', 'L'):
            rows = [weapon('a', display_name=f'Disc Launcher {suffix}'),
                    weapon('b', display_name='Other L')]
            self.assertEqual(m.family_title(rows), 'Disc Launcher')

    def test_a_single_row_keeps_its_name(self):
        self.assertEqual(m.family_title([weapon('a', display_name='Disc Launcher M')]),
                         'Disc Launcher M')

    def test_a_name_without_a_size_suffix_is_unchanged(self):
        rows = [weapon('a', display_name='Sam'), weapon('b', display_name='Bob')]
        self.assertEqual(m.family_title(rows), 'Sam')


class CardSlugTest(unittest.TestCase):
    def crossbow(self):
        return sidearm('impaler_xs', 'impaler')

    def test_a_sidearm_with_a_sized_family_has_its_own_slug(self):
        self.assertNotEqual(m.card_slug(self.crossbow()), m.card_slug(family('impaler')[0]))

    def test_a_row_links_to_its_own_card(self):
        for row in (self.crossbow(), family('impaler')[0]):
            self.assertIn(f'id="equipment-weapon-{m.card_slug(row)}"', m.weapon_card([row]))
            self.assertIn(f'href="#equipment/weapon-{m.card_slug(row)}"', m.weapon_row(row, 3))

    def test_a_sidearm_of_a_sized_family_joins_that_row_by_family(self):
        with patched():
            rows = m.graph_rows(family('impaler') + [self.crossbow()])
        self.assertEqual(len(rows), 1)
        self.assertEqual(names(rows[0])['SA'], 'impaler_xs')

    def test_the_rendered_groups_hold_no_duplicate_id(self):
        weapons = (family('impaler') + family('imploder') + [self.crossbow()]
                   + [sidearm('imploder_xs', 'imploder'), sidearm('pistol')])
        rendered = ''.join(m.render_weapon_group(weapons, g) for g in ('sidearm', 'sized'))
        ids = re.findall(r'\bid="([^"]+)"', rendered)
        self.assertIn(f'equipment-weapon-{m.slug("impaler")}', ids)
        self.assertEqual(len(ids), len(set(ids)))


class ImploderNamesTest(unittest.TestCase):
    """The renamed display names as the game prints them, through the page's title and card."""

    def imploders(self):
        return [weapon(f'imploder_{c.lower()}', 'imploder', SIZES[c], display_name=f'Imploder {c}')
                for c in 'SML']

    def test_the_imploder_familys_graph_row_is_titled_imploder(self):
        self.assertEqual(m.family_title(self.imploders()), 'Imploder')

    def test_the_impaler_xs_sidearm_card_reads_its_display_name(self):
        card = m.weapon_card([sidearm('impaler_xs', 'impaler', display_name='Impaler XS')])
        self.assertIn('Impaler XS', card)


class WeaponCardTest(unittest.TestCase):
    def test_a_card_has_its_title_and_no_table(self):
        card = m.weapon_card(family('blaster'))
        self.assertIn('Blaster', card)
        self.assertNotIn('<table', card)


class WeaponTableTest(unittest.TestCase):
    def table(self, weapons, sidearm_rows=None, lead=()):
        with patched(sidearm_rows, lead):
            return parse_table(m.weapon_table(weapons, suits()))

    def row_named(self, table, name):
        found = [r for r in table.rows if r and r[0] == name]
        self.assertEqual(len(found), 1, name)
        return found[0]

    def test_header_has_the_thirteen_columns_in_order(self):
        table = self.table(family('blaster'))
        self.assertEqual(table.header, ['Name', 'Cat', 'DpS', 'Splash', 'TTK L', 'TTK M', 'TTK H',
                                        'V', 'R', 'RoF', 'DpP', 'FpP', 'Notes'])

    def test_splash_directly_follows_dps_and_shows_the_rounded_splash_dps(self):
        table = self.table([weapon('disc_m', 'disc', dps=149.6, splash_dps=99.6)])
        row = dict(zip(table.header, self.row_named(table, 'Disc M')))
        self.assertEqual((row['DpS'], row['Splash']), ('150', '100'))
        self.assertEqual(table.header.index('Splash'), table.header.index('DpS') + 1)

    def test_a_row_without_a_blast_has_a_dash_splash_cell(self):
        table = self.table([weapon('gun_m', 'gun', dps=100, splash_dps=0)])
        row = dict(zip(table.header, self.row_named(table, 'Gun M')))
        self.assertEqual((row['DpS'], row['Splash']), ('100', '–'))

    def test_a_row_without_dps_has_both_cells_dashed(self):
        table = self.table([weapon('rail', 'rail', 'arm', dps=0, splash_dps=0)])
        row = dict(zip(table.header, self.row_named(table, 'Rail')))
        self.assertEqual((row['DpS'], row['Splash']), ('–', '–'))

    def test_a_payload_row_is_as_wide_as_the_header_with_both_dps_cells_dashed(self):
        rows = [weapon('grenade_a', 'grenade_a', 'arm', projectile='grenade', payload='boom',
                       payload_display='Boom', blast_hp=50)]
        table = self.table(family('blaster') + rows)
        self.assertEqual([len(r) for r in table.rows], [len(table.header)] * len(table.rows))
        row = dict(zip(table.header, self.row_named(table, 'Boom payload')))
        self.assertEqual((row['DpS'], row['Splash']), ('–', '–'))

    def test_ttk_columns_follow_the_suits_given(self):
        two = [{'name': 'x', 'display_name': 'Xeno', 'kill_hp': 1, 'armor': 1,
                'armor_damage_reduction': 0},
               {'name': 'y', 'display_name': 'Yak', 'kill_hp': 2, 'armor': 2,
                'armor_damage_reduction': 0}]
        with patched():
            table = parse_table(m.weapon_table(family('blaster'), two))
        self.assertEqual([h for h in table.header if h.startswith('TTK')], ['TTK X', 'TTK Y'])
        self.assertEqual([len(row) for row in table.rows], [len(table.header)] * 3)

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

    def test_deployable_and_flag_rows_are_not_shown(self):
        weapons = family('blaster') + [
            weapon('wall', 'wall', 'arm', payload='protector', payload_display='Protector'),
            weapon('flag_m', 'flag')]
        table = self.table(weapons)
        self.assertEqual([r[0] for r in table.rows], ['Blaster S', 'Blaster M', 'Blaster L'])

    def test_a_zero_value_reads_a_dash_and_notes_stay_empty(self):
        table = self.table([weapon('bare_m', 'bare', dps=0, speed_kmh=0, blast_radius_m=0,
                                   cooldown_s=0, impact_hp=0, blast_hp=0, hit_impulse=0,
                                   blast_push=0, shot_ticks=[], graphed=False,
                                   to_kill=[0, 0, 0], ttk_s=[-1, -1, -1])])
        row = dict(zip(table.header, self.row_named(table, 'Bare M')))
        notes = row.pop('Notes')
        del row['Name'], row['Cat']
        self.assertEqual(notes, '')
        self.assertEqual(set(row.values()), {'–'})

    def test_chassis_that_disagree_show_a_range_and_a_dash_v(self):
        rows = [weapon('grenade_a', 'grenade_a', 'arm', projectile='grenade', payload='boom',
                       payload_display='Boom', blast_hp=50, blast_push=7),
                weapon('mine_a', 'mine_a', 'arm', projectile='mine', behavior='mine',
                       behavior_display='Mine', payload='boom', payload_display='Boom',
                       blast_hp=80, blast_push=7)]
        table = self.table(rows)
        row = dict(zip(table.header, self.row_named(table, 'Boom payload')))
        self.assertEqual(row['Cat'], 'Arm')
        self.assertEqual(row['V'], '–')
        self.assertEqual(row['DpP'], '50–80')
        self.assertIn('7', row['FpP'])
        self.assertNotIn('–', row['FpP'])
        self.assertIn('grenade: Impact', row['Notes'])
        self.assertIn('mine: Mine', row['Notes'])

    def test_notes_keep_their_documented_order(self):
        notes = m.weapon_notes(weapon(
            'all_m', 'all', 'arm', payload='shock', pellets=2, automatic=True, spinup_s=0.5,
            magazine=6, reload_s=2, arm_delay_s=0.5, behavior='sticky', fuse_after_impact_s=1.5))
        order = ['shock', '2 pellets', 'automatic', 'spin-up', 'magazine', 'arms after', 'sticky',
                 'only arm slot']
        at = [notes.find(word) for word in order]
        self.assertNotIn(-1, at, notes)
        self.assertEqual(at, sorted(at), notes)
        self.assertIn('blast after', notes)

    def test_bouncy_and_melee_have_their_notes(self):
        self.assertIn('bouncy', m.weapon_notes(weapon('b_m', 'b', behavior='bouncy')))
        self.assertIn('ignores shield', m.weapon_notes(weapon('k', 'k', 'melee')))

    def test_a_sticky_row_without_a_fuse_time_is_just_sticky(self):
        self.assertEqual(m.weapon_notes(weapon('s_m', 's', behavior='sticky')), 'sticky')

    def test_a_time_and_a_shot_count_read_both(self):
        table = self.table([weapon('gun_m', 'gun', to_kill=[2, 3, 4], ttk_s=[0.67, 1.5, 2.25])])
        row = dict(zip(table.header, self.row_named(table, 'Gun M')))
        self.assertEqual(row['TTK L'].replace('\N{NO-BREAK SPACE}', ' '), '0.67 s (2)')

    def test_a_shot_count_without_a_time_reads_the_count_alone(self):
        table = self.table([weapon('rail', 'rail', 'arm', to_kill=[2, 3, 4], ttk_s=[-1, -1, -1])])
        row = dict(zip(table.header, self.row_named(table, 'Rail')))
        self.assertEqual((row['TTK L'], row['TTK M'], row['TTK H']), ('(2)', '(3)', '(4)'))

    def test_no_count_and_no_time_reads_a_dash(self):
        table = self.table([weapon('toy_m', 'toy', to_kill=[0, 0, 0], ttk_s=[-1, -1, -1])])
        row = dict(zip(table.header, self.row_named(table, 'Toy M')))
        self.assertEqual((row['TTK L'], row['TTK M'], row['TTK H']), ('–', '–', '–'))

    def test_weapon_row_dashes_every_valueless_cell_but_notes(self):
        bare = weapon('bare_m', 'bare', dps=0, speed_kmh=0, cooldown_s=0, impact_hp=0, blast_hp=0,
                      hit_impulse=0, to_kill=[0, 0, 0], ttk_s=[-1, -1, -1])
        with patched():
            table = parse_table('<table><tbody>' + m.weapon_row(bare, 3) + '</tbody></table>')
        cells = table.rows[0]
        self.assertEqual(cells[2:-1], ['–'] * (len(cells) - 3))
        self.assertEqual(cells[-1], '')

    def test_a_row_with_a_pouch_says_so_last_with_its_numbers_from_the_row(self):
        notes = m.weapon_notes(weapon('slug', 'slug', 'arm', pouch_shots=[2, 7, 9],
                                      pouch_refill_s=12))
        self.assertTrue(notes.endswith('pouch 2/7/9 shots, 12&nbsp;s refill per shot, '
                                       'no DpS or time: the pouch decides'), notes)

    def test_a_row_without_a_pouch_has_no_pouch_note(self):
        self.assertNotIn('pouch', m.weapon_notes(weapon('slug', 'slug', 'arm')))

    def test_the_named_rows_give_their_fixed_reason_last(self):
        for name, reason in (('boom_blaster', 'push damage per part, falls with distance flown'),
                             ('shock_baton', 'damage follows target energy'),
                             ('speed_lance', 'damage grows with closing speed'),
                             ('grapple', 'no damage or push, a movement rope')):
            self.assertEqual(m.weapon_notes(weapon(name, name)), reason)
            self.assertEqual(m.weapon_notes(weapon(name, name, automatic=True)),
                             f'automatic, {reason}')

    def test_a_melee_row_without_dps_says_why_before_its_fixed_reason(self):
        self.assertTrue(m.weapon_notes(weapon('knife', 'knife', 'melee', dps=0))
                        .endswith('no DpS: hits only within reach'))
        self.assertTrue(m.weapon_notes(weapon('shock_baton', 'shock_baton', 'melee', dps=0))
                        .endswith('no DpS: hits only within reach, damage follows target energy'))

    def test_the_buckler_and_a_melee_row_with_dps_have_no_dps_note(self):
        self.assertNotIn('no DpS', m.weapon_notes(weapon('buckler', 'buckler', 'melee', dps=0)))
        self.assertNotIn('no DpS', m.weapon_notes(weapon('knife', 'knife', 'melee', dps=50)))

    def test_another_row_has_no_fixed_reason(self):
        self.assertEqual(m.weapon_notes(weapon('blaster_m', 'blaster')), '')

    def test_the_rubber_payload_says_it_does_nothing(self):
        row = [weapon('grenade_rubber', 'grenade_rubber', 'arm', projectile='grenade',
                      payload='rubber', payload_display='Rubber', blast_hp=0, blast_push=0)]
        table = parse_table('<table><tbody>' + m.payload_row(row, 3) + '</tbody></table>')
        cells = table.rows[0]
        self.assertTrue(cells[-1].startswith('no damage or push'), cells[-1])
        self.assertNotIn('', cells[:-1])

    def test_another_payload_has_no_rubber_note(self):
        row = [weapon('grenade_boom', 'grenade_boom', 'arm', projectile='grenade',
                      payload='boom', payload_display='Boom', blast_hp=50)]
        self.assertNotIn('no damage or push', m.payload_row(row, 3))

    def test_a_damaging_payload_says_the_pouch_decides_and_the_rubber_one_does_not(self):
        boom = [weapon('grenade_boom', 'grenade_boom', 'arm', projectile='grenade',
                       payload='boom', payload_display='Boom', blast_hp=50)]
        rubber = [weapon('grenade_rubber', 'grenade_rubber', 'arm', projectile='grenade',
                         payload='rubber', payload_display='Rubber', blast_hp=0, blast_push=0)]
        self.assertIn('no DpS or time: the pouch decides', m.payload_row(boom, 3))
        self.assertNotIn('pouch', m.payload_row(rubber, 3))

    def test_raises_as_graph_rows_does(self):
        with self.assertRaises(ValueError):
            self.table(family('blaster'), {'thumper': 'grenade_launcher'})


class RenderSuitTableTest(unittest.TestCase):
    def suit(self, name, armor_damage_reduction):
        return {'name': name, 'display_name': name.title(), 'armor': 100, 'energy': 100,
                'armor_damage_reduction': armor_damage_reduction, 'energy_regen_per_s': 10,
                'dash_energy': 50, 'dash_overcharge_s': 1, 'thrusters': 2, 'thrust_m_s2': 20,
                'thrust_to_weight': 2, 'dash_kmh': 100, 'height_m': 2, 'radius_m': 0.5,
                'mass_kg': 100, 'air_drag_relative': 1, 'grenades': 3,
                'slots': {'sidearm': 1, 'small': 1, 'medium': 0, 'large': 0}}

    def test_a_damage_reduction_row_holds_each_suits_value_in_suit_order(self):
        suits_ = [self.suit('light', 3), self.suit('medium', 5), self.suit('heavy', 8)]
        table = parse_table(m.render_suit_table(suits_, 500))
        rows = [r for r in table.rows if r[0] == 'Damage reduction']
        self.assertEqual(rows, [['Damage reduction', '3', '5', '8']])


class RenderBackgroundTest(unittest.TestCase):
    def render(self, files):
        with tempfile.TemporaryDirectory() as tmp:
            paths = []
            for name, text in files.items():
                path = pathlib.Path(tmp) / name
                path.write_text(text)
                paths.append(str(path))
            return m.render_background(paths)

    def test_the_summary_is_quoted_verbatim_one_paragraph_per_block(self):
        values = self.render({'world.md': '# World\n\nIntro.\n\n## Summary\n\n'
                                          'One <b> line.\nNext line.\n\n'
                                          'Second `code` **bold**.\n\n## Tone\n\n- x\n'})
        self.assertEqual(values, {'STORY_WORLD':
                                  '<p>One &lt;b&gt; line. Next line.</p>'
                                  '<p>Second <code>code</code> <strong>bold</strong>.</p>'})

    def test_a_role_colour_hex_table_becomes_swatches_in_order(self):
        values = self.render({'core.md': '## Summary\n\nS.\n\n## Colours\n\n'
                                         '| Role | Colour | Hex |\n|---|---|---|\n'
                                         '| Primary | Dark Blue | `#303E55` |\n'
                                         '| Emissive | Cyan | `#55CDEB` |\n'})
        self.assertEqual(values['STORY_CORE_COLOURS'],
                         '<div class="swatches">'
                         '<span class="swatch"><i style="background:#303E55"></i>'
                         'dark blue &middot; primary</span>'
                         '<span class="swatch"><i style="background:#55CDEB"></i>'
                         'cyan &middot; emissive</span></div>')

    def test_a_colours_section_without_the_hex_header_gives_no_swatches(self):
        values = self.render({'suit.md': '## Summary\n\nS.\n\n## Colours\n\n'
                                         '| Role | Used for |\n|---|---|\n| Primary | Plates. |\n'})
        self.assertEqual(set(values), {'STORY_SUIT'})

    def test_a_missing_summary_raises_naming_the_file(self):
        with self.assertRaisesRegex(ValueError, 'merc.md'):
            self.render({'merc.md': '# MERC\n\n## History\n\n- x\n'})

    def test_a_bad_hex_raises_naming_the_file(self):
        with self.assertRaisesRegex(ValueError, 'deep.md'):
            self.render({'deep.md': '## Summary\n\nS.\n\n## Colours\n\n'
                                    '| Role | Colour | Hex |\n|---|---|---|\n'
                                    '| Primary | Grey | grey |\n'})

    def test_every_story_marker_of_the_template_has_a_background_doc(self):
        here = pathlib.Path(__file__).resolve().parent
        template = (here / 'info_page.html').read_text()
        markers = {name for name in re.findall(r'<!--__([A-Z_]+)__-->', template)
                   if name.startswith('STORY_')}
        self.assertEqual(markers, {'STORY_WORLD', 'STORY_SUIT', 'STORY_CORE', 'STORY_CORE_COLOURS',
                                   'STORY_DEEP', 'STORY_DEEP_COLOURS', 'STORY_MERC',
                                   'STORY_MERC_COLOURS'})


class GraphMarkedTest(unittest.TestCase):
    def test_no_shared_pair_marks_nothing(self):
        weapons = [weapon('a_m', 'a', color='#ff0000'), weapon('b_m', 'b', color='#00ff00')]
        with patched():
            self.assertEqual(m.graph_marked(weapons), set())

    def test_only_the_later_weapon_in_row_order_is_marked(self):
        # Input order puts beta last, but beta is a lead family, so its row comes first.
        weapons = [weapon('alpha_m', 'alpha', color='#ff0000'),
                   weapon('beta_m', 'beta', color='#ff0000')]
        with patched(lead=('beta',)):
            self.assertEqual(m.graph_marked(weapons), {'alpha_m'})

    def test_same_colour_in_different_columns_marks_nothing(self):
        weapons = [weapon('a_m', 'a', 'medium', color='#ff0000'),
                   weapon('b_l', 'b', 'large', color='#ff0000')]
        with patched():
            self.assertEqual(m.graph_marked(weapons), set())

    def test_same_column_with_different_colours_marks_nothing(self):
        weapons = [weapon('a_m', 'a', color='#ff0000'), weapon('b_m', 'b', color='#0000ff')]
        with patched():
            self.assertEqual(m.graph_marked(weapons), set())

    def test_a_third_weapon_on_one_pair_raises_naming_all_three(self):
        weapons = [weapon(f'{n}_m', n, color='#ff0000') for n in ('aa', 'bb', 'cc')]
        with patched(), self.assertRaises(ValueError) as caught:
            m.graph_marked(weapons)
        for name in ('aa_m', 'bb_m', 'cc_m'):
            self.assertIn(name, str(caught.exception))

    def test_a_bad_sidearm_rows_entry_raises_what_graph_rows_raises(self):
        weapons = family('blaster')
        with patched({'thumper': 'blaster'}):
            with self.assertRaises(ValueError) as rows_error:
                m.graph_rows(weapons)
            with self.assertRaises(ValueError) as marked_error:
                m.graph_marked(weapons)
        self.assertEqual(str(marked_error.exception), str(rows_error.exception))


class GraphJsonMarkedTest(unittest.TestCase):
    def test_marked_is_true_exactly_for_the_graph_marked_names(self):
        weapons = [weapon('alpha_m', 'alpha', color='#ff0000'),
                   weapon('beta_m', 'beta', color='#ff0000'),
                   weapon('gamma_m', 'gamma', color='#00ff00')]
        with patched(lead=('beta',)):
            expected = m.graph_marked(weapons)
            data = json.loads(m.graph_json(stats(weapons)))
        self.assertTrue(expected)
        self.assertEqual({w['name'] for w in data['weapons'] if w['marked']}, expected)
        self.assertTrue(all(isinstance(w['marked'], bool) for w in data['weapons']))

    def test_raises_what_graph_marked_raises(self):
        weapons = [weapon(f'{n}_m', n, color='#ff0000') for n in ('aa', 'bb', 'cc')]
        with patched(), self.assertRaises(ValueError):
            m.graph_json(stats(weapons))


class SwatchParser(html.parser.HTMLParser):
    """Maps each matrix checkbox's data-weapon to the class list of the swatch after it."""

    def __init__(self):
        super().__init__()
        self.swatches, self._weapon = {}, None

    def handle_starttag(self, tag, attrs):
        attrs = dict(attrs)
        if tag == 'input':
            self._weapon = attrs.get('data-weapon')
        elif tag == 'span' and self._weapon is not None:
            self.swatches[self._weapon] = (attrs.get('class') or '').split()
            self._weapon = None


class RenderGraphMatrixMarkTest(unittest.TestCase):
    def test_only_the_marked_weapons_swatch_has_class_marked(self):
        weapons = [weapon('alpha_m', 'alpha', color='#ff0000'),
                   weapon('beta_m', 'beta', color='#ff0000'),
                   weapon('gamma_m', 'gamma', color='#00ff00')] + family('delta')
        with patched(lead=('beta',)):
            expected = m.graph_marked(weapons)
            parser = SwatchParser()
            parser.feed(m.render_graph_matrix(weapons))
        self.assertEqual(expected, {'alpha_m'})
        self.assertEqual(len(parser.swatches), 6)
        self.assertEqual({n for n, c in parser.swatches.items() if 'marked' in c}, expected)

    def test_raises_what_graph_marked_raises(self):
        weapons = [weapon(f'{n}_m', n, color='#ff0000') for n in ('aa', 'bb', 'cc')]
        with patched(), self.assertRaises(ValueError):
            m.render_graph_matrix(weapons)


class SuitToggleParser(html.parser.HTMLParser):
    """Collects each input's attributes and the text of the label that holds it."""

    def __init__(self):
        super().__init__(convert_charrefs=True)
        self.boxes, self.labels, self._label = [], [], None

    def handle_starttag(self, tag, attrs):
        if tag == 'label':
            self._label = []
        elif tag == 'input':
            self.boxes.append(dict(attrs))

    def handle_endtag(self, tag):
        if tag == 'label' and self._label is not None:
            self.labels.append(''.join(self._label).strip())
            self._label = None

    def handle_data(self, data):
        if self._label is not None:
            self._label.append(data)


class RenderGraphSuitTogglesTest(unittest.TestCase):
    def toggles(self, suit_list):
        parser = SuitToggleParser()
        parser.feed(m.render_graph_suit_toggles(suit_list))
        return parser

    def test_one_checked_box_per_suit_in_input_order_labelled_with_its_display_name(self):
        order = list(reversed(suits()))
        parsed = self.toggles(order)
        self.assertEqual([b.get('data-suit') for b in parsed.boxes], [s['name'] for s in order])
        self.assertTrue(all('checked' in b for b in parsed.boxes))
        self.assertEqual(parsed.labels, [s['display_name'] for s in order])

    def test_no_box_carries_a_weapon_or_column(self):
        for box in self.toggles(suits()).boxes:
            self.assertNotIn('data-weapon', box)
            self.assertNotIn('data-col', box)

    def test_a_display_name_with_markup_stays_escaped(self):
        markup = m.render_graph_suit_toggles([{'name': 'x', 'display_name': '<b>'}])
        self.assertNotIn('<b>', markup)
        self.assertEqual(self.toggles([{'name': 'x', 'display_name': '<b>'}]).labels, ['<b>'])


class WeaponGraphSuitsMarkerTest(unittest.TestCase):
    def test_the_template_carries_the_suit_toggles_marker_once(self):
        here = pathlib.Path(__file__).resolve().parent
        template = (here / 'info_page.html').read_text()
        self.assertEqual(template.count('<!--__WEAPON_GRAPH_SUITS__-->'), 1)


def hidden_patch(*names):
    """Patches HIDDEN_WEAPONS to fixture names for one test."""
    return mock.patch.object(m, 'HIDDEN_WEAPONS', frozenset(names))


class PageStatsTest(unittest.TestCase):
    def fixture(self, *names):
        return {'global': {'tick_s': TICK_S}, 'suits': suits(),
                'weapons': [weapon(n) for n in names]}

    def test_without_a_hidden_row_the_result_equals_the_input(self):
        s = self.fixture('alpha', 'beta')
        with hidden_patch('dev_tool'):
            self.assertEqual(m.page_stats(s), s)

    def test_a_hidden_row_is_left_out_and_the_others_keep_their_order(self):
        s = self.fixture('alpha', 'dev_tool', 'beta', 'gamma')
        with hidden_patch('dev_tool'):
            shown = m.page_stats(s)
        self.assertEqual([w['name'] for w in shown['weapons']], ['alpha', 'beta', 'gamma'])

    def test_only_hidden_rows_give_no_weapons(self):
        s = self.fixture('dev_tool', 'other_tool')
        with hidden_patch('dev_tool', 'other_tool'):
            self.assertEqual(m.page_stats(s)['weapons'], [])

    def test_every_real_hidden_name_is_left_out(self):
        s = self.fixture('alpha', *sorted(m.HIDDEN_WEAPONS))
        self.assertEqual([w['name'] for w in m.page_stats(s)['weapons']], ['alpha'])

    def test_the_input_is_unchanged_and_other_keys_are_the_same_objects(self):
        s = self.fixture('alpha', 'dev_tool')
        weapons = s['weapons']
        before = json.loads(json.dumps(s))
        with hidden_patch('dev_tool'):
            shown = m.page_stats(s)
        self.assertEqual(s, before)
        self.assertIs(s['weapons'], weapons)
        self.assertEqual(len(weapons), 2)
        self.assertIsNot(shown, s)
        self.assertIsNot(shown['weapons'], weapons)
        self.assertEqual(set(shown), set(s))
        for key in s:
            if key != 'weapons':
                self.assertIs(shown[key], s[key], key)


class PictureValuesTest(unittest.TestCase):
    def setUp(self):
        self._tmp = tempfile.TemporaryDirectory()
        self.root = pathlib.Path(self._tmp.name)

    def tearDown(self):
        self._tmp.cleanup()

    def picture(self, name, data=b'RIFF\x00\xff\x10webp bytes \n\x7f'):
        path = self.root / name
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_bytes(data)
        return str(path)

    def test_no_paths_give_no_values(self):
        self.assertEqual(m.picture_values([]), {})

    def test_one_picture_gives_one_key_named_after_its_upper_cased_stem(self):
        self.assertEqual(list(m.picture_values([self.picture('story_core.webp')])),
                         ['PICTURE_STORY_CORE'])

    def test_two_stems_give_two_keys(self):
        values = m.picture_values([self.picture('one.webp'), self.picture('two_b.webp')])
        self.assertEqual(set(values), {'PICTURE_ONE', 'PICTURE_TWO_B'})

    def test_the_value_is_a_base64_data_uri_of_the_exact_bytes(self):
        data = bytes(range(256)) * 70
        value = m.picture_values([self.picture('x.webp', data)])['PICTURE_X']
        prefix = 'data:image/webp;base64,'
        self.assertTrue(value.startswith(prefix))
        self.assertNotIn('\n', value)
        rest = value[len(prefix):]
        self.assertRegex(rest, r'^[A-Za-z0-9+/]*=*$')
        self.assertEqual(base64.b64decode(rest, validate=True), data)

    def test_a_one_letter_stem_is_accepted(self):
        self.assertIn('PICTURE_A', m.picture_values([self.picture('a.webp')]))

    def assert_rejected(self, paths, named):
        with self.assertRaises(ValueError) as caught:
            m.picture_values(paths)
        self.assertIn(named, str(caught.exception))

    def test_a_suffix_other_than_webp_raises_naming_the_path(self):
        for name in ('x.png', 'x.WEBP'):
            path = self.picture(name)
            self.assert_rejected([path], path)

    def test_a_stem_outside_the_marker_grammar_raises_naming_the_path(self):
        for name in ('story1.webp', 'Story.webp', '_x.webp'):
            path = self.picture(name)
            self.assert_rejected([path], path)

    def test_a_repeated_stem_raises_naming_the_later_path(self):
        first, second = self.picture('a/same.webp'), self.picture('b/same.webp')
        self.assert_rejected([first, second], second)


GLOBAL = {'tick_s': TICK_S, 'full_falloff_fraction': 0.5, 'shield': 0,
          'shield_regen_delay_s': 1, 'jet_energy_per_s': 1, 'jet_ground_effect_range_m': 1,
          'ski_layer_m': 0.1, 'ski_min_speed_kmh': 10, 'run_top_speed_kmh': 20, 'gravity_m_s2': 10}


def full_suits():
    """suits() with every field the suit table and summaries print, all neutral."""
    rows = suits()
    for s in rows:
        s.update({'mass_kg': 100, 'height_m': 1.8, 'radius_m': 0.3, 'energy': 100,
                  'energy_regen_per_s': 10, 'dash_energy': 10, 'dash_kmh': 10,
                  'dash_overcharge_s': 1, 'thrusters': 1, 'thrust_m_s2': 10,
                  'thrust_to_weight': 1, 'air_drag_relative': 1,
                  'slots': {'sidearm': 1, 'small': 1, 'medium': 1, 'large': 1}, 'grenades': 1,
                  'slot_switch_s': 0.1})
    return rows


class MainTest(unittest.TestCase):
    """main() on a minimal fixture: picture markers, hidden weapon rows and the logo inputs."""

    def setUp(self):
        self._tmp = tempfile.TemporaryDirectory()
        self.root = pathlib.Path(self._tmp.name)
        (self.root / 'timeline.json').write_text('[]')
        (self.root / 'logo.hpp').write_text('k_logo_word_svg = R"SVG(<svg>word</svg>)SVG"\n'
                                            'k_logo_mark_svg = R"SVG(<svg>mark</svg>)SVG"\n')
        (self.root / 'world.md').write_text('# World\n\n## Summary\n\nA world.\n')
        self.weapons = [CheckGraphDataTest().consistent()]

    def tearDown(self):
        self._tmp.cleanup()

    def run_main(self, template, pictures=None):
        (self.root / 'page.html').write_text(template)
        (self.root / 'stats.json').write_text(
            json.dumps({'global': GLOBAL, 'suits': full_suits(), 'weapons': self.weapons}))
        argv = ['--template', str(self.root / 'page.html'),
                '--timeline', str(self.root / 'timeline.json'),
                '--logo-hpp', str(self.root / 'logo.hpp'),
                '--stats', str(self.root / 'stats.json'),
                '--design', str(self.root / 'no-sheet.txt'),
                '--background', str(self.root / 'world.md'),
                '--out-html', str(self.root / 'out.html'),
                '--out-hpp', str(self.root / 'out.hpp')]
        if pictures is not None:
            argv += ['--pictures', *pictures]
        errors = io.StringIO()
        with patched(), contextlib.redirect_stderr(errors):
            code = m.main(argv)
        return code, errors.getvalue()

    def output(self):
        return (self.root / 'out.html').read_text()

    def test_without_pictures_a_valid_fixture_builds(self):
        code, errors = self.run_main('<p>page</p>')
        self.assertEqual(code, 0, errors)
        self.assertIn('<p>page</p>', self.output())
        self.assertTrue((self.root / 'out.hpp').exists())

    def test_the_logo_markers_take_the_mark_and_the_word_literals(self):
        code, errors = self.run_main('<!--__LOGO_MARK_SVG__-->|<!--__LOGO_WORD_SVG__-->')
        self.assertEqual(code, 0, errors)
        self.assertIn('<svg>mark</svg>|<svg>word</svg>', self.output())

    def test_a_missing_mark_literal_exits_naming_it(self):
        (self.root / 'logo.hpp').write_text('k_logo_word_svg = R"SVG(<svg/>)SVG"\n')
        with self.assertRaises(SystemExit) as caught:
            self.run_main('<p>page</p>')
        self.assertIn('k_logo_mark_svg', str(caught.exception.code))

    def test_a_picture_without_its_marker_returns_1_naming_the_stem_and_writes_nothing(self):
        picture = self.root / 'x.webp'
        picture.write_bytes(b'webp')
        code, errors = self.run_main('<p>page</p>', [str(picture)])
        self.assertEqual(code, 1)
        self.assertIn('picture x has no marker in the template', errors)
        self.assertFalse((self.root / 'out.html').exists())
        self.assertFalse((self.root / 'out.hpp').exists())

    def test_a_picture_values_error_returns_1_and_writes_nothing(self):
        picture = self.root / 'x1.webp'
        picture.write_bytes(b'webp')
        code, errors = self.run_main('<img src="<!--__PICTURE_X__-->">', [str(picture)])
        self.assertEqual(code, 1)
        self.assertIn(str(picture), errors)
        self.assertFalse((self.root / 'out.html').exists())

    def test_a_picture_with_its_marker_is_embedded_as_its_data_uri(self):
        picture = self.root / 'x.webp'
        picture.write_bytes(b'webp bytes')
        code, errors = self.run_main('<img src="<!--__PICTURE_X__-->">', [str(picture)])
        self.assertEqual(code, 0, errors)
        uri = m.picture_values([str(picture)])['PICTURE_X']
        self.assertIn(f'<img src="{uri}">', self.output())

    def test_a_hidden_weapon_row_has_no_card_and_no_table_row(self):
        hidden = weapon('dev_tool_m', 'dev_tool', 'medium', display_name='Dev Tool Zz',
                        graphed=False)
        self.weapons.append(hidden)
        template = ('<!--__WEAPONS_SIZED__--><!--__WEAPON_TABLE__-->'
                    '<!--__WEAPON_GRAPH_MATRIX__--><!--__WEAPON_GRAPH_DATA__-->')
        with hidden_patch('dev_tool_m'):
            code, errors = self.run_main(template)
        self.assertEqual(code, 0, errors)
        page = self.output()
        self.assertIn('steady', page.lower())
        self.assertNotIn(m.card_slug(hidden), page)
        self.assertNotIn('Dev Tool Zz', page)
        self.assertNotIn('dev_tool_m', page)


if __name__ == '__main__':
    unittest.main()
