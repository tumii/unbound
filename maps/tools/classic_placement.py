"""Generation-independent placement rules for converted classic maps: the manifest boxes of a placed
interior, the drop of boxes buried under the terrain, flag clearance through interiors, the quarter-turn orientation and the flag objectives
with their pedestals. Stdlib only; every function is pure."""
import copy
import math

FLAG_HEADROOM_MM = 3000.0
FLAG_STAND_DROP_MM = 1000.0
PEDESTAL_HALF_MM = (4000.0, 4000.0, 500.0)
FOOTPRINT_TOLERANCE_MM = 1.0
MIN_CLEARED_HEIGHT_MM = 500.0
BURIAL_STEP_MM = 1000.0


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


def drop_buried(boxes, height_mm, step_mm=BURIAL_STEP_MM):
    """\\brief The boxes whose top lies above the terrain somewhere on their footprint, in order.
    \\pre boxes as clear_flags takes them; height_mm(x_mm, y_mm) gives the terrain height at the
    boxes' local mm; step_mm > 0.
    \\detail The yawed footprint is sampled on the box-local lattice u in {-hx + n*step_mm for
    n >= 0 while < hx} plus u = +hx, v likewise with hy, mapped to (x, y) by the box's yaw about
    its centre. A box is kept iff its top (cz + hz) > min over those samples of height_mm. A box
    whose top equals the minimum is dropped. Pure; the kept boxes are the input objects."""
    kept = []
    for box in boxes:
        cx, cy, cz = box["center_mm"]
        hx, hy, hz = box["half_mm"]
        yaw = math.radians(box.get("yaw_deg", 0.0))
        cos_yaw, sin_yaw = math.cos(yaw), math.sin(yaw)
        lowest = min(height_mm(cx + cos_yaw * u - sin_yaw * v, cy + sin_yaw * u + cos_yaw * v)
                     for u in _lattice(hx, step_mm) for v in _lattice(hy, step_mm))
        if cz + hz > lowest:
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
    """\\brief Clips or drops every box whose footprint holds a flag's (x, y); boxes elsewhere are
    returned unchanged and in order. Pure (inputs are not modified).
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
    min_height_mm = 0 drops boxes only by the two rules above."""
    result = [copy.deepcopy(box) for box in boxes]
    moved = set()
    for _team, fx, fy, fz in flags_mm:
        kept = []
        for box in result:
            if not _footprint_holds(box, fx, fy):
                kept.append(box)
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
