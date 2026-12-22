#!/usr/bin/env python3
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

"""dist/notices/BUILD.bazel's :components_test -- no library ships without its notice.

Arguments: the file :linked_libraries writes, then every key of COMPONENTS.
"""
import pathlib
import sys
import unittest

from linked_components import labels_without_notice

LINKED_LIBRARIES = sys.argv[1]
KEYS = sys.argv[2:]


class ComponentsTest(unittest.TestCase):
    def test_every_linked_library_has_a_component(self):
        labels = pathlib.Path(LINKED_LIBRARIES).read_text(encoding="utf-8").split()
        self.assertTrue(labels, "the query names no library")
        self.assertEqual(labels_without_notice(labels, KEYS), [],
                         "add the licence of these libraries to dist/notices/components.bzl")


if __name__ == "__main__":
    unittest.main(argv=sys.argv[:1])
