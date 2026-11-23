"""Generation-independent placement rules for converted classic maps: the manifest boxes and
wedges of a placed interior, upright or tilted, the manifest structures of a fitted interior
(boxes, tapered boxes, frustums, wedges), the world corners of a manifest structure, the drop of
structures buried under the terrain and its unification over copies of one interior file, flag
clearance through interiors, the floor a flag stands on, twin flags, the quarter-turn
orientation and the flag objectives, with or without pedestals. Stdlib only; every function is
pure."""
import copy
import math

FLAG_HEADROOM_MM = 3000.0
FLAG_STAND_DROP_MM = 1000.0
PEDESTAL_HALF_MM = (4000.0, 4000.0, 500.0)
FOOTPRINT_TOLERANCE_MM = 1.0
MIN_CLEARED_HEIGHT_MM = 500.0
BURIAL_STEP_MM = 1000.0
FLAG_FLOOR_BELOW_MM = 1000.0
FLAG_FLOOR_ABOVE_MM = 500.0
FLAG_STAND_RADIUS_MM = 1500.0
STAND_DISC_RINGS = 3
STAND_DISC_SAMPLES = 16
QUARTER_TURN_EPS_DEG = 1e-9
TWIN_FLAG_XY_M = 1.0
TWIN_FLAG_Z_M = 0.5


# ISSUE 26-11-19-12 Classic interiors as solid boxes play differently from the originals
def interior_box(position_m, yaw_rad, bounds_m, origin_m, scale=(1.0, 1.0, 1.0)):
    """\\brief One manifest box for a placed interior, local mm, ground_relative false.
    \\pre bounds_m = (min, max) with min < max per axis; scale components > 0.
    \\detail With S = scale applied per axis to the local bounds: half extents S(max - min)/2;
    centre position + Rz(yaw)·S(min + max)/2 (x, y), position.z + S_z(min.z + max.z)/2 (z),
    minus the map origin (x, y only); yaw_deg = degrees(yaw), omitted when 0. Rz turns
    counter-clockwise: a local +y offset at yaw pi/2 points to world -x. The caller turns its
    generation's rotation field into `yaw_rad`.
    \\return {"kind": "box", "center_mm": [x, y, z], "half_mm": [hx, hy, hz],
    "ground_relative": False} plus "yaw_deg" when yaw is nonzero."""
    low, high = bounds_m
    half = [scale[axis] * (high[axis] - low[axis]) / 2.0 for axis in range(3)]
    mid = [scale[axis] * (high[axis] + low[axis]) / 2.0 for axis in range(3)]
    cos_yaw, sin_yaw = math.cos(yaw_rad), math.sin(yaw_rad)
    cx = position_m[0] + cos_yaw * mid[0] - sin_yaw * mid[1] - origin_m[0]
    cy = position_m[1] + sin_yaw * mid[0] + cos_yaw * mid[1] - origin_m[1]
    cz = position_m[2] + mid[2]
    box = {
        "kind": "box",
        "center_mm": [cx * 1000.0, cy * 1000.0, cz * 1000.0],
        "half_mm": [value * 1000.0 for value in half],
        "ground_relative": False,
    }
    if yaw_rad != 0.0:
        box["yaw_deg"] = math.degrees(yaw_rad)
    return box


def place_interior_boxes(position_m, yaw_rad, local_boxes, origin_m, scale=(1.0, 1.0, 1.0)):
    """\\brief One manifest box per local box: [interior_box(position_m, yaw_rad, b, origin_m,
    scale) for b in local_boxes], same order.
    \\pre as interior_box, for every box."""
    return [interior_box(position_m, yaw_rad, bounds, origin_m, scale) for bounds in local_boxes]


_WEDGE_TURN_DEG = {(0, True): 0.0, (0, False): 180.0, (1, True): 90.0, (1, False): -90.0}
ANGLE_DECIMALS = 6


def _rotation(yaw_rad, pitch_rad, roll_rad):
    """\\brief R = Rz(yaw)·Ry(pitch)·Rx(roll) as rows, the engine's structureAxes rule."""
    cy, sy = math.cos(yaw_rad), math.sin(yaw_rad)
    cp, sp = math.cos(pitch_rad), math.sin(pitch_rad)
    cr, sr = math.cos(roll_rad), math.sin(roll_rad)
    return ((cy * cp, cy * sp * sr - sy * cr, cy * sp * cr + sy * sr),
            (sy * cp, sy * sp * sr + cy * cr, sy * sp * cr - cy * sr),
            (-sp, cp * sr, cp * cr))


def _apply(r, v):
    """\\brief The 3x3 matrix r (rows) times the 3-vector v."""
    return tuple(r[row][0] * v[0] + r[row][1] * v[1] + r[row][2] * v[2] for row in range(3))


def _matmul(a, b):
    """\\brief The product a·b of two 3x3 matrices given as rows."""
    return tuple(tuple(sum(a[i][k] * b[k][j] for k in range(3)) for j in range(3))
                 for i in range(3))


def _angles(r):
    """\\brief (yaw, pitch, roll) radians of rotation matrix r (rows) with r = Rz·Ry·Rx: yaw =
    atan2(r[1][0], r[0][0]), pitch = asin(-r[2][0]), roll = atan2(r[2][1], r[2][2])."""
    return (math.atan2(r[1][0], r[0][0]), math.asin(max(-1.0, min(1.0, -r[2][0]))),
            math.atan2(r[2][1], r[2][2]))


def _normalised_deg(value):
    """\\brief An angle in degrees mapped to (-180, 180]."""
    value = math.fmod(value, 360.0)
    if value <= -180.0:
        value += 360.0
    elif value > 180.0:
        value -= 360.0
    return value


def _wedge_local(wedge, scale):
    """\\brief (local centre, half extents, turn q in degrees) of a SlopeWedge scaled by `scale`:
    centre S * (footprint mid on (axis, other), mid z), half (S[axis]*(a1 - a0)/2,
    S[other]*(b1 - b0)/2, S_z*(z_hi - z_lo)/2), q by (axis, rises_positive).
    \\detail A wedge whose `down` attribute is true (absent = upward) is placed rolled 180 degrees
    about its wedge-local x: its flat face is on top and its sloped face descends toward
    wedge-local +x, so its high edge lies at wedge-local -x and q mirrors: q is looked up by
    (axis, rises_positive != down)."""
    other = 1 - wedge.axis
    mid = [0.0, 0.0, 0.0]
    mid[wedge.axis] = scale[wedge.axis] * (wedge.a0 + wedge.a1) / 2.0
    mid[other] = scale[other] * (wedge.b0 + wedge.b1) / 2.0
    mid[2] = scale[2] * (wedge.z_lo + wedge.z_hi) / 2.0
    half = (scale[wedge.axis] * (wedge.a1 - wedge.a0) / 2.0,
            scale[other] * (wedge.b1 - wedge.b0) / 2.0,
            scale[2] * (wedge.z_hi - wedge.z_lo) / 2.0)
    down = getattr(wedge, "down", False)
    return mid, half, _WEDGE_TURN_DEG[(wedge.axis, wedge.rises_positive != down)]


def place_interior_wedges(position_m, yaw_rad, wedges, origin_m, scale=(1.0, 1.0, 1.0)):
    """\\brief One manifest wedge per SlopeWedge, same order, interior turned about z only.
    \\pre as interior_box; every wedge as SlopeWedge documents (a0 < a1, b0 < b1, z_lo < z_hi);
    `down` is read with getattr (absent = upward).
    \\detail With S = scale, local centre m = S * (mid of footprint on axes (axis, other), mid z);
    centre = position + Rz(yaw)·m (x, y), position.z + m.z (z), minus the map origin (x, y),
    in mm. Half extents (wedge-local x along the slope): (S[axis]*(a1 - a0)/2,
    S[other]*(b1 - b0)/2, S_z*(z_hi - z_lo)/2) in mm. Turn q: 0 degrees for (axis 0,
    rises_positive), 180 for (0, not), 90 for (1, rises_positive), -90 for (1, not), so the
    wedge's high edge (wedge-local +x) lies at the slope's high end. yaw_deg = degrees(yaw_rad) +
    q, normalised to (-180, 180], omitted when 0. A downward wedge (`down` true) has the same
    centre and half extents, q looked up by (axis, not rises_positive), and additionally
    roll_deg 180.0 written after yaw_deg. Its world corners (structure_world_corners) are the
    column's four top corners (z_hi) plus the two bottom corners (z_lo) at the slope's low end
    (a0 along `axis` when rises_positive, else a1), spanning the whole width.
    \\return {"kind": "wedge", "center_mm", "half_mm", "ground_relative": False} plus
    "yaw_deg" and, for a downward wedge, "roll_deg"."""
    cos_yaw, sin_yaw = math.cos(yaw_rad), math.sin(yaw_rad)
    result = []
    for wedge in wedges:
        mid, half, turn = _wedge_local(wedge, scale)
        cx = position_m[0] + cos_yaw * mid[0] - sin_yaw * mid[1] - origin_m[0]
        cy = position_m[1] + sin_yaw * mid[0] + cos_yaw * mid[1] - origin_m[1]
        cz = position_m[2] + mid[2]
        structure = {
            "kind": "wedge",
            "center_mm": [cx * 1000.0, cy * 1000.0, cz * 1000.0],
            "half_mm": [value * 1000.0 for value in half],
            "ground_relative": False,
        }
        yaw_deg = _normalised_deg(math.degrees(yaw_rad) + turn)
        if yaw_deg != 0.0:
            structure["yaw_deg"] = yaw_deg
        if getattr(wedge, "down", False):
            structure["roll_deg"] = 180.0
        result.append(structure)
    return result


def _set_angles(structure, angles_rad):
    """\\brief Writes yaw_deg, pitch_deg and roll_deg rounded to ANGLE_DECIMALS decimals, each
    only when it does not round to 0."""
    for key, value in zip(("yaw_deg", "pitch_deg", "roll_deg"), angles_rad):
        rounded = round(math.degrees(value), ANGLE_DECIMALS)
        if rounded != 0.0:
            structure[key] = rounded


def place_tilted_interior(position_m, angles_rad, boxes, wedges, origin_m,
                          scale=(1.0, 1.0, 1.0)):
    """\\brief The manifest boxes, then wedges, of an interior turned by angles_rad = (yaw, pitch,
    roll) (R = Rz(yaw)·Ry(pitch)·Rx(roll), the engine's structureAxes rule).
    \\pre scale components > 0; |pitch| < pi/2; boxes as interior_box's bounds_m; wedges as
    place_interior_wedges.
    \\detail A box's centre is position + R·(S * local mid), minus the origin (x, y), in mm;
    half = S * local half in mm; its yaw/pitch/roll are the interior's. A wedge as in
    place_interior_wedges, with its centre turned by R and its orientation R·Rz(q)·Rx(roll),
    roll = pi for a downward wedge (`down` true) and 0 otherwise, decomposed as
    yaw = atan2(M[1][0], M[0][0]), pitch = asin(-M[2][0]), roll = atan2(M[2][1], M[2][2]).
    Angles are written as yaw_deg, pitch_deg, roll_deg rounded to 1e-6 degrees, each omitted
    when it rounds to 0. Every structure's world corners (structure_world_corners) equal
    position - origin + R·(S * local corners) to 1e-6 mm, up to the effect of the angle rounding.
    \\return box dicts {"kind": "box", "center_mm", "half_mm", "ground_relative": False} and
    wedge dicts of kind "wedge", each plus its angle keys."""
    r = _rotation(*angles_rad)

    def centre(mid):
        turned = _apply(r, mid)
        return [(position_m[0] + turned[0] - origin_m[0]) * 1000.0,
                (position_m[1] + turned[1] - origin_m[1]) * 1000.0,
                (position_m[2] + turned[2]) * 1000.0]

    result = []
    for low, high in boxes:
        mid = [scale[axis] * (high[axis] + low[axis]) / 2.0 for axis in range(3)]
        structure = {
            "kind": "box",
            "center_mm": centre(mid),
            "half_mm": [scale[axis] * (high[axis] - low[axis]) / 2.0 * 1000.0
                        for axis in range(3)],
            "ground_relative": False,
        }
        _set_angles(structure, angles_rad)
        result.append(structure)
    for wedge in wedges:
        mid, half, turn = _wedge_local(wedge, scale)
        structure = {
            "kind": "wedge",
            "center_mm": centre(mid),
            "half_mm": [value * 1000.0 for value in half],
            "ground_relative": False,
        }
        roll = math.pi if getattr(wedge, "down", False) else 0.0
        _set_angles(structure, _angles(_matmul(r, _rotation(math.radians(turn), 0.0, roll))))
        result.append(structure)
    return result


def is_tilted(structure):
    """\\brief Whether a manifest structure dict has a non-zero pitch_deg or roll_deg (absent =
    0)."""
    return structure.get("pitch_deg", 0.0) != 0.0 or structure.get("roll_deg", 0.0) != 0.0


def structure_world_corners(s):
    """\\brief The world corners (mm) of a manifest box (8) or wedge (6) dict, in
    structureCorners order (bottom face (-hx, -hy), (hx, -hy), (hx, hy), (-hx, hy) at z = -hz,
    then a box's top face in the same order at +hz, or a wedge's (hx, -hy, hz), (hx, hy, hz)),
    turned by R from its yaw_deg/pitch_deg/roll_deg (absent = 0) and moved to center_mm.
    \\pre s has kind "box" or "wedge", center_mm and half_mm.
    \\detail A box with "top_inset_mm" [neg_x, pos_x, neg_y, pos_y] (a tapered box) has its top
    corners at (-hx + neg_x, -hy + neg_y), (hx - pos_x, -hy + neg_y), (hx - pos_x, hy - pos_y),
    (-hx + neg_x, hy - pos_y) (negative insets: an overhanging top)."""
    hx, hy, hz = s["half_mm"]
    local = [(-hx, -hy, -hz), (hx, -hy, -hz), (hx, hy, -hz), (-hx, hy, -hz)]
    if s["kind"] == "wedge":
        local += [(hx, -hy, hz), (hx, hy, hz)]
    else:
        n_x, p_x, n_y, p_y = s.get("top_inset_mm", (0.0, 0.0, 0.0, 0.0))
        local += [(-hx + n_x, -hy + n_y, hz), (hx - p_x, -hy + n_y, hz), (hx - p_x, hy - p_y, hz),
                  (-hx + n_x, hy - p_y, hz)]
    r = _rotation(math.radians(s.get("yaw_deg", 0.0)), math.radians(s.get("pitch_deg", 0.0)),
                  math.radians(s.get("roll_deg", 0.0)))
    center = s["center_mm"]
    return [tuple(center[axis] + turned[axis] for axis in range(3))
            for turned in (_apply(r, corner) for corner in local)]


def _corner_rectangle(structure):
    """\\brief (x0, y0, x1, y1): the axis-aligned rectangle around the (x, y) of a structure's
    world corners."""
    corners = structure_world_corners(structure)
    xs = [corner[0] for corner in corners]
    ys = [corner[1] for corner in corners]
    return min(xs), min(ys), max(xs), max(ys)


def _lattice(half_mm, step_mm):
    """\\brief The offsets -half + n*step for n >= 0 while < half, then +half."""
    values = []
    value = -half_mm
    n = 0
    while value < half_mm:
        values.append(value)
        n += 1
        value = -half_mm + n * step_mm
    values.append(half_mm)
    return values


def _hull_half(structure):
    """\\brief The half extents (hx, hy, hz) of an untilted box or wedge's footprint hull: its
    half_mm, x and y widened by max(0, -min(neg, pos)) of a tapered box's top insets on that
    axis."""
    hx, hy, hz = structure["half_mm"]
    if "top_inset_mm" in structure:
        n_x, p_x, n_y, p_y = structure["top_inset_mm"]
        hx += max(0.0, -min(n_x, p_x))
        hy += max(0.0, -min(n_y, p_y))
    return hx, hy, hz


def drop_buried(boxes, height_mm, step_mm=BURIAL_STEP_MM):
    """\\brief The structures whose top lies above the terrain somewhere on their footprint, in
    order.
    \\pre boxes as clear_flags takes them; height_mm(x_mm, y_mm) gives the terrain height at the
    boxes' local mm; step_mm > 0.
    \\detail An untilted box or wedge (no non-zero pitch_deg or roll_deg) uses its box hull: the
    yawed footprint is sampled on the box-local lattice u in {-hx + n*step_mm for n >= 0 while
    < hx} plus u = +hx, v likewise with hy, mapped to (x, y) by the yaw about its centre, and its
    top is cz + hz. An untilted tapered box ("top_inset_mm" [neg_x, pos_x, neg_y, pos_y]) does the
    same with the half extents hx + max(0, -min(neg_x, pos_x)) and hy + max(0, -min(neg_y,
    pos_y)) (widened by an overhanging top). A frustum ("bottom_radius_mm", "top_radius_mm",
    "half_height_mm", never tilted) uses the axis-aligned square of half side max(bottom radius,
    top radius) about its centre, sampled likewise, and its top is cz + half_height_mm. A tilted
    structure's top is the highest z of structure_world_corners (top insets applied), and its
    footprint is the axis-aligned rectangle around their (x, y), sampled on the same lattice rule
    with u, v along x and y about the rectangle's centre. A structure is kept iff its top > min
    over those samples of height_mm. A structure whose top equals the minimum is dropped. Pure;
    the kept structures are the input objects."""
    kept = []
    for box in boxes:
        if box.get("kind") == "frustum":
            cx, cy, cz = box["center_mm"]
            hx = hy = max(box["bottom_radius_mm"], box["top_radius_mm"])
            top = cz + box["half_height_mm"]
            cos_yaw, sin_yaw = 1.0, 0.0
        elif is_tilted(box):
            x0, y0, x1, y1 = _corner_rectangle(box)
            cx, cy = (x0 + x1) / 2.0, (y0 + y1) / 2.0
            hx, hy = (x1 - x0) / 2.0, (y1 - y0) / 2.0
            top = max(corner[2] for corner in structure_world_corners(box))
            cos_yaw, sin_yaw = 1.0, 0.0
        else:
            cx, cy, cz = box["center_mm"]
            hx, hy, hz = _hull_half(box)
            top = cz + hz
            yaw = math.radians(box.get("yaw_deg", 0.0))
            cos_yaw, sin_yaw = math.cos(yaw), math.sin(yaw)
        lowest = min(height_mm(cx + cos_yaw * u - sin_yaw * v, cy + sin_yaw * u + cos_yaw * v)
                     for u in _lattice(hx, step_mm) for v in _lattice(hy, step_mm))
        if top > lowest:
            kept.append(box)
    return kept


def _footprint_holds(box, x_mm, y_mm):
    """\\brief True when (x, y) lies in the box's yawed footprint, FOOTPRINT_TOLERANCE_MM
    tolerance."""
    cx, cy, _ = box["center_mm"]
    hx, hy, _ = box["half_mm"]
    yaw = math.radians(box.get("yaw_deg", 0.0))
    dx, dy = x_mm - cx, y_mm - cy
    u = math.cos(yaw) * dx + math.sin(yaw) * dy
    v = -math.sin(yaw) * dx + math.cos(yaw) * dy
    return abs(u) <= hx + FOOTPRINT_TOLERANCE_MM and abs(v) <= hy + FOOTPRINT_TOLERANCE_MM


def clear_flags(boxes, flags_mm, min_height_mm=0.0):
    """\\brief Clips or drops every untilted box, and drops every wedge and tilted structure, whose
    footprint holds a flag's (x, y); structures elsewhere are returned unchanged and in order.
    Pure (inputs are not modified).
    \\pre flags_mm: (team, x, y, z) in the boxes' local mm; boxes absolute (ground_relative false),
    each a dict with "center_mm" [x, y, z] and "half_mm" [hx, hy, hz] and an optional "yaw_deg"
    (absent = 0), as interior_box returns; other keys are copied unchanged.
    \\throws KeyError when a box lacks "center_mm" or "half_mm" (with at least one flag given).
    \\detail For each flag F in turn and each box whose yawed footprint contains F's (x, y) within
    1 mm: when the box's bottom < F.z its top becomes min(top, F.z - FLAG_STAND_DROP_MM), and the
    box is dropped when its top is then <= its bottom; otherwise, when its bottom <
    F.z + FLAG_HEADROOM_MM, its bottom becomes F.z + FLAG_HEADROOM_MM, and the box is dropped when
    its bottom is then >= its top. Boxes keep their x/y centre, footprint and yaw. Additionally, a
    box whose top or bottom this function moved is dropped when its remaining height
    (top - bottom) is < min_height_mm; boxes it did not move are never dropped by that rule.
    min_height_mm = 0 drops boxes only by the two rules above. The clip rules apply to untilted
    boxes only: a wedge, or a structure with a non-zero pitch_deg or roll_deg, whose footprint
    holds a flag's (x, y) within FOOTPRINT_TOLERANCE_MM is dropped, never clipped, whatever its
    height. The footprint is the yawed rectangle for an untilted wedge, and the axis-aligned
    rectangle around the (x, y) of structure_world_corners for a tilted structure."""
    result = [copy.deepcopy(box) for box in boxes]
    moved = set()
    for _team, fx, fy, fz in flags_mm:
        kept = []
        for box in result:
            if is_tilted(box):
                x0, y0, x1, y1 = _corner_rectangle(box)
                tolerance = FOOTPRINT_TOLERANCE_MM
                if not (x0 - tolerance <= fx <= x1 + tolerance
                        and y0 - tolerance <= fy <= y1 + tolerance):
                    kept.append(box)
                continue
            if not _footprint_holds(box, fx, fy):
                kept.append(box)
                continue
            if box.get("kind") == "wedge":
                continue
            cz, hz = box["center_mm"][2], box["half_mm"][2]
            bottom, top = cz - hz, cz + hz
            if bottom < fz:
                top = min(top, fz - FLAG_STAND_DROP_MM)
                if top <= bottom:
                    continue
            elif bottom < fz + FLAG_HEADROOM_MM:
                bottom = fz + FLAG_HEADROOM_MM
                if bottom >= top:
                    continue
            if (bottom, top) != (cz - hz, cz + hz):
                moved.add(id(box))
                box["center_mm"][2] = (bottom + top) / 2.0
                box["half_mm"][2] = (top - bottom) / 2.0
            kept.append(box)
        result = kept
    return [box for box in result
            if id(box) not in moved or box["half_mm"][2] * 2.0 >= min_height_mm]


def quarter_turns(flags):
    """\\brief k = argmax over (dy, dx, -dy, -dx) of flag2 - flag1, ties to the lower k.
    \\pre flags holds (team, x, y, ...) tuples with exactly one for team 1 and one for team 2."""
    by_team = {flag[0]: flag for flag in flags}
    dx = by_team[2][1] - by_team[1][1]
    dy = by_team[2][2] - by_team[1][2]
    candidates = (dy, dx, -dy, -dx)
    return max(range(4), key=lambda k: (candidates[k], -k))


def flag_objectives_and_pedestals(flags_mm):
    """\\brief One absolute flag_stand objective per team at (x, y, z) and one absolute pedestal
    box per flag, centre (x, y, z - 500), half (4000, 4000, 500), sorted by team.
    \\pre flags_mm: (team, x, y, z) in local mm.
    \\return (objectives, pedestals): each objective {"kind": "flag_stand", "team", "position_mm":
    [x, y, z], "ground_relative": False}; each pedestal {"kind": "box", "center_mm", "half_mm",
    "ground_relative": False}."""
    objectives = []
    pedestals = []
    for team, x, y, z in sorted(flags_mm, key=lambda flag: flag[0]):
        objectives.append({
            "kind": "flag_stand",
            "team": team,
            "position_mm": [x, y, z],
            "ground_relative": False,
        })
        pedestals.append({
            "kind": "box",
            "center_mm": [x, y, z - PEDESTAL_HALF_MM[2]],
            "half_mm": list(PEDESTAL_HALF_MM),
            "ground_relative": False,
        })
    return objectives, pedestals


def place_fitted(position_m, angles_rad, pieces, origin_m, scale=(1.0, 1.0, 1.0)):
    """\\brief One manifest structure per fitted piece, same order, absolute (ground_relative
    false).
    \\pre scale components > 0; a frustum piece only with zero pitch and roll; |pitch| < pi/2;
    pieces as interior_fit.FitPiece (read through the attributes kind, centre, half, yaw_deg,
    top_inset, bottom_radius, top_radius); S_x == S_y unless every box, tapered box and wedge
    piece has a yaw_deg that is a multiple of 90 degrees and no piece is a frustum (a scale that
    differs across x and y cannot be written for other pieces; it is then undefined).
    \\detail angles_rad = (yaw, pitch, roll), R = Rz(yaw)·Ry(pitch)·Rx(roll) (the engine's
    structureAxes rule), S = scale per axis. centre_mm = (position + R·(S * piece.centre) - origin
    (x, y only)) * 1000. The piece's u axis is local x and v local y when its yaw_deg is an even
    multiple of 90 degrees, and swapped (u along local y, v along local x) at an odd multiple, so
    (s_u, s_v) = (S_x, S_y), else (S_y, S_x) at an odd quarter turn (within 1e-9 degrees). box
    and tapered: {"kind": "box", "center_mm", "half_mm": [s_u * half_u, s_v * half_v, S_z *
    half_z] * 1000, "ground_relative": False} with the orientation R·Rz(piece.yaw_deg) written as
    yaw_deg, pitch_deg, roll_deg (decomposed and rounded as place_tilted_interior does, each
    omitted when it rounds to 0 at 1e-6 degrees); a tapered piece adds "top_inset_mm" = [neg_u,
    pos_u, neg_v, pos_v] with u scaled by s_u and v by s_v, * 1000. wedge: {"kind": "wedge", ...}
    likewise (without insets). frustum: {"kind": "frustum", "center_mm", "bottom_radius_mm": S_x
    * bottom_radius * 1000, "top_radius_mm": S_x * top_radius * 1000, "half_height_mm": S_z *
    half[2] * 1000, "ground_relative": False}, no angle keys. Under the precondition every box or
    wedge's world corners (structure_world_corners) equal position - origin + R·(S * local
    corners) to 1e-6 mm, up to the angle rounding."""
    r = _rotation(*angles_rad)
    result = []
    for piece in pieces:
        turned = _apply(r, [scale[axis] * piece.centre[axis] for axis in range(3)])
        centre = [(position_m[0] + turned[0] - origin_m[0]) * 1000.0,
                  (position_m[1] + turned[1] - origin_m[1]) * 1000.0,
                  (position_m[2] + turned[2]) * 1000.0]
        if piece.kind == "frustum":
            result.append({
                "kind": "frustum",
                "center_mm": centre,
                "bottom_radius_mm": scale[0] * piece.bottom_radius * 1000.0,
                "top_radius_mm": scale[0] * piece.top_radius * 1000.0,
                "half_height_mm": scale[2] * piece.half[2] * 1000.0,
                "ground_relative": False,
            })
            continue
        quarter = round(piece.yaw_deg / 90.0)
        odd = quarter % 2 == 1 and abs(piece.yaw_deg - 90.0 * quarter) <= QUARTER_TURN_EPS_DEG
        s_u, s_v = (scale[1], scale[0]) if odd else (scale[0], scale[1])
        structure = {
            "kind": "wedge" if piece.kind == "wedge" else "box",
            "center_mm": centre,
            "half_mm": [s_u * piece.half[0] * 1000.0, s_v * piece.half[1] * 1000.0,
                        scale[2] * piece.half[2] * 1000.0],
            "ground_relative": False,
        }
        _set_angles(structure,
                    _angles(_matmul(r, _rotation(math.radians(piece.yaw_deg), 0.0, 0.0))))
        if piece.kind == "tapered":
            n_u, p_u, n_v, p_v = piece.top_inset
            structure["top_inset_mm"] = [s_u * n_u * 1000.0, s_u * p_u * 1000.0,
                                         s_v * n_v * 1000.0, s_v * p_v * 1000.0]
        result.append(structure)
    return result


def unify_burial(placed, kept):
    """\\brief The structures of `placed` whose ("_file", "_piece") pair occurs in `kept`, in
    `placed` order.
    \\pre every structure of both lists carries "_file" (interior file key) and "_piece" (int).
    \\detail So a piece is kept on every copy of its file when drop_buried kept it on any copy, and
    two copies of one file always carry the same pieces. Pure; returns the input objects."""
    pairs = {(structure["_file"], structure["_piece"]) for structure in kept}
    return [structure for structure in placed
            if (structure["_file"], structure["_piece"]) in pairs]


def _top_holds(structure, x_mm, y_mm):
    """\\brief Whether (x, y) lies in an untilted box's top rectangle (its yawed footprint shrunk by
    its top insets, absent = 0) within FOOTPRINT_TOLERANCE_MM."""
    cx, cy, _ = structure["center_mm"]
    hx, hy, _ = structure["half_mm"]
    n_x, p_x, n_y, p_y = structure.get("top_inset_mm", (0.0, 0.0, 0.0, 0.0))
    yaw = math.radians(structure.get("yaw_deg", 0.0))
    dx, dy = x_mm - cx, y_mm - cy
    u = math.cos(yaw) * dx + math.sin(yaw) * dy
    v = -math.sin(yaw) * dx + math.cos(yaw) * dy
    tolerance = FOOTPRINT_TOLERANCE_MM
    return (-hx + n_x - tolerance <= u <= hx - p_x + tolerance
            and -hy + n_y - tolerance <= v <= hy - p_y + tolerance)


def _floor_top(structure, x_mm, y_mm):
    """\\brief The top z (mm) of a floor candidate whose top face holds (x, y) within
    FOOTPRINT_TOLERANCE_MM, else None: an untilted box (tapered or not) by its top rectangle (the
    footprint shrunk by its top insets, yaw applied), a frustum by its top disc (top_radius_mm
    about its centre). Wedges and tilted structures are never floors."""
    kind = structure.get("kind")
    if kind == "frustum":
        cx, cy, cz = structure["center_mm"]
        if math.hypot(x_mm - cx, y_mm - cy) > structure["top_radius_mm"] + FOOTPRINT_TOLERANCE_MM:
            return None
        return cz + structure["half_height_mm"]
    if kind == "box" and not is_tilted(structure) and _top_holds(structure, x_mm, y_mm):
        return structure["center_mm"][2] + structure["half_mm"][2]
    return None


def stand_disc_samples(x_mm, y_mm):
    """\\brief The sample points (mm) of a flag stand disc about (x, y): the centre, then
    STAND_DISC_SAMPLES points on each circle of radius FLAG_STAND_RADIUS_MM * k / STAND_DISC_RINGS,
    k = 1 .. STAND_DISC_RINGS, at angles 2 pi j / STAND_DISC_SAMPLES."""
    points = [(x_mm, y_mm)]
    for k in range(1, STAND_DISC_RINGS + 1):
        r = FLAG_STAND_RADIUS_MM * k / STAND_DISC_RINGS
        for j in range(STAND_DISC_SAMPLES):
            a = 2.0 * math.pi * j / STAND_DISC_SAMPLES
            points.append((x_mm + r * math.cos(a), y_mm + r * math.sin(a)))
    return points


def flag_floor(structures, terrain_mm, flag_mm, below_mm=FLAG_FLOOR_BELOW_MM):
    """\\brief (floor z, floor structure) for a flag at flag_mm = (x, y, z) (local mm): the highest
    surface within [z - below_mm, z + FLAG_FLOOR_ABOVE_MM] (bounds inclusive) that
    carries the whole flag stand disc, and the structure dict holding the flag's (x, y) at that
    height (None for the terrain); None when there is no such surface.
    \\detail Structure candidates: the top heights of the floor candidates (untilted boxes, tapered
    or not, by their top rectangle; frustums by their top disc; within FOOTPRINT_TOLERANCE_MM)
    that hold the flag's (x, y). A height h carries the disc when every point of
    stand_disc_samples(x, y) lies on the top face of some floor candidate whose top is within
    FOOTPRINT_TOLERANCE_MM of h (pieces of one floor meeting under the disc count together). So
    a block narrower than the disc (a crate or a pedestal-like piece under the flag) is never the
    floor; clear_flag_headroom then drops it from the column. The terrain height terrain_mm(x, y)
    always carries the disc. Wedges and tilted structures are never floors. Of the heights that
    carry the disc the highest wins; the structure returned is the earliest candidate holding
    (x, y) at that height, and a structure height wins a tie with the terrain. below_mm defaults
    to FLAG_FLOOR_BELOW_MM (1000 mm) for T1 and T2; ta_to_source passes 1500.
    \\pre below_mm >= 0."""
    x, y, z = flag_mm
    low, high = z - below_mm, z + FLAG_FLOOR_ABOVE_MM
    holders = []
    for structure in structures:
        top = _floor_top(structure, x, y)
        if top is not None and low <= top <= high:
            holders.append((top, structure))
    samples = stand_disc_samples(x, y)[1:]
    best = None
    for top, structure in sorted(holders, key=lambda h: -h[0]):
        if best is not None and top <= best[0]:
            break
        level = [s for s in structures
                 if s.get("kind") in ("box", "frustum") and _level_top(s) is not None
                 and abs(_level_top(s) - top) <= FOOTPRINT_TOLERANCE_MM]
        if all(any(_floor_top(s, px, py) is not None for s in level) for px, py in samples):
            best = (top, next(t[1] for t in holders if abs(t[0] - top) <= FOOTPRINT_TOLERANCE_MM
                              and _floor_top(t[1], x, y) is not None))
    ground = terrain_mm(x, y)
    if low <= ground <= high and (best is None or ground > best[0]):
        best = (ground, None)
    return best


def _level_top(structure):
    """\\brief The top z (mm) of an untilted box or a frustum, None for any other structure."""
    if structure.get("kind") == "frustum":
        return structure["center_mm"][2] + structure["half_height_mm"]
    if structure.get("kind") == "box" and not is_tilted(structure):
        return structure["center_mm"][2] + structure["half_mm"][2]
    return None


def flag_floor_mm(structures, terrain_mm, flag_mm):
    """\\brief The z (mm) the flag at flag_mm = (x, y, z) stands on: the floor z of flag_floor, or
    None when no surface within [z - FLAG_FLOOR_BELOW_MM, z + FLAG_FLOOR_ABOVE_MM] carries the
    flag stand disc.
    \\detail Candidates as flag_floor: the heights of untilted box tops (top insets applied) and
    frustum top discs holding (x, y) within FOOTPRINT_TOLERANCE_MM whose level's tops cover every
    stand_disc_samples point, and the terrain; wedges and tilted structures are never floors.
    Bounds inclusive; the highest candidate wins."""
    floor = flag_floor(structures, terrain_mm, flag_mm)
    return None if floor is None else floor[0]


def _column_extent(structure):
    """\\brief (x0, y0, x1, y1, bottom, top): a structure's bounding footprint and z range (mm).
    \\detail A frustum: the square of half side max(bottom, top radius) about its centre. A tilted
    structure: the rectangle and z range of structure_world_corners. An untilted box or wedge:
    the axis-aligned rectangle around its yawed footprint hull (_hull_half) and cz -+ hz."""
    cx, cy, cz = structure["center_mm"]
    if structure.get("kind") == "frustum":
        r = max(structure["bottom_radius_mm"], structure["top_radius_mm"])
        hz = structure["half_height_mm"]
        return cx - r, cy - r, cx + r, cy + r, cz - hz, cz + hz
    if is_tilted(structure):
        corners = structure_world_corners(structure)
        xs = [corner[0] for corner in corners]
        ys = [corner[1] for corner in corners]
        zs = [corner[2] for corner in corners]
        return min(xs), min(ys), max(xs), max(ys), min(zs), max(zs)
    hx, hy, hz = _hull_half(structure)
    yaw = math.radians(structure.get("yaw_deg", 0.0))
    ex = abs(math.cos(yaw)) * hx + abs(math.sin(yaw)) * hy
    ey = abs(math.sin(yaw)) * hx + abs(math.cos(yaw)) * hy
    return cx - ex, cy - ey, cx + ex, cy + ey, cz - hz, cz + hz


def _disc_hits(structure, fx_mm, fy_mm):
    """\\brief Whether a structure's footprint reaches into the flag stand disc about (fx, fy).
    \\detail The footprint: a frustum's circle of radius max(bottom, top radius); a tilted
    structure's axis-aligned rectangle around the (x, y) of structure_world_corners; an untilted
    box or wedge's yawed rectangle of its hull half extents (_hull_half: a tapered box widened by
    its overhang). It reaches into the disc when a frustum's circle comes within
    FLAG_STAND_RADIUS_MM of (fx, fy), or when a point of stand_disc_samples(fx, fy) lies in the
    rectangle (FOOTPRINT_TOLERANCE_MM tolerance) or the rectangle's centre lies within
    FLAG_STAND_RADIUS_MM of (fx, fy) (so a piece smaller than the sample spacing is found)."""
    tolerance = FOOTPRINT_TOLERANCE_MM
    cx, cy = structure["center_mm"][0], structure["center_mm"][1]
    if structure.get("kind") == "frustum":
        r = max(structure["bottom_radius_mm"], structure["top_radius_mm"])
        return math.hypot(cx - fx_mm, cy - fy_mm) <= FLAG_STAND_RADIUS_MM + r + tolerance
    if is_tilted(structure):
        x0, y0, x1, y1 = _corner_rectangle(structure)
        cx, cy = (x0 + x1) / 2.0, (y0 + y1) / 2.0
        hx, hy, cos_yaw, sin_yaw = (x1 - x0) / 2.0, (y1 - y0) / 2.0, 1.0, 0.0
    else:
        hx, hy, _hz = _hull_half(structure)
        yaw = math.radians(structure.get("yaw_deg", 0.0))
        cos_yaw, sin_yaw = math.cos(yaw), math.sin(yaw)
    if math.hypot(cx - fx_mm, cy - fy_mm) <= FLAG_STAND_RADIUS_MM + tolerance:
        return True
    for px, py in stand_disc_samples(fx_mm, fy_mm):
        dx, dy = px - cx, py - cy
        u = cos_yaw * dx + sin_yaw * dy
        v = -sin_yaw * dx + cos_yaw * dy
        if abs(u) <= hx + tolerance and abs(v) <= hy + tolerance:
            return True
    return False


# ISSUE 26-11-22-11 the frustum disc rule is missing from the public docstring
def clear_flag_headroom(structures, floors_mm, min_height_mm=0.0):
    """\\brief clear_flags without the floor clip: opens the FLAG_HEADROOM_MM column over each
    flag's whole stand disc; structures elsewhere are returned unchanged and in order. Pure
    (inputs are not modified).
    \\pre floors_mm: (team, x, y, floor_z) in the structures' local mm; structures absolute
    manifest dicts as place_fitted, place_interior_boxes, place_interior_wedges and
    place_tilted_interior return.
    \\detail For each flag (team, x, y, floor_z) in turn, a structure whose top <= floor_z +
    FOOTPRINT_TOLERANCE_MM (the floor and everything under it) or whose bottom >= floor_z +
    FLAG_HEADROOM_MM is never touched, and neither is one whose footprint does not reach into the
    stand disc (_disc_hits: the disc of FLAG_STAND_RADIUS_MM about (x, y), tested on
    stand_disc_samples and by the footprint's centre). Otherwise: an untilted, untapered box gets
    its bottom raised to floor_z + FLAG_HEADROOM_MM (keeping its x/y centre, footprint, yaw and
    top) and is dropped when that reaches its top; any other structure (wedge, tapered box,
    frustum, tilted structure) is dropped. A structure's z range: a frustum's cz -+
    half_height_mm, a tilted structure's range of structure_world_corners, otherwise cz -+ hz.
    Additionally, a box this function raised is dropped when its remaining height is <
    min_height_mm; boxes it did not move are never dropped by that rule."""
    result = [copy.deepcopy(structure) for structure in structures]
    moved = set()
    tolerance = FOOTPRINT_TOLERANCE_MM
    for _team, fx, fy, floor_z in floors_mm:
        ceiling = floor_z + FLAG_HEADROOM_MM
        kept = []
        for structure in result:
            _x0, _y0, _x1, _y1, bottom, top = _column_extent(structure)
            if (top <= floor_z + tolerance or bottom >= ceiling
                    or not _disc_hits(structure, fx, fy)):
                kept.append(structure)
                continue
            plain_box = (structure.get("kind") == "box" and not is_tilted(structure)
                         and "top_inset_mm" not in structure)
            if not plain_box or ceiling >= top:
                continue
            moved.add(id(structure))
            structure["center_mm"][2] = (ceiling + top) / 2.0
            structure["half_mm"][2] = (top - ceiling) / 2.0
            kept.append(structure)
        result = kept
    return [structure for structure in result
            if id(structure) not in moved or structure["half_mm"][2] * 2.0 >= min_height_mm]


def flag_objectives(flags_mm):
    """\\brief One absolute flag_stand objective per flag, sorted by team: {"kind": "flag_stand",
    "team", "position_mm": [x, y, z], "ground_relative": False}; no pedestal.
    \\pre flags_mm: (team, x, y, z) in local mm."""
    return [{
        "kind": "flag_stand",
        "team": team,
        "position_mm": [x, y, z],
        "ground_relative": False,
    } for team, x, y, z in sorted(flags_mm, key=lambda flag: flag[0])]


def interior_point_mm(position_m, angles_rad, local_m, origin_m, scale=(1.0, 1.0, 1.0)):
    """\\brief The map-frame point (local mm) of interior-local point local_m (metres) of a copy
    placed at position_m with angles_rad = (yaw, pitch, roll) and scale: (position + R·(S * local)
    - origin (x, y only)) * 1000, place_fitted's transform."""
    turned = _apply(_rotation(*angles_rad), [scale[axis] * local_m[axis] for axis in range(3)])
    return ((position_m[0] + turned[0] - origin_m[0]) * 1000.0,
            (position_m[1] + turned[1] - origin_m[1]) * 1000.0,
            (position_m[2] + turned[2]) * 1000.0)


def interior_local_m(position_m, angles_rad, point_mm, origin_m, scale=(1.0, 1.0, 1.0)):
    """\\brief The interior-local point (metres) of map-frame point point_mm for a copy placed as
    interior_point_mm describes, its inverse: S^-1 · R^T · (point / 1000 + origin (x, y only) -
    position).
    \\pre scale components > 0."""
    r = _rotation(*angles_rad)
    d = (point_mm[0] / 1000.0 + origin_m[0] - position_m[0],
         point_mm[1] / 1000.0 + origin_m[1] - position_m[1],
         point_mm[2] / 1000.0 - position_m[2])
    back = [sum(r[row][axis] * d[row] for row in range(3)) for axis in range(3)]
    return tuple(back[axis] / scale[axis] for axis in range(3))


def twin_flags(flags_mm, floor_copies):
    """\\brief flags_mm with team 2's flag moved onto team 1's local point when both flags stand on
    copies of one interior file at nearly the same local point.
    \\pre flags_mm: (team, x, y, z) local mm, one per team 1 and 2; floor_copies: {team: None or
    (file key, position_m, angles_rad, origin_m, scale)}, the copy holding each flag's floor
    structure (None or absent: the floor is no interior's).
    \\detail When both copies are given, of the same file, and the flags' interior-local points
    (interior_local_m) differ by at most TWIN_FLAG_XY_M horizontally and TWIN_FLAG_Z_M vertically
    (bounds inclusive), team 2's flag becomes (2, x, y, z) of team 1's local point mapped through
    team 2's copy (interior_point_mm); otherwise the flags are returned unchanged. Order kept;
    returns a new list."""
    result = list(flags_mm)
    copies = [floor_copies.get(1), floor_copies.get(2)]
    if copies[0] is None or copies[1] is None or copies[0][0] != copies[1][0]:
        return result
    by_team = {flag[0]: flag for flag in flags_mm}
    local = [interior_local_m(placed[1], placed[2], by_team[team][1:], placed[3], placed[4])
             for team, placed in zip((1, 2), copies)]
    if (math.hypot(local[0][0] - local[1][0], local[0][1] - local[1][1]) > TWIN_FLAG_XY_M
            or abs(local[0][2] - local[1][2]) > TWIN_FLAG_Z_M):
        return result
    _key, position, angles, origin, scale = copies[1]
    moved = (2,) + interior_point_mm(position, angles, local[0], origin, scale)
    return [moved if flag[0] == 2 else flag for flag in result]
