#!/usr/bin/env python3
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

"""dist/notices/BUILD.bazel's :components_test -- no library ships without its notice.

Also the rule of linked_components.py that takes a library's label to its key.

Arguments: the file :linked_libraries writes, then every key of COMPONENTS.
"""
import pathlib
import sys
import unittest

from linked_components import component_key, labels_without_notice

LINKED_LIBRARIES = sys.argv[1]
KEYS = sys.argv[2:]


class ComponentsTest(unittest.TestCase):
    def test_every_linked_library_has_a_component(self):
        labels = pathlib.Path(LINKED_LIBRARIES).read_text(encoding="utf-8").split()
        self.assertTrue(labels, "the query names no library")
        self.assertEqual(labels_without_notice(labels, KEYS), [],
                         "add the licence of these libraries to dist/notices/components.bzl")

    def test_a_library_missing_from_the_components_is_reported(self):
        labels = pathlib.Path(LINKED_LIBRARIES).read_text(encoding="utf-8").split()
        for key in KEYS:
            if key == "assets":  # Stands for the works that are no library.
                continue
            with self.subTest(removed=key):
                reported = labels_without_notice(labels, [k for k in KEYS if k != key])
                self.assertTrue(reported)
                self.assertEqual({component_key(label) for label in reported}, {key})


class ComponentKeyTest(unittest.TestCase):
    def assert_keys(self, keys_by_label):
        for label, key in keys_by_label.items():
            with self.subTest(label=label):
                self.assertEqual(component_key(label), key)

    def test_third_party_label_gives_its_directory(self):
        self.assert_keys({
            "//third_party/json:json": "json",
            "//third_party/stb:stb_image_write": "stb",
            "//third_party/sdl3:sdl3_linux": "sdl3",
            "//third_party/stb/nested:t": "stb",
        })

    def test_external_label_gives_the_bare_repository_name(self):
        self.assert_keys({
            "@fmt//:fmt": "fmt",
            "@@fmt+//:fmt": "fmt",
            "@@fmt+12.0//:fmt": "fmt",
            "@imgui//:imgui": "imgui",
            "@@+http_archive+imgui//:imgui": "imgui",
            "@mp-units//:mp-units": "mp-units",
            "@@+http_archive+mp-units//src/core:core": "mp-units",
        })

    def test_both_sdl_repositories_give_sdl3(self):
        self.assert_keys({
            "@sdl3_src//:sdl3": "sdl3",
            "@@+http_archive+sdl3_src//:sdl3": "sdl3",
            "@sdl3_windows//:sdl3": "sdl3",
            "@@+http_archive+sdl3_windows//:sdl3": "sdl3",
        })

    def test_own_code_and_rules_cc_need_no_notice(self):
        self.assert_keys({
            "@rules_cc//:link_extra_lib": None,
            "@@rules_cc+//:link_extra_lib": None,
            "//src/unbound/app:main": None,
            "//unbound/structure:structure": None,
        })

    def test_other_label_of_the_repository_gives_its_first_segment(self):
        self.assert_keys({"//tools/voice:speak": "tools", "//vendored:lib": "vendored"})


class LabelsWithoutNoticeTest(unittest.TestCase):
    def test_unknown_libraries_are_named_in_order(self):
        labels = [
            "@@+http_archive+zlib//:zlib",
            "@@fmt+//:fmt",
            "//src/unbound/app:main",
            "//third_party/lua:lua",
            "@@rules_cc+//:link_extra_lib",
            "@abseil//base:base",
        ]
        self.assertEqual(labels_without_notice(labels, ["fmt"]),
                         ["@@+http_archive+zlib//:zlib", "//third_party/lua:lua", "@abseil//base:base"])

    def test_known_libraries_are_not_reported(self):
        self.assertEqual(labels_without_notice(["@fmt//:fmt", "//third_party/stb:stb_image"], ["stb", "fmt"]), [])


if __name__ == "__main__":
    unittest.main(argv=sys.argv[:1])
