# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

"""Test support for the classic converters: writes valid Tribes 1 (.dig) and Tribes 2 (.dif)
interior bytes for a given BSP, in the layouts interior_solid.dig_bsp and dif_bsp read."""
import struct


def box_bsp_nodes(low, high):
    """\\brief The InteriorBsp nodes of the solid axis-aligned box [low, high]: six nodes, node i
    (i = 0..5) the plane of face i in the order -x, +x, -y, +y, -z, +z with its normal pointing
    out of the box (n·p + d > 0 outside); front child -1, back child i + 1 for i < 5 and -2 for
    i = 5.
    \\pre low < high per axis. A violation is undefined."""
    nodes = []
    for axis in range(3):
        for sign, value in ((-1.0, low[axis]), (1.0, high[axis])):
            normal = [0.0, 0.0, 0.0]
            normal[axis] = sign
            nodes.append((normal[0], normal[1], normal[2], -sign * value))
    return tuple(node + (-1, i + 1 if i < 5 else -2) for i, node in enumerate(nodes))


def dig_bytes(low, high, nodes):
    """\\brief A T1 .dig file whose dig_bsp gives `low`, `high` and `nodes` (float32-rounded).
    \\pre nodes as InteriorBsp.nodes, at least one; children -1, -2 or a valid node index.
    \\detail The bytes b"PERS", u32 object size, u16 11, b"ITRGeometry", one 0 byte, then the
    layout dig_bsp documents with version 7, one plane per node in node order, ns = nb = nv =
    np = nt = 0, nsolid 1, nempty 43; a solid child is written -44, an empty child -1."""
    def child(code):
        return {-1: -1, -2: -44}.get(code, code)

    body = struct.pack("<iif", 7, 0, 1.0) + struct.pack("<3f", *low) + struct.pack("<3f", *high)
    body += struct.pack("<9I", 0, len(nodes), 1, 43, 0, 0, 0, 0, len(nodes))
    for index, node in enumerate(nodes):
        body += struct.pack("<Hhh2x", index, child(node[4]), child(node[5]))
    body += bytes(12 * 1 + 44 * 43)
    for node in nodes:
        body += struct.pack("<4f", *node[:4])
    body += struct.pack("<iI", 0, 0)
    tail = b"ITRGeometry\x00" + body
    size = 2 + len(tail)
    return b"PERS" + struct.pack("<I", size) + struct.pack("<H", 11) + tail


def dif_bytes(low, high, nodes, version=44, preview=0, details=1):
    """\\brief A T2 .dif file whose dif_bsp gives `low`, `high` and `nodes` (float32-rounded) when
    version, preview and details are the defaults.
    \\pre nodes as dig_bytes.
    \\detail The layout dif_bsp documents with the given container fields, interior version 0,
    one normal and one unflipped plane per node in node order, zero points, visibility and
    texgen entries, solid child 0xC000, empty child 0x8000, solid-leaf count 0. The header is
    written whatever `details` is, so a details = 0 file is still long enough to reach that
    check."""
    def child(code):
        return {-1: 0x8000, -2: 0xC000}.get(code, code)

    data = struct.pack("<IBI", version, preview, details)
    data += struct.pack("<III", 0, 0, 0) + struct.pack("<3f", *low) + struct.pack("<3f", *high)
    data += struct.pack("<4f", 0.0, 0.0, 0.0, 0.0) + struct.pack("<BI", 0, 0)
    data += struct.pack("<I", len(nodes))
    for node in nodes:
        data += struct.pack("<3f", *node[:3])
    data += struct.pack("<I", len(nodes))
    for index, node in enumerate(nodes):
        data += struct.pack("<hf", index, node[3])
    data += struct.pack("<III", 0, 0, 0)
    data += struct.pack("<I", len(nodes))
    for index, node in enumerate(nodes):
        data += struct.pack("<HHH", index, child(node[4]), child(node[5]))
    data += struct.pack("<I", 0)
    return data
