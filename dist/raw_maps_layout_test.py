#!/usr/bin/env python3
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

"""dist/BUILD.bazel's :raw_maps_layout_test -- the raw map source zips' layout test.

For each of unbound-maps-raw-ubd.zip, -t1.zip, -t2.zip and -ta.zip the file entries must be
exactly maps/<n>_source/<path> for every source file of the maps <n> of its group
(//maps:default for ubd, //maps:classic_<g> for the others), without ubdev_ maps, Python files
and __pycache__, each entry with the bytes of its source file. No entry occurs twice, none is
absolute or climbs with "..", and no file is in two zips. The map groups and the source files
arrive as command line arguments (<key>=<first path> <more paths>..., produced by
$(rootpaths ...) in BUILD, which Bazel splits at spaces), so the expected sets track the labels.

The smoke unpacks :unbound_linux_tar and the ubd zip into one folder, as a player does, and
bakes a shipped map from its source with the packaged map_compile.
"""
import collections
import os
import subprocess
import sys
import tarfile
import unittest
import zipfile

ZIP_GROUPS = ("ubd", "t1", "t2", "ta")
MAP_SUFFIX = ".map.ubd"
TARBALL = "dist/unbound-linux-x64.tar.gz"
ARGUMENTS = {}


def zip_path(group):
    return "dist/unbound-maps-raw-%s.zip" % group


def file_entries(group):
    with zipfile.ZipFile(zip_path(group)) as archive:
        return [name for name in archive.namelist() if not name.endswith("/")]


def stems(group):
    names = {os.path.basename(path).removesuffix(MAP_SUFFIX) for path in ARGUMENTS[group]}
    return {name for name in names if not name.startswith("ubdev_")}


def expected_files(group):
    """The source files of the group's maps; a rootpath is also the entry name (maps/...)."""
    folders = {stem + "_source" for stem in stems(group)}
    return {
        path
        for path in ARGUMENTS["sources"]
        if path.split("/")[1] in folders
        and not path.endswith((".py", ".pyc"))
        and "__pycache__" not in path.split("/")
    }


class RawMapsLayoutTest(unittest.TestCase):
    def test_each_zip_holds_exactly_the_sources_of_its_maps(self):
        for group in ZIP_GROUPS:
            with self.subTest(group=group):
                expected = expected_files(group)
                self.assertTrue(expected, "group %s has no source files" % group)
                self.assertEqual(set(file_entries(group)), expected)

    def test_each_map_has_its_manifest(self):
        for group in ZIP_GROUPS:
            with self.subTest(group=group):
                manifests = {"maps/%s_source/%s.json" % (stem, stem) for stem in stems(group)}
                self.assertTrue(manifests, "group %s has no maps" % group)
                self.assertEqual(manifests - set(file_entries(group)), set())

    def test_no_entry_occurs_twice(self):
        for group in ZIP_GROUPS:
            with self.subTest(group=group):
                with zipfile.ZipFile(zip_path(group)) as archive:
                    counts = collections.Counter(archive.namelist())
                self.assertEqual([name for name, count in counts.items() if count > 1], [])

    def test_no_entry_leaves_the_unpack_folder(self):
        for group in ZIP_GROUPS:
            with self.subTest(group=group):
                with zipfile.ZipFile(zip_path(group)) as archive:
                    names = archive.namelist()
                self.assertEqual([n for n in names if n.startswith("/") or ".." in n.split("/")], [])

    def test_no_file_is_in_two_zips(self):
        counts = collections.Counter(name for group in ZIP_GROUPS for name in set(file_entries(group)))
        self.assertEqual([name for name, count in counts.items() if count > 1], [])

    def test_entries_hold_the_bytes_of_their_source_files(self):
        for group in ZIP_GROUPS:
            with zipfile.ZipFile(zip_path(group)) as archive:
                for name in sorted(expected_files(group)):
                    with self.subTest(group=group, name=name):
                        with open(name, "rb") as source:
                            self.assertTrue(archive.read(name) == source.read(), "bytes differ")


class PackagedBakeSmokeTest(unittest.TestCase):
    def test_packaged_map_compile_bakes_a_shipped_map_from_the_raw_zip(self):
        dest = os.path.join(os.environ["TEST_TMPDIR"], "unpacked")
        folder = os.path.join(dest, "unbound")
        with tarfile.open(TARBALL, "r:gz") as archive:
            archive.extractall(dest)
        with zipfile.ZipFile(zip_path("ubd")) as archive:
            archive.extractall(folder)
        baked = os.path.join(folder, "maps", "ubd_drop" + MAP_SUFFIX)
        os.remove(baked)
        result = subprocess.run(
            ["unbound/map_compile", "unbound/maps/ubd_drop_source/ubd_drop.json", "unbound/maps/ubd_drop.map.ubd"],
            cwd=dest,
            capture_output=True,
            text=True,
        )
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertGreater(os.path.getsize(baked), 0)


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
