# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

"""Solid shapes of classic Tribes interiors: decodes the solid/empty BSP of a Tribes 1 ITRGeometry
(.dig) or a Tribes 2 interior (.dif), voxelizes it, fills it to the outer shell a 6 m cube can
reach, and merges the shell into tight axis-aligned boxes in the interior's local frame (metres,
unscaled). Stdlib only; every function is pure."""
import math
import struct
from dataclasses import dataclass

VOXEL_PAD_CELLS = 8
SHELL_CELL_M = 2
SHELL_OPENING_M = 6
TIGHTEN_STEP_M = 0.25
MERGE_ORDERS = ((0, 1, 2), (0, 2, 1), (1, 0, 2), (1, 2, 0), (2, 0, 1), (2, 1, 0))

DIG_TAG = b"ITRGeometry"
DIG_VERSION = 7
DIG_EMPTY_LEAVES_BEFORE_SOLID = 43
DIG_FRONT_EPS = 1e-5
DIF_CONTAINER_VERSION = 44
DIF_FRONT_EPS = -1e-9
AXIS_PLANE_MIN_NORMAL = 0.9999
CONTACT_EPS_M = 1e-6
EMPTY_LEAF = -1
SOLID_LEAF = -2

_INVERT = bytes.maketrans(b"\x00\x01", b"\x01\x00")


@dataclass(frozen=True)
class InteriorBsp:
    """\\brief A decoded interior's solid/empty BSP in its local frame, metres.
    \\detail `low`, `high`: the interior's bounding box (3-tuples). `nodes`: tuple of
    (nx, ny, nz, d, front, back); node 0 is the root. A child >= 0 is a node index, -1 an empty
    leaf, -2 a solid leaf. A point p is in front of a node iff nx*px + ny*py + nz*pz + d >
    `front_eps`."""
    low: tuple
    high: tuple
    nodes: tuple
    front_eps: float


@dataclass
class VoxelGrid:
    """\\brief A box-aligned occupancy grid in an interior's local frame.
    \\detail `origin_m` (3 ints), `dims` (nx, ny, nz), `cell_m` (int), `cells` (bytearray of 0/1,
    length nx*ny*nz, index (k*ny + j)*nx + i). Cell (i, j, k) spans
    [origin + (i, j, k)*cell_m, origin + (i + 1, j + 1, k + 1)*cell_m)."""
    origin_m: tuple
    dims: tuple
    cell_m: int
    cells: bytearray


def _unpack(fmt, data, offset):
    """\\brief struct.unpack_from(fmt, data, offset).
    \\throws ValueError when offset is negative or the data is too short for the field."""
    if offset < 0 or offset + struct.calcsize(fmt) > len(data):
        raise ValueError("interior data too short: need {} bytes at {}, have {}".format(
            struct.calcsize(fmt), offset, len(data)))
    return struct.unpack_from(fmt, data, offset)


def dig_bsp(data):
    """\\brief The BSP of a Tribes 1 ITRGeometry (.dig) file's bytes.
    \\detail Little-endian. Let t be the offset of the first b"ITRGeometry". The u32 at t - 6
    holds the object size n in its low 31 bits; the object spans [t - 2, t - 2 + n). From
    b = t + 12: i32 version (must be 7), i32 build id, f32 texture scale, 3 f32 low, 3 f32 high,
    then 9 u32 counts: surfaces ns, nodes nn, solid leaves nsolid, empty leaves nempty, bit bytes
    nb, vertices nv, points np, texture points nt, planes npl. Then ns * 20 bytes, nn nodes of
    8 bytes (u16 plane, i16 front, i16 back, 2 pad), nsolid * 12, nempty * 44, nb, nv * 4,
    np * 12, nt * 8 bytes, npl planes of 16 bytes (f32 nx, ny, nz, d), i32 highest mip level,
    u32 flags; that end must equal t - 2 + n. A child c >= 0 is node c; c < 0 is leaf
    L = -c - 1, solid iff 43 <= L < 43 + nsolid, else empty. `front_eps` is 1e-5.
    \\throws ValueError when the tag is missing or t < 6, the version is not 7, the parsed end
    differs from the object end, nempty < 43, nn == 0, a node's plane or child node index is out
    of range, or the data is too short for any field read."""
    tag = data.find(DIG_TAG)
    if tag < 6:
        raise ValueError("no ITRGeometry object in .dig data")
    size = _unpack("<I", data, tag - 6)[0] & 0x7FFFFFFF
    object_end = tag - 2 + size
    base = tag + 12
    version = _unpack("<i", data, base)[0]
    if version != DIG_VERSION:
        raise ValueError("ITRGeometry version {}, expected {}".format(version, DIG_VERSION))
    low = _unpack("<3f", data, base + 12)
    high = _unpack("<3f", data, base + 24)
    ns, nn, nsolid, nempty, nb, nv, npt, nt, npl = _unpack("<9I", data, base + 36)
    if nempty < DIG_EMPTY_LEAVES_BEFORE_SOLID:
        raise ValueError("ITRGeometry has {} empty leaves, need at least {}".format(
            nempty, DIG_EMPTY_LEAVES_BEFORE_SOLID))
    if nn == 0:
        raise ValueError("ITRGeometry has no BSP nodes")
    offset = base + 72 + 20 * ns
    raw_nodes = [_unpack("<Hhh", data, offset + 8 * i) for i in range(nn)]
    offset += 8 * nn + 12 * nsolid + 44 * nempty + nb + 4 * nv + 12 * npt + 8 * nt
    planes = [_unpack("<4f", data, offset + 16 * i) for i in range(npl)]
    offset += 16 * npl
    _unpack("<iI", data, offset)
    offset += 8
    if offset != object_end:
        raise ValueError("ITRGeometry parse ends at {}, object ends at {}".format(
            offset, object_end))

    def child(code):
        if code >= 0:
            if code >= nn:
                raise ValueError("BSP child node {} out of range ({} nodes)".format(code, nn))
            return code
        leaf = -code - 1
        solid = DIG_EMPTY_LEAVES_BEFORE_SOLID <= leaf < DIG_EMPTY_LEAVES_BEFORE_SOLID + nsolid
        return SOLID_LEAF if solid else EMPTY_LEAF

    nodes = []
    for plane, front, back in raw_nodes:
        if plane >= npl:
            raise ValueError("BSP plane {} out of range ({} planes)".format(plane, npl))
        nx, ny, nz, d = planes[plane]
        nodes.append((nx, ny, nz, d, child(front), child(back)))
    return InteriorBsp(tuple(low), tuple(high), tuple(nodes), DIG_FRONT_EPS)


def dif_bsp(data):
    """\\brief The BSP of detail 0 of a Tribes 2 interior (.dif) file's bytes.
    \\detail Little-endian. u32 container version (44), u8 preview flag (0), u32 detail count
    (>= 1); from byte 9: u32 interior version (0), u32 detail level, u32 min pixels, 3 f32 low,
    3 f32 high, 4 f32 sphere, u8 alarm flag, u32 light-state count (no light-state entries
    follow it); then counted arrays, each a
    u32 count (bit 31 must be clear) followed by its entries: normals (3 f32), planes (i16 normal
    index, f32 d; 6 bytes), points (3 f32), point visibility (u8), texgen (8 f32), BSP nodes
    (u16 plane index, u16 front, u16 back), BSP solid leaves (6 bytes). A node's plane index has
    bit 15 set when flipped (low 15 bits index the planes); its plane is normals[normal index]
    with d, all four negated when flipped. A child with bit 15 set is a leaf, solid iff bit 14
    is set; otherwise a node index. `front_eps` is -1e-9 (a point on the plane is in front).
    Nothing after the solid leaves is read.
    \\throws ValueError when the container version is not 44, the preview flag is not 0, the
    detail count is 0, the interior version is not 0, a count has bit 31 set, there are no nodes,
    a plane, normal or child node index is out of range, or the data is too short for any field
    read."""
    version, preview, details = _unpack("<IBI", data, 0)
    if version != DIF_CONTAINER_VERSION:
        raise ValueError(".dif version {}, expected {}".format(version, DIF_CONTAINER_VERSION))
    if preview != 0:
        raise ValueError(".dif has a preview image (flag {}), unsupported".format(preview))
    if details == 0:
        raise ValueError(".dif has no detail level")
    interior_version = _unpack("<I", data, 9)[0]
    if interior_version != 0:
        raise ValueError(".dif interior version {}, expected 0".format(interior_version))
    low = _unpack("<3f", data, 21)
    high = _unpack("<3f", data, 33)
    cursor = [21 + 24 + 16 + 1 + 4]

    def array(entry_fmt):
        count = _unpack("<I", data, cursor[0])[0]
        if count & 0x80000000:
            raise ValueError(".dif array count at {} has bit 31 set".format(cursor[0]))
        cursor[0] += 4
        size = struct.calcsize(entry_fmt)
        entries = [_unpack(entry_fmt, data, cursor[0] + size * i) for i in range(count)]
        cursor[0] += size * count
        return entries

    normals = array("<3f")
    planes = array("<hf")
    array("<3f")
    array("<B")
    array("<8f")
    raw_nodes = array("<HHH")
    array("<6s")
    if not raw_nodes:
        raise ValueError(".dif has no BSP nodes")

    def child(code):
        if code & 0x8000:
            return SOLID_LEAF if code & 0x4000 else EMPTY_LEAF
        if code >= len(raw_nodes):
            raise ValueError("BSP child node {} out of range ({} nodes)".format(
                code, len(raw_nodes)))
        return code

    nodes = []
    for plane_index, front, back in raw_nodes:
        plane = plane_index & 0x7FFF
        if plane >= len(planes):
            raise ValueError("BSP plane {} out of range ({} planes)".format(plane, len(planes)))
        normal_index, d = planes[plane]
        if not 0 <= normal_index < len(normals):
            raise ValueError("plane normal {} out of range ({} normals)".format(
                normal_index, len(normals)))
        nx, ny, nz = normals[normal_index]
        if plane_index & 0x8000:
            nx, ny, nz, d = -nx, -ny, -nz, -d
        nodes.append((nx, ny, nz, d, child(front), child(back)))
    return InteriorBsp(tuple(low), tuple(high), tuple(nodes), DIF_FRONT_EPS)


def point_solid(bsp, p):
    """\\brief Whether local point p = (x, y, z) is solid.
    \\detail False outside [low, high] on any axis (bounds inclusive); otherwise descend from node
    0 by the front rule until a leaf; True iff that leaf is solid."""
    for axis in range(3):
        if not bsp.low[axis] <= p[axis] <= bsp.high[axis]:
            return False
    node = 0
    while node >= 0:
        nx, ny, nz, d, front, back = bsp.nodes[node]
        node = front if nx * p[0] + ny * p[1] + nz * p[2] + d > bsp.front_eps else back
    return node == SOLID_LEAF


def _classify(bsp, base, step, dims):
    """\\brief point_solid over the lattice base + (i, j, k) * step, i, j, k in [0, dims), as a
    bytearray indexed (k*ny + j)*nx + i.
    \\detail Points outside [low, high] are 0. Blocks of points descend the tree whole while
    they lie on one side of a node's plane and split in half along their longest axis otherwise."""
    nx_, ny_, nz_ = dims
    out = bytearray(nx_ * ny_ * nz_)
    ranges = []
    for axis in range(3):
        first = math.ceil((bsp.low[axis] - base[axis]) / step)
        last = math.floor((bsp.high[axis] - base[axis]) / step)
        while first > 0 and base[axis] + (first - 1) * step >= bsp.low[axis]:
            first -= 1
        while base[axis] + first * step < bsp.low[axis]:
            first += 1
        while base[axis] + (last + 1) * step <= bsp.high[axis]:
            last += 1
        while last >= first and base[axis] + last * step > bsp.high[axis]:
            last -= 1
        ranges.append((max(first, 0), min(last + 1, dims[axis])))
    eps = bsp.front_eps
    stack = [(0, ranges[0][0], ranges[0][1], ranges[1][0], ranges[1][1], ranges[2][0],
              ranges[2][1])]
    while stack:
        node, a0, a1, b0, b1, c0, c1 = stack.pop()
        if a0 >= a1 or b0 >= b1 or c0 >= c1:
            continue
        if node < 0:
            if node == SOLID_LEAF:
                ones = b"\x01" * (a1 - a0)
                for k in range(c0, c1):
                    for j in range(b0, b1):
                        row = (k * ny_ + j) * nx_
                        out[row + a0:row + a1] = ones
            continue
        qx, qy, qz, d, front, back = bsp.nodes[node]
        if a1 - a0 == 1 and b1 - b0 == 1 and c1 - c0 == 1:
            value = (qx * (base[0] + a0 * step) + qy * (base[1] + b0 * step)
                     + qz * (base[2] + c0 * step) + d)
            stack.append((front if value > eps else back, a0, a1, b0, b1, c0, c1))
            continue
        xs = (qx * (base[0] + a0 * step), qx * (base[0] + (a1 - 1) * step))
        ys = (qy * (base[1] + b0 * step), qy * (base[1] + (b1 - 1) * step))
        zs = (qz * (base[2] + c0 * step), qz * (base[2] + (c1 - 1) * step))
        lo = min(xs) + min(ys) + min(zs) + d
        hi = max(xs) + max(ys) + max(zs) + d
        if lo > eps:
            stack.append((front, a0, a1, b0, b1, c0, c1))
        elif hi <= eps:
            stack.append((back, a0, a1, b0, b1, c0, c1))
        else:
            sx, sy, sz = a1 - a0, b1 - b0, c1 - c0
            if sx >= sy and sx >= sz:
                m = (a0 + a1) // 2
                stack.append((node, a0, m, b0, b1, c0, c1))
                stack.append((node, m, a1, b0, b1, c0, c1))
            elif sy >= sz:
                m = (b0 + b1) // 2
                stack.append((node, a0, a1, b0, m, c0, c1))
                stack.append((node, a0, a1, m, b1, c0, c1))
            else:
                m = (c0 + c1) // 2
                stack.append((node, a0, a1, b0, b1, c0, m))
                stack.append((node, a0, a1, b0, b1, m, c1))
    return out


def _or_bytes(a, b):
    """\\brief The cellwise OR of two equal-length 0/1 bytearrays."""
    return bytearray((int.from_bytes(a, "little") | int.from_bytes(b, "little")).to_bytes(
        len(a), "little"))


def solid_cells(bsp):
    """\\brief The 1 m solid grid of an interior.
    \\detail origin = floor(low) - VOXEL_PAD_CELLS and dims = ceil(high) - floor(low) +
    2 * VOXEL_PAD_CELLS per axis, cell_m 1. A cell is 1 iff point_solid holds at any of its eight
    points origin + (i + a, j + b, k + c), a, b, c in {0.25, 0.75}."""
    origin = tuple(math.floor(bsp.low[axis]) - VOXEL_PAD_CELLS for axis in range(3))
    dims = tuple(math.ceil(bsp.high[axis]) - math.floor(bsp.low[axis]) + 2 * VOXEL_PAD_CELLS
                 for axis in range(3))
    cells = None
    for ox in (0.25, 0.75):
        for oy in (0.25, 0.75):
            for oz in (0.25, 0.75):
                part = _classify(bsp, (origin[0] + ox, origin[1] + oy, origin[2] + oz), 1, dims)
                cells = part if cells is None else _or_bytes(cells, part)
    return VoxelGrid(origin, dims, 1, cells)


def _lines(dims, axis):
    """\\brief (stride, length, start indices) of every grid line along `axis`."""
    nx_, ny_, nz_ = dims
    if axis == 0:
        return 1, nx_, [(k * ny_ + j) * nx_ for k in range(nz_) for j in range(ny_)]
    if axis == 1:
        return nx_, ny_, [k * ny_ * nx_ + i for k in range(nz_) for i in range(nx_)]
    return nx_ * ny_, nz_, [j * nx_ + i for j in range(ny_) for i in range(nx_)]


def _flood(passable, dims):
    """\\brief The passable cells 6-connected through passable cells to a passable cell of the
    grid's outer layer."""
    nx_, ny_, nz_ = dims
    total = len(passable)
    plane = nx_ * ny_
    seen = bytearray(total)
    stack = []
    for k in range(nz_):
        for j in range(ny_):
            row = (k * ny_ + j) * nx_
            border = k in (0, nz_ - 1) or j in (0, ny_ - 1)
            for c in (range(row, row + nx_) if border else (row, row + nx_ - 1)):
                if passable[c] and not seen[c]:
                    seen[c] = 1
                    stack.append(c)
    while stack:
        c = stack.pop()
        i = c % nx_
        j = (c // nx_) % ny_
        k = c // plane
        neighbours = []
        if i > 0:
            neighbours.append(c - 1)
        if i < nx_ - 1:
            neighbours.append(c + 1)
        if j > 0:
            neighbours.append(c - nx_)
        if j < ny_ - 1:
            neighbours.append(c + nx_)
        if k > 0:
            neighbours.append(c - plane)
        if k < nz_ - 1:
            neighbours.append(c + plane)
        for n in neighbours:
            if passable[n] and not seen[n]:
                seen[n] = 1
                stack.append(n)
    return seen


def _erode(mask, dims, m):
    """\\brief The anchors of `mask`: cells c whose cube [c, c + m) per axis holds only set cells,
    cells outside the grid counting as set."""
    current = mask
    for axis in range(3):
        stride, length, starts = _lines(dims, axis)
        result = bytearray(len(current))
        for start in starts:
            run = m
            c = start + (length - 1) * stride
            for _ in range(length):
                run = run + 1 if current[c] else 0
                if run >= m:
                    result[c] = 1
                c -= stride
        current = result
    return current


def _dilate(mask, dims, m):
    """\\brief The cells covered by the cube [a, a + m) of some set anchor a."""
    current = mask
    for axis in range(3):
        stride, length, starts = _lines(dims, axis)
        result = bytearray(len(current))
        for start in starts:
            last = -m
            c = start
            for t in range(length):
                if current[c]:
                    last = t
                if t - last < m:
                    result[c] = 1
                c += stride
        current = result
    return current


def outer_shell(grid, opening_cells):
    """\\brief `grid` with every empty cell filled that a cube of `opening_cells` cells cannot
    reach from outside.
    \\pre opening_cells >= 0; the grid's outer VOXEL_PAD_CELLS layers are empty and
    opening_cells <= VOXEL_PAD_CELLS. A violation is undefined.
    \\detail opening_cells == 0: an empty cell stays empty iff it is 6-connected through empty
    cells to an empty cell of the grid's outer layer. opening_cells = m > 0: an anchor is a cell c
    whose cube [c, c + m) per axis holds only empty cells (cells outside the grid count empty);
    reached anchors are those 6-connected through anchors to an anchor on the outer layer; an
    empty cell stays empty iff some reached anchor's cube contains it. Solid cells stay solid.
    Returns a new grid; the input is not modified."""
    empty = grid.cells.translate(_INVERT)
    if opening_cells == 0:
        reached = _flood(empty, grid.dims)
    else:
        anchors = _erode(empty, grid.dims, opening_cells)
        reached = _dilate(_flood(anchors, grid.dims), grid.dims, opening_cells)
    cells = _or_bytes(grid.cells, bytearray(reached).translate(_INVERT))
    return VoxelGrid(tuple(grid.origin_m), tuple(grid.dims), grid.cell_m, cells)


def coarsen(grid, factor):
    """\\brief A grid of cell_m * factor, same origin, dims ceil(dims / factor) per axis; a coarse
    cell is 1 iff any fine cell inside it is 1.
    \\pre factor >= 1 (integer). A violation is undefined."""
    nx_, ny_, _ = grid.dims
    dims = tuple((size + factor - 1) // factor for size in grid.dims)
    cells = bytearray(dims[0] * dims[1] * dims[2])
    index = grid.cells.find(1)
    while index != -1:
        i = index % nx_
        j = (index // nx_) % ny_
        k = index // (nx_ * ny_)
        cells[((k // factor) * dims[1] + j // factor) * dims[0] + i // factor] = 1
        index = grid.cells.find(1, index + 1)
    return VoxelGrid(tuple(grid.origin_m), dims, grid.cell_m * factor, cells)


def merge_boxes(grid, order=(0, 1, 2)):
    """\\brief Every 1 cell covered by exactly one box; boxes as cell ranges (i0, i1, j0, j1, k0,
    k1), half-open.
    \\pre order is a permutation of (0, 1, 2) (0 = i, 1 = j, 2 = k). A violation is undefined.
    \\detail order = (a, b, c). Greedy, deterministic: cells visited with axis c outermost, then
    b, axis a innermost, each ascending; at each 1 cell not yet covered, extend along +a over
    uncovered 1 cells, then along +b while the whole a-row is uncovered 1 cells, then along +c
    while the whole a-b slab is; mark covered; continue after the box's a end. Returns boxes in
    creation order; an all-0 grid gives []."""
    nx_, ny_, _ = grid.dims
    size = [grid.dims[axis] for axis in order]
    na, nb, nc = size
    strides = (1, nx_, nx_ * ny_)
    sa, sb, sc = (strides[axis] for axis in order)
    cells = bytearray(na * nb * nc)
    for c in range(nc):
        for b in range(nb):
            src = c * sc + b * sb
            row = (c * nb + b) * na
            if sa == 1:
                cells[row:row + na] = grid.cells[src:src + na]
            else:
                cells[row:row + na] = grid.cells[src:src + sa * na:sa]
    used = bytearray(len(cells))

    def free_row(c, b, a0, a1):
        row = (c * nb + b) * na
        return cells[row + a0:row + a1].count(0) == 0 and used[row + a0:row + a1].count(1) == 0

    boxes = []
    for c in range(nc):
        for b in range(nb):
            row = (c * nb + b) * na
            a = 0
            while a < na:
                if not cells[row + a] or used[row + a]:
                    a += 1
                    continue
                a1 = a + 1
                while a1 < na and cells[row + a1] and not used[row + a1]:
                    a1 += 1
                b1 = b + 1
                while b1 < nb and free_row(c, b1, a, a1):
                    b1 += 1
                c1 = c + 1
                while c1 < nc and all(free_row(c1, bb, a, a1) for bb in range(b, b1)):
                    c1 += 1
                ones = b"\x01" * (a1 - a)
                for cc in range(c, c1):
                    for bb in range(b, b1):
                        start = (cc * nb + bb) * na
                        used[start + a:start + a1] = ones
                ranges = [None, None, None]
                ranges[order[0]] = (a, a1)
                ranges[order[1]] = (b, b1)
                ranges[order[2]] = (c, c1)
                boxes.append((ranges[0][0], ranges[0][1], ranges[1][0], ranges[1][1],
                              ranges[2][0], ranges[2][1]))
                a = a1
    return boxes


def _lattice_range(low_m, high_m):
    """\\brief The half-open index range [n0, n1) of the tightening lattice points
    (n + 0.5) * TIGHTEN_STEP_M that lie in [low_m, high_m], coordinates relative to the raw
    grid's origin."""
    first = math.ceil(low_m / TIGHTEN_STEP_M - 0.5)
    last = math.floor(high_m / TIGHTEN_STEP_M - 0.5)
    return first, last + 1


class _ShellSolid:
    """\\brief The shell-solid test of interior_boxes on the tightening lattice: a lattice point is
    shell-solid when it lies in [low, high] and is point_solid or lies in a 1 m cell the shell
    filled."""

    def __init__(self, bsp, raw, shell):
        """\\brief Binds the BSP, its raw 1 m grid and the outer shell of that grid."""
        self.bsp = bsp
        self.raw = raw
        self.filled = (int.from_bytes(shell.cells, "little")
                       ^ int.from_bytes(raw.cells, "little")).to_bytes(len(raw.cells), "little")
        self.points_per_cell = int(round(raw.cell_m / TIGHTEN_STEP_M))
        self.inside = [_lattice_range(bsp.low[axis] - raw.origin_m[axis],
                                      bsp.high[axis] - raw.origin_m[axis]) for axis in range(3)]

    def any_in(self, ranges):
        """\\brief Whether any lattice point with indices in `ranges` ((n0, n1) per axis) is
        shell-solid."""
        ranges = [(max(ranges[axis][0], self.inside[axis][0]),
                   min(ranges[axis][1], self.inside[axis][1])) for axis in range(3)]
        if any(n0 >= n1 for n0, n1 in ranges):
            return False
        nx_, ny_, _ = self.raw.dims
        per = self.points_per_cell
        cell_ranges = [(n0 // per, (n1 - 1) // per + 1) for n0, n1 in ranges]
        for k in range(*cell_ranges[2]):
            for j in range(*cell_ranges[1]):
                row = (k * ny_ + j) * nx_
                if 1 in self.filled[row + cell_ranges[0][0]:row + cell_ranges[0][1]]:
                    return True
        base = tuple(self.raw.origin_m[axis] + (ranges[axis][0] + 0.5) * TIGHTEN_STEP_M
                     for axis in range(3))
        dims = tuple(n1 - n0 for n0, n1 in ranges)
        return 1 in _classify(self.bsp, base, TIGHTEN_STEP_M, dims)


def axis_planes(bsp):
    """\\brief Per axis, the sorted coordinates -d / n_axis of the BSP's node planes with
    |n_axis| >= AXIS_PLANE_MIN_NORMAL."""
    planes = [set(), set(), set()]
    for node in bsp.nodes:
        for axis in range(3):
            if abs(node[axis]) >= AXIS_PLANE_MIN_NORMAL:
                planes[axis].add(-node[3] / node[axis])
    return [sorted(values) for values in planes]


def _tighten(box, merged, solid, planes, origin, kept_faces):
    """\\brief The box (lo, hi lists, local metres) with its faces moved inward in the order -x,
    +x, -y, +y, -z, +z as interior_boxes describes; None when it holds no shell-solid lattice
    point.
    \\detail `merged` is the merged extent (lo, hi), which no face passes; `origin` is the raw
    grid's origin, the lattice's reference; a face (axis, side) in `kept_faces` stays where it
    is."""
    lo, hi = box
    half = TIGHTEN_STEP_M / 2.0
    whole = [_lattice_range(lo[a] - origin[a], hi[a] - origin[a]) for a in range(3)]
    if not solid.any_in(whole):
        return None
    for axis in range(3):
        for side in (0, 1):
            if (axis, side) in kept_faces:
                continue
            ranges = [_lattice_range(lo[a] - origin[a], hi[a] - origin[a]) for a in range(3)]
            n0, n1 = ranges[axis]
            layers = range(n0, n1) if side == 0 else range(n1 - 1, n0 - 1, -1)
            found = None
            for n in layers:
                layer_ranges = list(ranges)
                layer_ranges[axis] = (n, n + 1)
                if solid.any_in(layer_ranges):
                    found = n
                    break
            if found is None:
                return None
            layer = origin[axis] + (found + 0.5) * TIGHTEN_STEP_M
            face = layer - half if side == 0 else layer + half
            best = None
            for value in planes[axis]:
                if not merged[0][axis] <= value <= merged[1][axis]:
                    continue
                distance = abs(value - face)
                if distance < half and (best is None or distance < best[0]):
                    best = (distance, value)
            if best is not None:
                face = best[1]
            if side == 0:
                lo[axis] = face
            else:
                hi[axis] = face
    return lo, hi


def _touch(a, b):
    """\\brief Whether merged cell boxes a and b ((i0, i1, j0, j1, k0, k1)) touch by face
    contact: closed ranges meet on every axis and the open ranges overlap on at least two axes.
    Overlapping boxes never occur."""
    positive = 0
    for axis in range(3):
        a0, a1, b0, b1 = a[2 * axis], a[2 * axis + 1], b[2 * axis], b[2 * axis + 1]
        if a0 > b1 or b0 > a1:
            return False
        if a0 < b1 and b0 < a1:
            positive += 1
    return positive >= 2


def _boxes_touch(a, b, eps=CONTACT_EPS_M):
    """\\brief Whether local boxes a and b ((lo, hi) 3-tuples, metres) touch by face or edge
    contact: their closed extents meet within eps on every axis and their open extents overlap by
    more than eps on at least one axis."""
    positive = 0
    for axis in range(3):
        if a[0][axis] > b[1][axis] + eps or b[0][axis] > a[1][axis] + eps:
            return False
        if min(a[1][axis], b[1][axis]) - max(a[0][axis], b[0][axis]) > eps:
            positive += 1
    return positive >= 1


def main_group(boxes, eps=CONTACT_EPS_M):
    """\\brief (kept, dropped count): the local boxes of the connected group (face or edge contact:
    closed extents meeting within eps on every axis, open extents overlapping by more than eps on
    at least one) with the largest total volume, ties to the group holding the earliest box, in
    input order."""
    group = [-1] * len(boxes)
    groups = []
    for start in range(len(boxes)):
        if group[start] >= 0:
            continue
        group[start] = len(groups)
        members, stack = [], [start]
        while stack:
            current = stack.pop()
            members.append(current)
            for other in range(len(boxes)):
                if group[other] < 0 and _boxes_touch(boxes[current], boxes[other], eps):
                    group[other] = group[start]
                    stack.append(other)
        groups.append(members)
    if not groups:
        return [], 0

    def volume(members):
        return sum((boxes[m][1][0] - boxes[m][0][0]) * (boxes[m][1][1] - boxes[m][0][1])
                   * (boxes[m][1][2] - boxes[m][0][2]) for m in members)

    best = max(range(len(groups)), key=lambda g: (volume(groups[g]), -g))
    kept = [box for index, box in enumerate(boxes) if group[index] == best]
    return kept, len(boxes) - len(kept)


def _shared_faces(box, boxes):
    """\\brief The faces (axis, side 0 = low, 1 = high) of merged cell box `box` that lie on a
    face of another box of `boxes` with positive contact area."""
    faces = set()
    for other in boxes:
        if other is box or not _touch(box, other):
            continue
        for axis in range(3):
            if box[2 * axis] == other[2 * axis + 1]:
                faces.add((axis, 0))
            if box[2 * axis + 1] == other[2 * axis]:
                faces.add((axis, 1))
    return faces


@dataclass(frozen=True)
class InteriorShell:
    """\\brief An interior's BSP with its 1 m raw solid grid and its outer shell grid.
    \\detail raw = solid_cells(bsp); shell = outer_shell(raw, opening_m); same origin and dims."""
    bsp: InteriorBsp
    raw: VoxelGrid
    shell: VoxelGrid


def interior_shell(bsp, opening_m=SHELL_OPENING_M):
    """\\brief InteriorShell(bsp, solid_cells(bsp), outer_shell(solid_cells(bsp), opening_m)).
    \\pre as outer_shell (0 <= opening_m <= VOXEL_PAD_CELLS, integer). A violation is undefined."""
    raw = solid_cells(bsp)
    return InteriorShell(bsp, raw, outer_shell(raw, opening_m))


def shell_solid(sh, p):
    """\\brief Whether local point p = (x, y, z) is solid in the shell.
    \\detail False outside [low, high] on any axis (bounds inclusive); otherwise True iff
    point_solid(sh.bsp, p) or p's 1 m cell (floor of p - origin per axis) is filled: shell 1 and
    raw 0. This is the shell solid interior_shape tightens against."""
    bsp = sh.bsp
    for axis in range(3):
        if not bsp.low[axis] <= p[axis] <= bsp.high[axis]:
            return False
    if point_solid(bsp, p):
        return True
    nx_, ny_, nz_ = sh.raw.dims
    i, j, k = (math.floor(p[axis] - sh.raw.origin_m[axis]) for axis in range(3))
    if not (0 <= i < nx_ and 0 <= j < ny_ and 0 <= k < nz_):
        return False
    c = (k * ny_ + j) * nx_ + i
    return sh.shell.cells[c] == 1 and sh.raw.cells[c] == 0


def _merged_cells(sh, cell_m):
    """\\brief The best-of-six merge of coarsen(sh.shell, cell_m) as cell ranges: the order of
    MERGE_ORDERS with the fewest boxes, ties to the earliest."""
    coarse = coarsen(sh.shell, cell_m)
    best = None
    for order in MERGE_ORDERS:
        merged = merge_boxes(coarse, order)
        if best is None or len(merged) < len(best):
            best = merged
    return best


def _cell_box(sh, cell_box, cell_m):
    """\\brief The local metre box (lo, hi) of a merged cell range."""
    origin = sh.raw.origin_m
    i0, i1, j0, j1, k0, k1 = cell_box
    return ((origin[0] + i0 * cell_m, origin[1] + j0 * cell_m, origin[2] + k0 * cell_m),
            (origin[0] + i1 * cell_m, origin[1] + j1 * cell_m, origin[2] + k1 * cell_m))


def merged_boxes(sh, cell_m=SHELL_CELL_M):
    """\\brief The untightened best-of-six merge of coarsen(sh.shell, cell_m) as local boxes
    ((x0, y0, z0), (x1, y1, z1)), metres: cell range times cell_m plus the grid origin; the order
    of MERGE_ORDERS with the fewest boxes, ties to the earliest; boxes in merge order. The boxes
    tile the coarse shell without overlap.
    \\pre cell_m >= 1 (integer). A violation is undefined."""
    return [_cell_box(sh, cell_box, cell_m) for cell_box in _merged_cells(sh, cell_m)]


def _strict_ranges(box, origin):
    """\\brief Per axis, the index range [n0, n1) of the tightening lattice points strictly inside
    `box` ((lo, hi), local metres), relative to `origin`."""
    ranges = []
    for axis in range(3):
        n0 = math.floor((box[0][axis] - origin[axis]) / TIGHTEN_STEP_M - 0.5) + 1
        n1 = math.ceil((box[1][axis] - origin[axis]) / TIGHTEN_STEP_M - 0.5)
        ranges.append((n0, n1))
    return ranges


class _ExcludedSolid:
    """\\brief A lattice solid test that counts the points strictly inside any of a set of boxes
    as not solid."""

    def __init__(self, base, excluded, origin):
        """\\brief Binds the underlying test (an any_in object), the excluded boxes and the
        lattice origin."""
        self.base = base
        self.holes = [_strict_ranges(box, origin) for box in excluded]

    def any_in(self, ranges, first=0):
        """\\brief Whether any lattice point with indices in `ranges` outside every excluded
        interior from hole `first` on is solid by the underlying test."""
        if any(n0 >= n1 for n0, n1 in ranges):
            return False
        for index in range(first, len(self.holes)):
            hole = self.holes[index]
            if all(ranges[a][0] < hole[a][1] and hole[a][0] < ranges[a][1] for a in range(3)):
                rest = list(ranges)
                for axis in range(3):
                    n0, n1 = rest[axis]
                    h0, h1 = max(n0, hole[axis][0]), min(n1, hole[axis][1])
                    for part in ((n0, h0), (h1, n1)):
                        piece = list(rest)
                        piece[axis] = part
                        if self.any_in(piece, index + 1):
                            return True
                    rest[axis] = (h0, h1)
                return False
        return self.base.any_in(ranges)


def _lattice_solid(sh, excluded):
    """\\brief The lattice solid test of tighten_box: shell_solid on the tightening lattice, points
    strictly inside a box of `excluded` not solid."""
    solid = _ShellSolid(sh.bsp, sh.raw, sh.shell)
    if excluded:
        solid = _ExcludedSolid(solid, excluded, sh.raw.origin_m)
    return solid


def holds_solid(sh, box, excluded=()):
    """\\brief Whether `box` ((lo, hi), local metres, bounds inclusive) holds a lattice point
    sh.raw.origin_m + (n + 0.5) * TIGHTEN_STEP_M that is solid as tighten_box defines it
    (shell_solid, and strictly inside no box of `excluded`). tighten_box(sh, box, excluded) is
    None iff this is False."""
    origin = sh.raw.origin_m
    return _lattice_solid(sh, excluded).any_in(
        [_lattice_range(box[0][a] - origin[a], box[1][a] - origin[a]) for a in range(3)])


def tighten_box(sh, box, excluded=(), snaps=((), (), ()), kept_faces=()):
    """\\brief `box` ((lo, hi), local metres) tightened by interior_shape's face rule, or None when
    it holds no solid lattice point.
    \\detail A lattice point is solid when shell_solid holds there and it lies strictly inside no
    box of `excluded`. Faces in the order -x, +x, -y, +y, -z, +z, each against the current
    extent, on the lattice sh.raw.origin_m + (n + 0.5) * TIGHTEN_STEP_M: a face (axis, side 0 = low,
    1 = high) in `kept_faces` stays; any other face moves inward to half a step beyond the
    outermost lattice layer inside the box holding a solid point. It then moves to the nearest
    snap coordinate strictly within half a step of it, if any, never beyond the input extent. The
    snap coordinates per axis are the axis-aligned BSP planes (|n_axis| >= 0.9999, at
    -d / n_axis) plus snaps[axis]. The result never grows and never loses a solid lattice point.
    The result is not clipped to [low, high]. interior_shape(bsp) is the largest connected group
    of the boxes tighten_box(sh, m, kept_faces=faces of m shared with another merged box), each
    clipped to [low, high], for m in merged_boxes(sh), sh = interior_shell(bsp)."""
    solid = _lattice_solid(sh, excluded)
    planes = [sorted(set(values) | set(extra)) for values, extra in zip(axis_planes(sh.bsp), snaps)]
    tight = _tighten((list(box[0]), list(box[1])), (tuple(box[0]), tuple(box[1])), solid, planes,
                     sh.raw.origin_m, set(kept_faces))
    if tight is None:
        return None
    return tuple(tight[0]), tuple(tight[1])


def interior_boxes(bsp, cell_m=SHELL_CELL_M, opening_m=SHELL_OPENING_M):
    """\\brief The boxes of interior_shape(bsp, cell_m, opening_m), without the dropped count.
    \\pre as interior_shape."""
    return interior_shape(bsp, cell_m, opening_m)[0]


def interior_shape(bsp, cell_m=SHELL_CELL_M, opening_m=SHELL_OPENING_M):
    """\\brief (boxes, dropped): the interior's outer shell as tight local boxes
    ((x0, y0, z0), (x1, y1, z1)), metres, x0 < x1, y0 < y1, z0 < z1, and the number of tightened
    boxes dropped as detached fragments.
    \\pre cell_m >= 1 and opening_m >= 0 are integers, opening_m <= VOXEL_PAD_CELLS. A violation is
    undefined.
    \\detail sh = interior_shell(bsp, opening_m); coarse = coarsen(sh.shell,
    cell_m); the merge is merge_boxes(coarse, order) for the order of MERGE_ORDERS that gives the
    fewest boxes, ties to the earliest. The shell solid at point p is p lying in [low, high] and
    either point_solid(bsp, p) or p's 1 m cell being filled (shell 1, raw 0). Each box is then
    tightened, faces in the order -x, +x, -y, +y, -z, +z, each against the box's current extent.
    A face that lies on a face of another merged box with positive contact area stays at its
    merged position, so the seam is shared and no slit opens between the boxes; a box with no
    shell-solid lattice point at all is dropped before any face moves. On the lattice of points
    raw.origin + (n + 0.5) * TIGHTEN_STEP_M per axis, the face moves inward to half a step
    beyond the outermost lattice layer inside the box that holds a
    shell-solid point. It then moves to the nearest axis-aligned BSP plane coordinate (a node
    plane with |n_axis| >= 0.9999, at -d / n_axis) strictly within half a step of it, if any, but
    never beyond the merged extent. Last, each box is clipped to [low, high]; a box left empty on
    an axis by that clip is dropped. Of the tightened boxes only the connected group (boxes
    touching by face or edge contact within 1e-6 m, corner contact not counting) with the largest
    volume is kept, ties to the group holding the earliest box; every other group is dropped and
    counted in `dropped`. This removes the fragments of thin frames the 1 m sampling catches only
    in pieces (gate frames that float over a bridge deck); a detached part of an interior is
    dropped too. A box never grows and never loses a shell-solid lattice
    point, and every shell-solid lattice point of the kept group lies in some box (the merge
    count is an upper bound of the box count). Openings are kept at cell_m resolution only: a
    merged box keeps its coarse face where another part of the box reaches that face, so an
    opening narrower or lower than a cell_m step can be partly covered (a tunnel floor at 1.3 m
    under a box face at 2 m stays covered up to 2 m). Output order is merge order. A solid
    axis-aligned box BSP whose every extent is >= 0.5 m gives exactly ([(low, high)], 0)
    (float32 plane values)."""
    sh = interior_shell(bsp, opening_m)
    best = _merged_cells(sh, cell_m)
    solid = _ShellSolid(bsp, sh.raw, sh.shell)
    planes = axis_planes(bsp)
    origin = sh.raw.origin_m
    result = []
    for merged_box in best:
        merged_lo, merged_hi = (list(corner) for corner in _cell_box(sh, merged_box, cell_m))
        tight = _tighten((list(merged_lo), list(merged_hi)), (merged_lo, merged_hi), solid,
                         planes, origin, _shared_faces(merged_box, best))
        if tight is None:
            continue
        lo = tuple(max(tight[0][a], bsp.low[a]) for a in range(3))
        hi = tuple(min(tight[1][a], bsp.high[a]) for a in range(3))
        if any(lo[a] >= hi[a] for a in range(3)):
            continue
        result.append((lo, hi))
    return main_group(result)
