#!/usr/bin/env python3
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

"""Tests for maps/tools/darkstar_volume.py on synthetic in-memory files, from its docstrings.

No Tribes data is needed.
"""
import struct
import sys
import tempfile
import unittest
import zipfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

import darkstar_volume as dv

# LZHUF (Okumura) adaptive Huffman, initial tree only: 256 literals + 58 lengths.
_N_CHAR = 256 - 2 + 60  # THRESHOLD 2, F 60
_T = 2 * _N_CHAR - 1
_R = _T - 1


def _initial_parents():
    prnt = [0] * (_T + _N_CHAR)
    for i in range(_N_CHAR):
        prnt[i + _T] = i
    i, j = 0, _N_CHAR
    while j <= _R:
        prnt[i] = prnt[i + 1] = j
        i += 2
        j += 1
    return prnt


def lzh_single_literal(byte):
    """Encodes one literal with the initial (pre-update) LZHUF code, MSB first, zero padded."""
    prnt = _initial_parents()
    bits = []
    k = prnt[byte + _T]
    while True:
        bits.append(k & 1)
        k = prnt[k]
        if k == _R:
            break
    bits.reverse()  # LZHUF emits the root-side bit first.
    bits += [0] * (-len(bits) % 8)
    return bytes(int("".join(map(str, bits[i:i + 8])), 2) for i in range(0, len(bits), 8))


class LzhExpandTest(unittest.TestCase):

    def test_single_literal(self):
        code = lzh_single_literal(ord("A"))
        data = b"xyz" + code + b"\0" * 8
        out, consumed = dv.lzh_expand(data, 3, 1)
        self.assertEqual(out, b"A")
        self.assertGreater(consumed, 0)
        self.assertLessEqual(consumed, len(data) - 3)

    def test_zero_length_returns_empty_and_consumes_nothing(self):
        self.assertEqual(dv.lzh_expand(b"\x12\x34", 0, 0), (b"", 0))

    def test_truncated_input_raises(self):
        with self.assertRaises(ValueError):
            dv.lzh_expand(b"", 0, 1)
        with self.assertRaises(ValueError):
            dv.lzh_expand(lzh_single_literal(ord("A")), 0, 64)


def _pvol(members, magic=b"PVOL", index_tag=b"voli", blocks_last=False):
    """members: [(name, payload, compression[, index size])]; the index size defaults to the
    payload length. blocks_last puts the VBLK blocks after the index, so a member can run off
    the end of the file."""
    names = b"".join(mem[0].encode() + b"\0" for mem in members)
    pad = b"\0" * (len(names) % 2)  # the vols size excludes the pad byte after an odd size
    head_len = 8 + 8 + len(names) + len(pad) + 8 + 17 * len(members)
    start = head_len if blocks_last else 8
    body = bytearray()
    offsets = []
    for mem in members:
        offsets.append(start + len(body))
        body += b"VBLK" + struct.pack("<I", len(mem[1])) + mem[1]
    vols_off = 8 if blocks_last else 8 + len(body)
    index = bytearray(b"vols" + struct.pack("<I", len(names)) + names + pad)
    index += index_tag + struct.pack("<I", 17 * len(members))
    for off, mem in zip(offsets, members):
        size = mem[3] if len(mem) > 3 else len(mem[1])
        index += b"\0" * 8 + struct.pack("<IIB", off, size, mem[2])
    out = bytearray(magic + struct.pack("<I", vols_off))
    out += (index + body) if blocks_last else (body + index)
    return bytes(out)


class OpenVolumeTest(unittest.TestCase):

    def setUp(self):
        self._tmp = tempfile.TemporaryDirectory()
        self.dir = Path(self._tmp.name)

    def tearDown(self):
        self._tmp.cleanup()

    def _write(self, name, data):
        path = self.dir / name
        path.write_bytes(data)
        return str(path)

    # "Stored.TXT\0" (11) + "run.data\0" (9) = 20 bytes, even.
    RLE = bytes([0x83]) + b"x" + bytes([0x01]) + b"y"  # repeat x 3 times, copy 1: b"xxxy"

    def test_pvol_stored_and_run_length_members_by_lower_case_name(self):
        path = self._write("v.vol", _pvol([("Stored.TXT", b"hello", 0), ("run.data", self.RLE, 1)]))
        members = dv.open_volume(path)
        self.assertEqual(set(members), {"stored.txt", "run.data"})
        self.assertEqual(members["stored.txt"](), b"hello")
        self.assertEqual(members["run.data"](), b"xxxy")

    def test_pvol_wrong_magic_raises(self):
        path = self._write("v.vol", _pvol([("Stored.TXT", b"hello", 0), ("run.data", self.RLE, 1)], magic=b"PVOX"))
        with self.assertRaises(ValueError):
            dv.open_volume(path)

    def test_pvol_missing_index_raises(self):
        path = self._write("v.vol", _pvol([("Stored.TXT", b"hello", 0), ("run.data", self.RLE, 1)],
                                          index_tag=b"xxxx"))
        with self.assertRaises(ValueError):
            dv.open_volume(path)

    def test_pvol_compression_2_raises_on_read(self):
        path = self._write("v.vol", _pvol([("Stored.TXT", b"hello", 2), ("run.data", self.RLE, 1)]))
        members = dv.open_volume(path)
        with self.assertRaises(ValueError):
            members["stored.txt"]()

    def test_pvol_index_size_is_expanded_length_for_run_length(self):
        rle = bytes([0x85]) + b"x" + bytes([0x02]) + b"yz"  # 5 stored bytes expand to 7
        path = self._write("v.vol", _pvol([("Stored.TXT", b"hello", 0), ("run.data", rle, 1, 7)]))
        self.assertEqual(dv.open_volume(path)["run.data"](), b"xxxxxyz")

    def test_pvol_odd_name_block_is_padded(self):
        # "a.txt\0" (6) + "bc.bin\0" (7) = 13: odd, one pad byte follows.
        for blocks_last in (False, True):
            with self.subTest(blocks_last=blocks_last):
                path = self._write("v.vol", _pvol([("a.txt", b"one", 0), ("bc.bin", b"two", 0)],
                                                  blocks_last=blocks_last))
                members = dv.open_volume(path)
                self.assertEqual(members["a.txt"](), b"one")
                self.assertEqual(members["bc.bin"](), b"two")

    def test_pvol_truncated_members_raise_on_read(self):
        stored = _pvol([("Stored.TXT", b"hello", 0, 50), ("run.data", self.RLE, 1)], blocks_last=True)
        rle = _pvol([("Stored.TXT", b"hello", 0), ("run.data", bytes([0x05]) + b"ab", 1, 5)],
                    blocks_last=True)
        for name, data, member in (("s.vol", stored, "stored.txt"), ("r.vol", rle, "run.data")):
            with self.subTest(member=member):
                members = dv.open_volume(self._write(name, data))
                with self.assertRaises(ValueError):
                    members[member]()

    def test_zip_members_by_lower_case_base_name(self):
        path = self.dir / "v.zip"
        with zipfile.ZipFile(path, "w") as z:
            z.writestr("Sub/Dir/File.DTF", b"abc")
            z.writestr("other.dig", b"def")
        members = dv.open_volume(str(path))
        self.assertEqual(members["file.dtf"](), b"abc")
        self.assertEqual(members["other.dig"](), b"def")


def gfil(version, material, scale, columns, rows, block_map):
    name = material.encode()
    head = b"GFIL" + struct.pack("<iii", 0, version, len(name)) + name
    after = bytearray(struct.pack("<iii", 0, 1, scale))
    after += b"\0" * (52 - len(after))
    after += struct.pack("<ii", columns, rows)
    after += b"\0" * ((60 if version == 0 else 64) - len(after))
    after += struct.pack("<%di" % len(block_map), *block_map)
    return head + bytes(after)


def gblk(size, heights, version=0, lowest=None, highest=None, size_y=None):
    lo = min(heights) if lowest is None else lowest
    hi = max(heights) if highest is None else highest
    body = struct.pack("<%df" % len(heights), *heights)
    head = struct.pack("<4sIi16siiffii", b"GBLK", 52 + len(body), version, b"blk", 0, 0, lo, hi,
                       size, size if size_y is None else size_y)
    return head + body


class TerrainIndexTest(unittest.TestCase):

    def test_both_layouts(self):
        for version in (0, 1):
            with self.subTest(version=version):
                idx = dv.read_terrain_index(gfil(version, "lush.dml", 3, 2, 3, [0, 1, 2, 3, 4, 5]))
                self.assertEqual(idx.material_list, "lush.dml")
                self.assertEqual(idx.unit_m, 8)
                self.assertEqual(idx.columns, 2)
                self.assertEqual(idx.rows, 3)
                self.assertEqual(list(idx.block_map), [0, 1, 2, 3, 4, 5])

    def test_non_gfil_raises(self):
        with self.assertRaises(ValueError):
            dv.read_terrain_index(b"GBLK" + gfil(0, "lush.dml", 3, 1, 1, [0])[4:])


class TerrainBlockTest(unittest.TestCase):
    HEIGHTS = [float(i) + 0.25 for i in range(9)]  # size 2: 3 x 3

    def test_version_0_heights(self):
        block = dv.read_terrain_block(gblk(2, self.HEIGHTS))
        self.assertEqual(block.size, 2)
        self.assertEqual(list(block.heights_m), self.HEIGHTS)

    def test_stored_range_tolerance(self):
        lo, hi = min(self.HEIGHTS), max(self.HEIGHTS)
        for kw in ({"lowest": lo - 0.02}, {"highest": hi + 0.02}):
            with self.subTest(**kw), self.assertRaises(ValueError):
                dv.read_terrain_block(gblk(2, self.HEIGHTS, **kw))
        for kw in ({"lowest": lo - 0.009}, {"highest": hi + 0.009}):
            with self.subTest(**kw):
                self.assertEqual(dv.read_terrain_block(gblk(2, self.HEIGHTS, **kw)).size, 2)

    def test_unsupported_version_raises(self):
        with self.assertRaises(ValueError):
            dv.read_terrain_block(gblk(2, self.HEIGHTS, version=4))

    def test_non_square_raises(self):
        with self.assertRaises(ValueError):
            dv.read_terrain_block(gblk(2, self.HEIGHTS, size_y=3))


def itrs(names):
    block = b"".join(n.encode() + b"\0" for n in names)
    return b"ITRs" + b"\0" * 8 + struct.pack("<IIIII", 0, 0, 0, 0, len(block)) + block


def itr_geometry(lo, hi):
    return b"junk" + b"ITRGeometry" + b"\0" * 13 + struct.pack("<6f", *lo, *hi) + b"\0" * 16


class InteriorTest(unittest.TestCase):

    def test_dig_names_in_order(self):
        dis = itrs(["first-00.DIG", "skin.bmp", "second-01.dig"])
        self.assertEqual(list(dv.interior_dig_names(dis)), ["first-00.DIG", "second-01.dig"])

    def test_dig_names_missing_tag_raises(self):
        with self.assertRaises(ValueError):
            dv.interior_dig_names(b"XXXX" + itrs(["a.dig"])[4:])

    def test_dig_bounds(self):
        lo, hi = dv.dig_bounds(itr_geometry((-10.0, -5.0, 0.0), (10.0, 5.0, 44.0)))
        self.assertEqual(tuple(lo), (-10.0, -5.0, 0.0))
        self.assertEqual(tuple(hi), (10.0, 5.0, 44.0))

    def test_dig_bounds_degenerate_axis_raises(self):
        with self.assertRaises(ValueError):
            dv.dig_bounds(itr_geometry((-10.0, -5.0, 3.0), (10.0, 5.0, 3.0)))

    def test_dig_bounds_missing_tag_raises(self):
        with self.assertRaises(ValueError):
            dv.dig_bounds(b"junkITRGeometrx" + b"\0" * 40)


if __name__ == "__main__":
    unittest.main()
