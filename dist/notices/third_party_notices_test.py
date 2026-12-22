#!/usr/bin/env python3
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

"""dist/notices/BUILD.bazel's :third_party_notices_test -- the built notices file is complete.

Arguments: the built file, then `--component TITLE FILE [FILE ...]` per entry of COMPONENTS.
"""
import argparse
import pathlib
import sys
import unittest

RULE = "=" * 80


def _parse_args():
    parser = argparse.ArgumentParser()
    parser.add_argument("notices")
    parser.add_argument("--component", action="append", nargs="+", required=True)
    return parser.parse_args()


ARGS = _parse_args()


def _text(path):
    return pathlib.Path(path).read_bytes().decode("utf-8").replace("\r\n", "\n")


class ThirdPartyNoticesTest(unittest.TestCase):
    def test_each_component_holds_the_text_of_all_its_files(self):
        notices = _text(ARGS.notices)
        headings = ["%s\n%s\n%s\n" % (RULE, title, RULE) for title, *_ in ARGS.component]
        for heading in headings:
            self.assertEqual(notices.count(heading), 1, heading)
        starts = [notices.index(heading) for heading in headings]
        self.assertEqual(starts, sorted(starts))
        for (title, *files), start, end in zip(ARGS.component, starts, starts[1:] + [len(notices)]):
            self.assertTrue(files, title)
            for path in files:
                with self.subTest(title=title, path=path):
                    text = _text(path)
                    self.assertTrue(text.strip())
                    self.assertTrue(text in notices[start:end], "the file's text is not below its title")


if __name__ == "__main__":
    unittest.main(argv=sys.argv[:1])
