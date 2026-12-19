# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

"""Runs cue_board as a subprocess: --out DIR writes INDEX.txt and the WAV files, no --out exits 2,
an unwritable directory exits 1."""

import os
import subprocess
import tempfile
import unittest

TOOL = os.path.join(os.environ.get('TEST_SRCDIR', ''), os.environ.get('TEST_WORKSPACE', ''),
                    'tools', 'cue_board', 'cue_board')


class CueBoardTest(unittest.TestCase):
    def test_out_writes_index_and_named_files(self):
        with tempfile.TemporaryDirectory() as out:
            result = subprocess.run([TOOL, '--out', out], capture_output=True)
            self.assertEqual(result.returncode, 0, result.stderr)
            for name in ('INDEX.txt', 'fire_chaingun_l_local.wav', 'explosion_mortar_remote.wav',
                         'spin_chaingun_m.wav', 'burst_disc_launcher_s.wav',
                         'sheet_fire_local.wav'):
                path = os.path.join(out, name)
                self.assertTrue(os.path.isfile(path), name)
                self.assertGreater(os.path.getsize(path), 0, name)
            with open(os.path.join(out, 'sheet_fire_local.wav'), 'rb') as f:
                self.assertEqual(f.read(4), b'RIFF')
            with open(os.path.join(out, 'INDEX.txt'), encoding='utf-8') as f:
                lines = f.read().splitlines()
            self.assertTrue(lines)
            for line in lines:
                sheet, seconds, entry = line.split('\t')
                self.assertTrue(os.path.isfile(os.path.join(out, sheet)), sheet)
                self.assertTrue(os.path.isfile(os.path.join(out, entry)), entry)
                self.assertEqual(len(seconds.split('.')[1]), 3, line)

    def test_without_out_exits_2(self):
        self.assertEqual(subprocess.run([TOOL], capture_output=True).returncode, 2)

    def test_unwritable_out_exits_1(self):
        with tempfile.TemporaryDirectory() as tmp:
            blocker = os.path.join(tmp, 'file')
            with open(blocker, 'w', encoding='utf-8') as f:
                f.write('x')
            result = subprocess.run([TOOL, '--out', os.path.join(blocker, 'sub')],
                                    capture_output=True)
            self.assertEqual(result.returncode, 1)


if __name__ == '__main__':
    unittest.main()
