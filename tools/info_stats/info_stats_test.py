# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

"""Tests the JSON printed by info_stats, run as a subprocess, against the game's own values as
printed by info_stats_reference."""

import json
import math
import os
import re
import subprocess
import unittest

KILL_KEY = 'kill_hp'
FUSE_KEYS = ('arm_delay_s', 'fuse_after_impact_s', 'bounce_window_s', 'hard_fuse_s')
WEAPON_KEYS = FUSE_KEYS + ('color', 'graphed', 'shot_ticks', 'blast_delay_s', 'blast_delay_ticks',
                           'impact_delay_ticks', 'pouch_shots', 'pouch_refill_s')


def run_tool(name):
    """The parsed JSON stdout of the binary `name` of this package."""
    path = os.path.join(os.environ['TEST_SRCDIR'], os.environ['TEST_WORKSPACE'], 'tools',
                        'info_stats', name)
    return json.loads(subprocess.run([path], check=True, capture_output=True, text=True).stdout)


def setUpModule():
    global STATS, REFERENCE
    STATS = run_tool('info_stats')
    REFERENCE = run_tool('info_stats_reference')


def close(a, b):
    """Equal up to the rounding of the printed numbers."""
    return math.isclose(a, b, rel_tol=1e-4, abs_tol=1e-9)


class GlobalTest(unittest.TestCase):
    def test_tick_and_falloff_fraction_are_the_games(self):
        for key in ('tick_s', 'full_falloff_fraction'):
            self.assertTrue(close(STATS['global'][key], REFERENCE[key]), key)

    def test_game_version_is_the_games(self):
        self.assertEqual(STATS['global']['game_version'], REFERENCE['game_version'])

    def test_game_version_is_yycwa(self):
        self.assertRegex(STATS['global']['game_version'], re.compile(r'^[0-9]{4}[A-Z]$'))


class SuitsTest(unittest.TestCase):
    def test_kill_hp_is_shield_plus_armor(self):
        self.assertTrue(STATS['suits'])
        for suit in STATS['suits']:
            self.assertEqual(suit[KILL_KEY], STATS['global']['shield'] + suit['armor'],
                             suit['name'])

    def test_kill_hp_is_the_games_kill_pool(self):
        self.assertEqual({s['name']: s[KILL_KEY] for s in STATS['suits']},
                         REFERENCE['kill_hp'])

    def test_armor_damage_reduction_directly_follows_armor(self):
        self.assertTrue(STATS['suits'])
        for suit in STATS['suits']:
            keys = list(suit)
            self.assertIn('armor_damage_reduction', keys, suit['name'])
            self.assertEqual(keys.index('armor_damage_reduction'), keys.index('armor') + 1,
                             suit['name'])

    def test_armor_damage_reduction_is_the_games_per_suit(self):
        self.assertEqual({s['name']: s['armor_damage_reduction'] for s in STATS['suits']},
                         REFERENCE['armor_damage_reduction'])

    def test_armor_damage_reduction_is_a_non_negative_integer(self):
        for suit in STATS['suits']:
            self.assertIs(type(suit['armor_damage_reduction']), int, suit['name'])
            self.assertGreaterEqual(suit['armor_damage_reduction'], 0, suit['name'])


class WeaponsTest(unittest.TestCase):
    def rows(self):
        """Pairs of each printed weapon row and its reference row."""
        self.assertTrue(STATS['weapons'])
        return [(row, REFERENCE['weapons'][row['name']]) for row in STATS['weapons']]

    def test_every_row_has_every_key(self):
        for row, _ in self.rows():
            self.assertLessEqual(set(WEAPON_KEYS), set(row), row['name'])

    def test_color_is_rrggbb(self):
        for row, _ in self.rows():
            self.assertRegex(row['color'], re.compile(r'^#[0-9a-f]{6}$'), row['name'])

    def test_graphed_is_the_slot_damage_row(self):
        for row, game in self.rows():
            self.assertEqual(row['graphed'], game['graphed'], row['name'])
        self.assertTrue(any(row['graphed'] for row, _ in self.rows()))
        self.assertFalse(all(row['graphed'] for row, _ in self.rows()))

    def test_shot_ticks_cover_one_magazine_on_a_slot_row_and_are_empty_otherwise(self):
        for row, _ in self.rows():
            if row['graphed']:
                self.assertEqual(len(row['shot_ticks']), max(1, row['magazine']) + 1, row['name'])
            else:
                self.assertEqual(row['shot_ticks'], [], row['name'])

    def test_the_impaler_xs_is_a_graphed_one_round_magazine(self):
        row = next(row for row, _ in self.rows() if row['name'] == 'impaler_xs')
        self.assertEqual(row['magazine'], 1)
        self.assertTrue(row['graphed'])

    def test_shot_ticks_are_the_games_schedule(self):
        for row, game in self.rows():
            self.assertEqual(row['shot_ticks'], game['shot_ticks'], row['name'])

    def test_fuse_times_are_the_rows_fuse_and_zero_without_one(self):
        for row, game in self.rows():
            for key in FUSE_KEYS:
                self.assertTrue(close(row[key], game[key]), (row['name'], key))

    def test_bounce_window_and_hard_fuse_appear_on_real_rows(self):
        for key in ('bounce_window_s', 'hard_fuse_s'):
            self.assertTrue(any(row[key] > 0 for row, _ in self.rows()), key)

    def test_blast_delay_is_the_direct_hits_and_covers_its_ticks(self):
        for row, game in self.rows():
            self.assertTrue(close(row['blast_delay_s'], game['blast_delay_s']), row['name'])
            self.assertEqual(row['blast_delay_ticks'], game['blast_delay_ticks'], row['name'])
            self.assertEqual(row['impact_delay_ticks'], game['impact_delay_ticks'], row['name'])
            self.assertEqual(row['pouch_shots'], game['pouch_shots'], row['name'])
            self.assertTrue(close(row['pouch_refill_s'], game['pouch_refill_s']), row['name'])

    def test_only_a_row_with_an_arming_delay_has_impact_delay_ticks(self):
        self.assertTrue(any(row['impact_delay_ticks'] > 0 and row['arm_delay_s'] > 0
                            for row, _ in self.rows()))
        for row, _ in self.rows():
            if row['arm_delay_s'] == 0:
                self.assertEqual(row['impact_delay_ticks'], 0, row['name'])

    def test_only_the_railgun_has_a_pouch_with_one_entry_per_suit(self):
        for row, _ in self.rows():
            if row['name'] == 'railgun':
                self.assertEqual(len(row['pouch_shots']), len(STATS['suits']))
                self.assertGreater(min(row['pouch_shots']), 0)
                self.assertGreater(row['pouch_refill_s'], 0)
            else:
                self.assertEqual(row['pouch_shots'], [], row['name'])
                self.assertEqual(row['pouch_refill_s'], 0, row['name'])

    def test_splash_dps_directly_follows_dps(self):
        for row, _ in self.rows():
            keys = list(row)
            self.assertEqual(keys.index('splash_dps'), keys.index('dps') + 1, row['name'])

    def test_dps_and_splash_dps_are_exactly_the_games_whole_numbers(self):
        for row, game in self.rows():
            for key in ('dps', 'splash_dps'):
                self.assertIs(type(row[key]), int, (row['name'], key))
                self.assertEqual(row[key], game[key], (row['name'], key))
        self.assertTrue(any(row['splash_dps'] > 0 for row, _ in self.rows()))
        self.assertTrue(any(row['dps'] > 0 and row['splash_dps'] == 0 for row, _ in self.rows()))

    def test_splash_dps_is_zero_off_the_slot_rows(self):
        for row, _ in self.rows():
            if not row['graphed']:
                self.assertEqual(row['splash_dps'], 0, row['name'])


if __name__ == '__main__':
    unittest.main()
