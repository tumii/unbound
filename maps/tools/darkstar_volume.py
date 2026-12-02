# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# MIT License
#
# Copyright (c) 2025-2026 shadoh420
#
# Permission is hereby granted, free of charge, to any person obtaining a copy
# of this software and associated documentation files (the "Software"), to deal
# in the Software without restriction, including without limitation the rights
# to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
# copies of the Software, and to permit persons to whom the Software is
# furnished to do so, subject to the following conditions:
#
# The above copyright notice and this permission notice shall be included in all
# copies or substantial portions of the Software.
#
# THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
# IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
# FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
# AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
# LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
# OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
# SOFTWARE.
"""Decoders for DarkStar (Tribes 1) files: LZH streams, PVOL and zip volumes, GFIL terrain
indices (.dtf), GBLK terrain blocks (.dtb), ITRs interior shapes (.dis) and ITRGeometry (.dig)
bounds. Stdlib only."""
import pathlib
import struct
import zipfile
from dataclasses import dataclass

_LZH_POSITION_CODES = {3: (0, 0, 0), 4: (2, 4, 1), 5: (10, 17, 6), 6: (36, 47, 24),
                       7: (96, 119, 72), 8: (240, 255, 192)}


def lzh_expand(data, offset, length):
    """\\brief Expands one DarkStar LZH stream (LZHUF: 4096-byte window, 60-byte lookahead,
    adaptive Huffman, match threshold 2) starting at `data[offset]` until `length` bytes are produced.
    \\return (the `length` expanded bytes, the number of input bytes consumed); (b"", 0) for
    `length` 0.
    \\throws ValueError("Truncated LZH block") when the input ends first; ValueError on an
    invalid position code."""
    window_size, lookahead, threshold = 4096, 60, 2
    symbols = 256 - threshold + lookahead
    table = symbols * 2 - 1
    root = table - 1
    frequency = [1] * symbols + [0] * (table + 1 - symbols)
    child = [index + table for index in range(symbols)] + [0] * (table - symbols)
    parent = [0] * (table + symbols)
    for index in range(symbols):
        parent[index + table] = index
    leaf = 0
    for node in range(symbols, table):
        frequency[node] = frequency[leaf] + frequency[leaf + 1]
        child[node] = leaf
        parent[leaf] = parent[leaf + 1] = node
        leaf += 2
    frequency[table] = 0xffff
    parent[root] = 0
    state = {"position": offset, "buffer": 0, "bits": 0}

    def bit():
        while state["bits"] <= 8:
            state["buffer"] |= data[state["position"]] << (8 - state["bits"])
            state["position"] += 1
            state["bits"] += 8
        value = state["buffer"] >> 15
        state["buffer"] = (state["buffer"] << 1) & 0xffff
        state["bits"] -= 1
        return value

    def rebuild():
        count = 0
        for index in range(table):
            if child[index] >= table:
                frequency[count] = (frequency[index] + 1) // 2
                child[count] = child[index]
                count += 1
        leaf_ = 0
        for node_ in range(symbols, table):
            total = frequency[leaf_] + frequency[leaf_ + 1]
            insert = node_
            while insert > 0 and total < frequency[insert - 1]:
                insert -= 1
            frequency[insert + 1:node_ + 1] = frequency[insert:node_]
            child[insert + 1:node_ + 1] = child[insert:node_]
            frequency[insert] = total
            child[insert] = leaf_
            leaf_ += 2
        for node_ in range(table):
            parent[child[node_]] = node_
            if child[node_] < table:
                parent[child[node_] + 1] = node_

    output = bytearray()
    window = bytearray(b" " * window_size)
    write = window_size - lookahead
    try:
        while len(output) < length:
            node = child[root]
            while node < table:
                node = child[node + bit()]
            symbol = node - table
            if frequency[root] == 0x8000:
                rebuild()
            node = parent[symbol + table]
            while True:
                frequency[node] += 1
                value = frequency[node]
                swap = node + 1
                if value > frequency[swap]:
                    swap += 1
                    while value > frequency[swap]:
                        swap += 1
                    swap -= 1
                    frequency[node], frequency[swap] = frequency[swap], value
                    first, second = child[node], child[swap]
                    parent[first] = swap
                    if first < table:
                        parent[first + 1] = swap
                    child[swap] = first
                    parent[second] = node
                    if second < table:
                        parent[second + 1] = node
                    child[node] = second
                    node = swap
                node = parent[node]
                if not node:
                    break
            if symbol < 256:
                output.append(symbol)
                window[write] = symbol
                write = (write + 1) & (window_size - 1)
                continue
            code = 0
            for size in range(1, 9):
                code = (code << 1) | bit()
                low, high, base = _LZH_POSITION_CODES.get(size, (1, 0, 0))
                if low <= code <= high:
                    upper = code - base
                    break
            else:
                raise ValueError("Invalid LZH position code")
            for _ in range(6):
                upper = (upper << 1) | bit()
            read = write - upper - 1
            for index in range(symbol - 255 + threshold):
                if len(output) == length:
                    break
                value = window[(read + index) & (window_size - 1)]
                output.append(value)
                window[write] = value
                write = (write + 1) & (window_size - 1)
    except IndexError:
        raise ValueError("Truncated LZH block") from None
    return bytes(output), state["position"] - offset


def _read_volume_block(data, offset, size, compression):
    """\\brief The `size` bytes of one PVOL member stored at `data[offset]` with `compression`
    (0 stored, 1 run-length, 3 LZH).
    \\throws ValueError for any other compression code."""
    if compression == 0:
        if offset + size > len(data):
            raise ValueError("Truncated volume member")
        return data[offset:offset + size]
    if compression == 3:
        return lzh_expand(data, offset, size)[0]
    if compression != 1:
        raise ValueError("Unsupported volume compression {}".format(compression))
    output = bytearray()
    while len(output) < size:
        if offset >= len(data):
            raise ValueError("Truncated volume member")
        control = data[offset]
        count = control & 0x7f
        if control & 0x80:
            output += data[offset + 1:offset + 2] * count
            offset += 2
        else:
            output += data[offset + 1:offset + 1 + count]
            offset += 1 + count
    if len(output) < size:
        raise ValueError("Truncated volume member")
    return bytes(output[:size])


def open_volume(path):
    """\\brief The members of a zip or PVOL volume by lower-case file name (directories
    stripped), each a function that returns the member's bytes.
    \\detail PVOL: 'PVOL', u32 offset of the 'vols' name block (u32 size of the NUL-separated
    names, excluding the one pad byte that follows an odd size), then a 'voli' index (u32 size = 17 per name) of 17 bytes per name
    (8 skipped, u32 offset of a 'VBLK' block whose data starts 8 bytes later, u32 size (the expanded length for
    run-length and LZH members), u8 compression: 0 stored, 1 run-length (control byte, top bit set: repeat the next byte
    `control & 0x7f` times, else copy that many bytes), 3 LZH). The PVOL check happens at open;
    a bad compression code or a truncated member raises ValueError when the member is read.
    \\throws ValueError for any other layout or compression code."""
    if zipfile.is_zipfile(path):
        archive = zipfile.ZipFile(path)
        return {pathlib.PurePosixPath(entry.filename).name.lower(): (lambda e=entry: archive.read(e))
                for entry in archive.infolist() if not entry.is_dir()}
    data = pathlib.Path(path).read_bytes()
    if data[:4] != b"PVOL":
        raise ValueError("Unsupported volume {} (head {!r})".format(path, data[:8]))
    names_at = struct.unpack_from("<I", data, 4)[0]
    if data[names_at:names_at + 4] != b"vols":
        raise ValueError("Volume {} has no 'vols' name block".format(path))
    names_size = struct.unpack_from("<I", data, names_at + 4)[0]
    names = data[names_at + 8:names_at + 8 + names_size].split(b"\0")[:-1]
    index_at = names_at + 8 + names_size + (names_size & 1)
    if (data[index_at:index_at + 4] != b"voli"
            or struct.unpack_from("<I", data, index_at + 4)[0] != len(names) * 17):
        raise ValueError("Volume {} has no 'voli' index".format(path))
    members = {}
    for number, name in enumerate(names):
        offset, size, compression = struct.unpack_from("<IIB", data, index_at + 8 + number * 17 + 8)
        if data[offset:offset + 4] != b"VBLK":
            raise ValueError("Volume {} member {!r} has no 'VBLK'".format(path, name))
        members[name.decode("cp1252").lower()] = (
            lambda entry=(offset + 8, size, compression): _read_volume_block(data, *entry))
    return members


@dataclass(frozen=True)
class TerrainIndex:
    """\\brief A GFIL terrain index (.dtf): material list, square size and block map."""
    material_list: str
    unit_m: int
    columns: int
    rows: int
    block_map: tuple


def read_terrain_index(data):
    """\\brief Parses a GFIL terrain index (.dtf).
    \\detail i32 version at byte 8, i32 name length at 12, the material list name at 16; then
    i32 (skipped), detail count, scale (`unit_m` = 1 << scale); columns and rows 52 bytes after
    the name's end; the i32 block map (columns x rows) 60 bytes after the name's end, 64 for
    version 1.
    \\throws ValueError when the data does not start with b'GFIL'."""
    if data[:4] != b"GFIL":
        raise ValueError("Unsupported terrain index (head {!r})".format(data[:4]))
    version, length = struct.unpack_from("<ii", data, 8)
    name = data[16:16 + length].split(b"\0")[0].decode("ascii", "replace")
    _, _detail_count, scale = struct.unpack_from("<iii", data, 16 + length)
    columns, rows = struct.unpack_from("<ii", data, 16 + length + 52)
    offset = 16 + length + 60 + (4 if version == 1 else 0)
    block_map = struct.unpack_from("<{}i".format(columns * rows), data, offset)
    return TerrainIndex(material_list=name, unit_m=1 << scale, columns=columns, rows=rows,
                        block_map=tuple(block_map))


@dataclass(frozen=True)
class TerrainBlock:
    """\\brief A GBLK terrain block: `size` squares per side and (size + 1)^2 heights in metres,
    row-major, row = y index."""
    size: int
    heights_m: tuple


def read_terrain_block(data):
    """\\brief Parses a GBLK terrain block's heights (versions 0: raw floats, 5: LZH floats with
    a leading i32 expanded size).
    \\detail Header '<4sIi16siiffii': magic, size, version, name, detail, light scale, lowest,
    highest, size x, size y; heights start at byte 52.
    \\throws ValueError on another magic or version, size x != size y, a version-5 expanded size
    other than (size + 1)^2 * 4, or when the decoded min/max differ from the stored
    lowest/highest by more than 0.01 m."""
    (magic, _, version, _, _, _, lowest, highest, size_x,
     size_y) = struct.unpack_from("<4sIi16siiffii", data)
    if magic != b"GBLK" or version not in (0, 5) or size_x != size_y:
        raise ValueError("Unsupported terrain block (magic {!r} version {} size {}x{})".format(
            magic, version, size_x, size_y))
    offset = 52
    expected = (size_x + 1) ** 2 * 4
    if version == 0:
        raw = data[offset:offset + expected]
    else:
        if struct.unpack_from("<i", data, offset)[0] != expected:
            raise ValueError("Unexpected terrain block layout")
        raw = lzh_expand(data, offset + 4, expected)[0]
    if len(raw) != expected:
        raise ValueError("Truncated terrain block")
    values = struct.unpack("<{}f".format(expected // 4), raw)
    if abs(min(values) - lowest) > 0.01 or abs(max(values) - highest) > 0.01:
        raise ValueError("Decoded terrain heights do not match the block height range")
    return TerrainBlock(size=size_x, heights_m=values)


def interior_dig_names(dis):
    """\\brief The .dig file names an ITRs interior shape (.dis) lists, in file order (detail 0
    first).
    \\detail From byte 12: u32 n states (12 bytes each), u32 n lights (16 bytes each), two u32
    counted arrays of 4-byte entries, then u32 size of a NUL-separated name block; names ending
    in '.dig' (case-insensitive) are returned.
    \\throws ValueError when the data does not start with b'ITRs'."""
    if dis[:4] != b"ITRs":
        raise ValueError("Unsupported interior shape (head {!r})".format(dis[:4]))
    offset = 12
    for entry_bytes in (12, 16, 4, 4):
        count = struct.unpack_from("<I", dis, offset)[0]
        offset += 4 + entry_bytes * count
    size = struct.unpack_from("<I", dis, offset)[0]
    offset += 4
    names = [chunk.decode("latin1") for chunk in dis[offset:offset + size].split(b"\0") if chunk]
    return [name for name in names if name.lower().endswith(".dig")]


def dig_bounds(dig):
    """\\brief The (min, max) corners of an ITRGeometry (.dig) in the interior's local frame, m.
    \\detail Two little-endian float triples at tag + 11 + 1 + 4 + 4 + 4 bytes after b'ITRGeometry'.
    \\throws ValueError when the tag is missing or min >= max on some axis."""
    tag = dig.find(b"ITRGeometry")
    if tag < 0:
        raise ValueError("No ITRGeometry tag")
    base = tag + 11 + 1 + 4 + 4 + 4
    low = struct.unpack_from("<3f", dig, base)
    high = struct.unpack_from("<3f", dig, base + 12)
    if any(low[axis] >= high[axis] for axis in range(3)):
        raise ValueError("Degenerate ITRGeometry bounds {} .. {}".format(low, high))
    return low, high
