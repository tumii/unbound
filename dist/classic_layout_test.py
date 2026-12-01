#!/usr/bin/env python3
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

"""dist/BUILD.bazel's :classic_layout_test -- the classic map pack zips' layout test.

For each of unbound-classic-t1.zip, -t2.zip and -ta.zip the file entries must be exactly
maps/<file> for every file of the matching //maps:classic_<g> pack, with no entry name twice
and no directory entry other than maps/. No file appears in two packs or in
//maps:default_ubdmaps. The pack file lists arrive as command line arguments
(<group>=<first path> <more paths>..., produced by $(rootpaths ...) in BUILD, which Bazel
splits at spaces), so the expected sets track the labels instead of being pinned here.
"""
import collections
import os
import sys
import unittest
import zipfile

PACK_GROUPS = ("t1", "t2", "ta")
ARGUMENTS = {}


def stems(group):
    return {os.path.basename(path) for path in ARGUMENTS[group]}


class ClassicLayoutTest(unittest.TestCase):
    def test_each_zip_holds_exactly_its_pack_under_maps(self):
        for group in PACK_GROUPS:
            with self.subTest(group=group):
                with zipfile.ZipFile("dist/unbound-classic-%s.zip" % group) as archive:
                    names = archive.namelist()
                counts = collections.Counter(names)
                self.assertEqual([name for name, count in counts.items() if count > 1], [])
                directories = {name for name in names if name.endswith("/")}
                self.assertLessEqual(directories, {"maps/"})
                files = {name for name in names if not name.endswith("/")}
                expected = {"maps/" + stem for stem in stems(group)}
                self.assertTrue(expected, "pack %s is empty" % group)
                self.assertEqual(files, expected)

    def test_each_pack_stem_is_unique_within_its_pack(self):
        for group in PACK_GROUPS:
            with self.subTest(group=group):
                names = [os.path.basename(path) for path in ARGUMENTS[group]]
                self.assertEqual(len(names), len(set(names)))

    def test_packs_are_disjoint_from_each_other_and_from_default_maps(self):
        seen = set()
        for group in PACK_GROUPS:
            pack = stems(group)
            self.assertFalse(seen & pack, "pack %s shares a file with an earlier pack" % group)
            seen |= pack
        self.assertFalse(seen & stems("default"), "a classic pack file is also in default_ubdmaps")


if __name__ == "__main__":
    current = None
    for argument in sys.argv[1:]:
        key, separator, value = argument.partition("=")
        if separator:
            current = key
            ARGUMENTS[current] = [value] if value else []
        else:
            ARGUMENTS[current].append(argument)
    unittest.main(argv=sys.argv[:1])
