# PLAN-classic-interior-all-slopes: every axis-aligned classic interior slope as a wedge, solid above slopes kept

Status: ready
Pair: low (recommended: Python only, every rule quoted, output pinned byte for byte by a probe)
Backlog source: docs/backlog/classic-maps-refit.md ("The classic maps play close enough to their originals that early playtesters can compare how our physics feels against T1, T2 and TA on familiar ground. They are not target maps and need not be exact: right scale, right height, flags and bases where players remember them")
Concept sources: none (the classic ports are not target maps; no guidance row covers interior geometry).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

The T1/T2 classic interiors keep 2 m stairs on most of their slopes today. Slopes facing up are wedges only up to 45°, although bodies stand on faces up to 60° (`k_walk_support_cos = 0.5`, `unbound/kinematics/tuning.hpp:48`). Steeper slopes and slopes facing down (undersides, overhangs) are always stairs. This plan makes every visible, axis-aligned slope up to 89° a wedge, facing up or down, so the bases play and look closer to the originals. It also closes ISSUE 26-11-21-04:
- solid above a slope inside a wedge's column is kept;
- a partly covered wedge is cut instead of removed.

## Scope

- **In:**
  - `maps/tools/interior_slopes.py`:
    - the wedge rule extends to faces up to 89° facing up and up to 89° facing down;
    - a downward wedge's solid lies above its sloped face;
    - rule A: no shell-solid lattice point inside a column on the slope's air side, otherwise the candidate splits;
    - rule B: a covered wedge is cut around the covering box's footprint.
  - `maps/tools/classic_placement.py`: a downward wedge is placed rolled 180° about its local x, on the untilted and the tilted path.
  - The ten T1/T2 classic manifests are regenerated. The six default variants baked from them follow without edits.
  - `maps/tools/README.md`: Rule W rewritten.
  - ISSUE 26-11-21-04 is closed: its file and the code link at `interior_slopes.py:327` are removed.
- **Out (follow-ups, do not add):**
  - Yawed wedges on slopes more than 0.1° off the interior's axes (2.5 % of the sloped area, mostly t2_riverdance and t2_scarabrae). They stay stairs.
  - Fewer box pieces (snapping columns to the 2 m lattice, re-merging across columns): not needed at the measured counts.
  - The TA pack: PLAN-ta-refit.
  - ISSUE 26-07-31-02 (b): the camera arm and spawn surfaces still visit every structure.
  - Any C++ change.

## Current state

- **`maps/tools/interior_slopes.py`** (read for this plan):
  - `WEDGE_MAX_SLOPE_DEG = 45.0` (line 12).
  - `walkable_wedges(sh)` (W1..W8, lines 328–496) keeps faces with `cos(45°) - 1e-9 <= n_z < WEDGE_FLAT_NZ` only.
  - `_lattice_fits` (line 306) counts points below the plane as "in".
  - `SlopeWedge` (line 218) has the fields `axis, rises_positive, a0, a1, b0, b1, z_lo, z_hi`; `rises_positive = n_g < 0`.
  - `_covered` (line 637): a box over the footprint, with its bottom below `z_hi + TIGHTEN_STEP_M` and its top above `z_lo`.
  - `interior_shapes` (line 650) removes every covered wedge and re-cuts until none is covered.
  - The `# ISSUE 26-11-21-04` link sits at line 327.
- **`maps/tools/classic_placement.py`:**
  - `_WEDGE_TURN_DEG` (line 53) and `_wedge_local` (line 95) turn the wedge-local +x to the slope's high end.
  - `place_interior_wedges` (line 110) writes `yaw_deg` only.
  - `place_tilted_interior` (line 151) decomposes `R·Rz(q)`.
  - `clear_flags` (line 292) already drops every wedge and every tilted structure whose footprint holds a flag.
  - `drop_buried` (line 246) handles tilted structures through `structure_world_corners`.
  - `_rotation` is the engine's `R = Rz(yaw)·Ry(pitch)·Rx(roll)`.
- **Callers:** `t1_to_source.py:366` and `t2_to_source.py:280` call `interior_shapes` once per interior file, then place the result through `place_interior_wedges` or `place_tilted_interior` (`t2_to_source.py:285–290`). They need no change.
- **Engine:**
  - A wedge with `roll_deg` 180 is valid map data and collides on the tilted path (`physics/collision.hpp:171–212`; the internal map `tilt_park` holds a "rolled overhang" wedge, `maps/tilt_park_source/gen_tilt_park.py:11`).
  - `roll_deg` is in [-180, 180] and `pitch_deg` in [-90, 90] (`maps/tools/README.md` "structures").
- **Broad phase:** done (ISSUE 26-07-31-02 (a), `docs/status/maps.md` "Structure grid").
- **Tests that pin today's rule:**
  - `maps/tools/interior_slopes_test.py`: `test_steepness_bound` (line 165), `test_sloped_underside_gives_none` (175), the `under` case of `test_without_slopes_equals_interior_shape` (363). The slab tests (181, 231) may see the slab's underside as a downward slope.
  - `maps/tools/classic_interior_maps_test.py`: `BUDGET`, `WITH_WEDGES`, `test_no_wedge_is_tilted` and `test_only_the_riverdance_bridge_is_tilted` (lines 19–157).
- **Issues:**
  - ISSUE 26-11-21-04 is closed by this plan.
  - ISSUE 26-11-19-12 (box shells) and 26-09-06-01 (arx aqueduct) are untouched.

## Measurements

All are at BASE 64e7ac9, through the real converters on all ten maps. Inputs: `generated/probe/classic-t1-3/src`, `classic-t2-1/src`.

- **`generated/probe/classic-allslopes-2/`: which bands.**
  - Sanity:
    - today's rule reproduces all ten checked-in manifests and layer PNGs byte for byte;
    - 16 orientation checks of the downward placement (both paths) are ok;
    - the existing converter tests pass.
  - Every widening step adds at least half the wedge area per added structure of the 45→60° step (9.18 m² per structure). The steps add 14.3 m² (undersides ≤ 60°), 29.7 (up 60–75°), 24.0 (undersides 60–75°), 60.5 (up 75–89°) and 34.8 (undersides 75–89°) per structure. So both limits are 89°.
- **`generated/probe/classic-allslopes-3/`: ISSUE 26-11-21-04, at both limits 89°.**
  - Sanity:
    - the V0 manifests are again byte-identical;
    - W0 equals round 2's 89°/89° rows on all ten maps;
    - all 50 conversions exit 0.
  - "Lost" counts the shell-solid 0.25 m lattice points inside final wedge columns on the slope's air side. It is 272 today (t2_katabatic) and 1000 at W0.

    | Variant | Rule A | Rule B | Structures | Wedge area | Lost | Slowest conversion |
    |---|---|---|---|---|---|---|
    | today (45° up) | – | – | 3475 | 15,327 m² | 272 | 31.8 s |
    | W0 | no | no | 8984 | 149,175 m² | 1000 | 100.7 s |
    | WA | yes | no | 10,028 | 155,296 m² | 0 | 206.1 s |
    | WB | no | yes | 9361 | 156,527 m² | 1243 | 305.1 s |
    | **WAB (this plan)** | yes | yes | **10,319** | **157,482 m²** | **0** | **206.2 s** |

  - Developer's decision: WAB. B alone triples the slowest conversion, but A+B costs no more than A alone. The conversion is an offline tool.
  - The WAB manifests are kept as `generated/probe/classic-allslopes-3/manifests/<stem>.json`. The coder's regeneration must reproduce them byte for byte.
- **Per map, WAB** (structures, flag pedestals included; today in brackets):

  | Map | WAB | Today |
  |---|---|---|
  | t2_scarabrae | 3028 | 472 |
  | t2_katabatic | 2843 | 1299 |
  | t2_dangerous_crossing | 253 | 153 |
  | t2_raindance | 592 | 377 |
  | t2_riverdance | 678 | 439 |
  | t1_raindance | 421 | 162 |
  | t1_dangerous_crossing | 235 | 123 |
  | t1_rollercoaster | 1121 | 161 |
  | t1_stonehenge | 105 | 122 |
  | t1_scarabrae | 1043 | 167 |

  - Every map except t1_stonehenge holds `roll_deg` 180 wedges.
  - t2_riverdance's bridge wedges carry the composed tilt (`roll_deg` ±170.259702 for downward ones, -9.740298 for upward ones, and `pitch_deg` on pieces turned ±90°).
- **`generated/probe/classic-allslopes-4/`: bake check** (BASE 64e7ac9, no code change).
  - Sanity: at HEAD, the t2_katabatic and t2_scarabrae bakes and `classic_interior_maps_test` pass.
  - With the ten WAB manifests copied in, `bazel build //maps:all` succeeds.
  - Of the 25 tests depending on the ten manifests, 24 pass, including `classic_maps_test`, `top_surface_test`, `refined_maps_test`, the structure-grid tests, `surface_contact_test`, `grapple_step_test`, `camera_boom_maps_test`, `scene_viewer_smoke_test` and the dist layout tests (`generated/probe/classic-allslopes-4/tests.txt`).
  - The only failure is `//maps/tools:classic_interior_maps_test`, in exactly the methods this plan's test contract rewrites:
    - `test_box_budget`: t1_rollercoaster, t1_scarabrae, t2_dangerous_crossing, t2_raindance and t2_scarabrae exceed today's budgets;
    - `test_no_wedge_is_tilted` and `test_only_the_riverdance_bridge_is_tilted`: the `roll_deg` wedges; t2_riverdance holds 55 tilted wedges.
- **Cost:**
  - Sim and frame cost are not measured at these counts (developer's decision).
  - The structure grid's queries were measured fine up to 35,802 structures (`generated/probe/structure-grid-3/`).
  - Frame rate is judged in playtest against local `_lofi` copies of today's maps, which the orchestrator makes before the merge.

## Design

Python only, in `maps/tools/`. The module docstrings are the contract the tester writes from, so every rule below goes into them.

### `interior_slopes.py`

- **Constants:**
  - `WEDGE_MAX_SLOPE_DEG = 89.0`, the steepest upward face, from probe 2's band decision;
  - new `WEDGE_MAX_DOWN_SLOPE_DEG = 89.0`, the steepest downward face (the angle of the face from horizontal), from the same decision.
  - Everything else is unchanged.
- **`SlopeWedge`** gains the last field `down: bool = False`.
  - Docstring: when `down`, the solid is the footprint's points between the sloped plane and `z_hi`, and the face looks down.
  - `rises_positive` still means "z of the sloped face grows toward +axis". The column (`wedge_column`) is unchanged: footprint × [z_lo, z_hi].
- **`walkable_wedges` is renamed `slope_wedges`.** Update its callers: `interior_shapes`, and the two call sites in `interior_slopes_test.py` (lines 68 and 308; a rename only). The steps change as follows; the rest of W1..W8 is unchanged:
  - **W1:** a face takes part when `min_nz <= n_z < WEDGE_FLAT_NZ` (upward) or `min_down_nz <= -n_z < WEDGE_FLAT_NZ` (downward), where:
    - `min_nz = math.cos(math.radians(WEDGE_MAX_SLOPE_DEG)) - 1e-9`;
    - `min_down_nz = math.cos(math.radians(WEDGE_MAX_DOWN_SLOPE_DEG)) - 1e-9`.

    The axis rule and the key are unchanged; the key carries the sign of `n_z`.
  - **W8 lattice test, mirrored:** "in" is below the plane for `n_z > 0` and above it for `n_z < 0`. In `_lattice_fits`, replace `if z < surface:` with:
    ```python
    below = z < surface
    if below if n_z > 0 else not below:
    ```
  - **W8 rule A:** a candidate is accepted only when `_lattice_fits(...)` holds and `_air_side_solid(sh, (n_g, n_z, d), g, column, n_z < 0)` is False. Otherwise it splits exactly as on a failed lattice test.
  - **Wedge creation:**
    ```python
    SlopeWedge(g, n_g < 0 if n_z > 0 else n_g > 0, r0, r1, s0, s1, min(z0, z1), max(z0, z1), n_z < 0)
    ```
- **New private helpers.** Their arithmetic must stay exactly as written: the byte-identity acceptance criterion depends on it. Docstrings and names may be polished.
  ```python
  def _air_side_solid(sh, plane, g, column, down):
      """\\brief Whether a tightening-lattice point (sh.raw.origin_m + (n + 0.5) * TIGHTEN_STEP_M,
      indices from _lattice_range over the column's bounds) inside `column` lies on the air side
      of the plane (above an upward wedge's, below a downward one's) by more than
      WEDGE_SLOPE_SKIP_M and is shell_solid."""
      n_g, n_z, d = plane
      origin = sh.raw.origin_m
      ranges = [_lattice_range(column[0][a] - origin[a], column[1][a] - origin[a])
                for a in range(3)]
      for i in range(*ranges[0]):
          x = origin[0] + (i + 0.5) * TIGHTEN_STEP_M
          for j in range(*ranges[1]):
              y = origin[1] + (j + 0.5) * TIGHTEN_STEP_M
              surface = -(d + n_g * (x, y)[g]) / n_z
              for k in range(*ranges[2]):
                  z = origin[2] + (k + 0.5) * TIGHTEN_STEP_M
                  if down:
                      air = z < surface - WEDGE_SLOPE_SKIP_M
                  else:
                      air = z > surface + WEDGE_SLOPE_SKIP_M
                  if air and shell_solid(sh, (x, y, z)):
                      return True
      return False


  def _wedge_plane(wedge):
      """\\brief A plane (n_g, n_z, d) through the wedge's sloped face, as _lattice_fits and
      _air_side_solid take it: n_z = 1 for an upward wedge, -1 for a downward one (not unit
      length)."""
      k = (wedge.z_hi - wedge.z_lo) / (wedge.a1 - wedge.a0)
      if not wedge.rises_positive:
          k = -k
      z_a0 = wedge.z_lo if wedge.rises_positive else wedge.z_hi
      if wedge.down:
          return (k, -1.0, z_a0 - k * wedge.a0)
      return (-k, 1.0, -(z_a0 - k * wedge.a0))
  ```
  - `_lattice_range` is imported from `interior_solid`. It is private there; the same package already shares it.
- **`_covered`, mirrored for downward wedges.** It keeps its signature; replace its body with:
  ```python
  column = wedge_column(wedge)
  for box in boxes:
      if not all(min(box[1][a], column[1][a]) - max(box[0][a], column[0][a]) > _RANGE_EPS
                 for a in range(2)):
          continue
      if wedge.down:
          if box[1][2] > column[0][2] - TIGHTEN_STEP_M and box[0][2] < column[1][2]:
              return True
      elif box[0][2] < column[1][2] + TIGHTEN_STEP_M and box[1][2] > column[0][2]:
          return True
  return False
  ```
- **Rule B: new private helpers `_first_cover` and `_uncovered_parts`.** Arithmetic as written:
  ```python
  def _first_cover(wedge, boxes):
      """\\brief The first box of `boxes` that _covered finds over the wedge, or None."""
      for box in boxes:
          if _covered(wedge, [box]):
              return box
      return None


  def _uncovered_parts(sh, wedge, box):
      """\\brief The parts of `wedge` outside `box`'s footprint that pass W8's size checks, its
      lattice test and rule A, in the order: low h band, high h band, then in the middle h band
      the low g part and the high g part."""
      g, h = wedge.axis, 1 - wedge.axis
      ba0, ba1 = box[0][g], box[1][g]
      bb0, bb1 = box[0][h], box[1][h]
      m0, m1 = max(wedge.b0, bb0), min(wedge.b1, bb1)
      rects = []
      if bb0 > wedge.b0:
          rects.append((wedge.a0, wedge.a1, wedge.b0, m0))
      if bb1 < wedge.b1:
          rects.append((wedge.a0, wedge.a1, m1, wedge.b1))
      if ba0 > wedge.a0:
          rects.append((wedge.a0, min(ba0, wedge.a1), m0, m1))
      if ba1 < wedge.a1:
          rects.append((max(ba1, wedge.a0), wedge.a1, m0, m1))
      plane = _wedge_plane(wedge)
      n_g, n_z, d = plane
      parts = []
      for r0, r1, s0, s1 in rects:
          z0 = -(d + n_g * r0) / n_z
          z1 = -(d + n_g * r1) / n_z
          if (r1 - r0 < WEDGE_MIN_SIDE_M or s1 - s0 < WEDGE_MIN_SIDE_M
                  or (r1 - r0) * (s1 - s0) < WEDGE_MIN_AREA_M2 or abs(z1 - z0) < WEDGE_MIN_RISE_M):
              continue
          part = SlopeWedge(g, wedge.rises_positive, r0, r1, s0, s1, min(z0, z1), max(z0, z1),
                            wedge.down)
          column = wedge_column(part)
          if not _lattice_fits(sh, g, plane, column):
              continue
          if _air_side_solid(sh, plane, g, column, wedge.down):
              continue
          parts.append(part)
      return parts
  ```
- **`interior_shapes`.** Replace its covered loop (lines 674–682) with the loop below. The connectivity step after it is unchanged.
  ```python
  while True:
      boxes = cut_boxes(sh, merged, wedges)
      remaining = []
      changed = False
      for w in wedges:
          cover = _first_cover(w, boxes)
          if cover is None:
              remaining.append(w)
              continue
          changed = True
          remaining.extend(_uncovered_parts(sh, w, cover))
      if not changed:
          break
      wedges = remaining
      if not wedges:
          boxes, dropped = interior_shape(bsp)
          return boxes, [], dropped
  ```
  - Docstring: a covered wedge is replaced by its uncovered parts, in place, in `_uncovered_parts` order. The cut repeats until no wedge is covered.
  - It terminates because every replacement is strictly smaller and parts below the size minima are dropped.
- **Docstrings.** Module docstring, `SlopeWedge`, `slope_wedges` (W1, W8, the closing paragraph: "a slope steeper than 89°, a slope more than 0.1° off an axis, a hidden slope and the covered part of a slope give no wedge"), `_covered`, `cut_boxes` (`\pre` names `slope_wedges`) and `interior_shapes` describe the rule as it now is.
- **Remove the `# ISSUE 26-11-21-04` comment line.** Delete `docs/issues/low-26-11-21-04-wedge-columns-lose-solid.md`.

### `classic_placement.py`

- **Downward wedges** (an attribute `down` that is true; a value without the attribute is upward, so SlopeWedge-shaped test values keep working; read it with `getattr(wedge, "down", False)`):
  - `_wedge_local` returns the turn `_WEDGE_TURN_DEG[(wedge.axis, wedge.rises_positive != down)]`.
    - Reason: a wedge rolled 180° about its local x has its flat face on top at +hz, and its sloped face descends toward local +x. So its high edge sits at local -x, and the turn mirrors.
  - `place_interior_wedges`: a downward wedge additionally gets `"roll_deg": 180.0`, written after `yaw_deg` (or alone when the yaw is omitted).
  - `place_tilted_interior`: a wedge's orientation is `R·Rz(q)·Rx(roll)` with `roll = math.pi if down else 0.0`, decomposed and rounded as today:
    ```python
    _set_angles(structure, _angles(_matmul(r, _rotation(math.radians(turn), 0.0, roll))))
    ```
- **Docstrings** of `_wedge_local`, `place_interior_wedges` and `place_tilted_interior`:
  - drop "untilted" where it describes the result;
  - state the downward rule, and that the world corners (`structure_world_corners`) of a downward wedge are the column's four top corners plus the two bottom corners at the slope's low end (`a0` along `axis` when `rises_positive`, else `a1`).

### `maps/tools/README.md`

- **Rule W** (lines 282–319): rewrite for both facings and both 89° limits, the mirrored lattice test, rule A, the mirrored covered rule and rule B. Name the constants as the docstrings do.
- **The closing sentence** becomes: "Slopes steeper than 89°, slopes more than 0.1° off the axes, hidden slopes and the covered parts of slopes stay 2 m steps."
- **Placement:** add a sentence that a downward wedge is placed with `roll_deg` 180, and on a tilted interior with the composed angles.
- **Conversion commands:** add the local input recipe of step 3 as an alternative to the downloads.

### Regenerating the maps

- **Commands:** the README's "Conversion commands" for the five T2 and five T1 maps, with `--style-from` exactly as listed there (four T2 maps, not t2_scarabrae, not the T1 maps).
- **Inputs:** the README's download folders, or the local copies the probes used:
  ```sh
  T1=/ai/unbound/generated/probe/classic-t1-3/src          # flat GameData copy
  T2="$TMPDIR/t2data"; mkdir -p "$T2"                       # interiors are stored as int_<name>.dif
  for f in /ai/unbound/generated/probe/classic-t2-1/src/*; do b=$(basename "$f"); ln -sf "$f" "$T2/${b#int_}"; done
  ```
- **Time:** about 330 s in total, 206 s of it t2_scarabrae (probe 3, WAB).
- **Run nothing else** (no `gen_sky.py`: no new stems). Then `bazel build //maps:all_fpsmaps`.
- **Outputs that change:** the ten `maps/<stem>_source/<stem>.json`. The `_layer0.png` files come out byte-identical; revert them if a tool rewrote them unchanged.

### Public API sketch

These are the module-level contracts the tester writes from.

```python
# interior_slopes.py
WEDGE_MAX_SLOPE_DEG = 89.0       # steepest upward face taking part (angle from horizontal)
WEDGE_MAX_DOWN_SLOPE_DEG = 89.0  # steepest downward face taking part

@dataclass(frozen=True)
class SlopeWedge:
    """\\brief A slope wedge in an interior's local frame, metres.
    \\detail axis, rises_positive, a0 < a1, b0 < b1, z_lo < z_hi as before; `down` (default
    False): the sloped face looks down and the solid is the footprint's points between the
    sloped plane and z_hi (upward: between z_lo and the plane). The plane runs through
    (low end along axis, z_lo) and (high end, z_hi); rises_positive: z of the plane grows toward
    +axis. Column (wedge_column): footprint x [z_lo, z_hi], for both facings."""

def slope_wedges(sh):
    """\\brief The wedges on the visible, axis-aligned slopes of the shell, facing up at most
    WEDGE_MAX_SLOPE_DEG steep or facing down at most WEDGE_MAX_DOWN_SLOPE_DEG steep, in
    acceptance order. Columns of different wedges never overlap.
    \\detail W1..W8 as before, with: W1 takes upward faces (cos(WEDGE_MAX_SLOPE_DEG) - 1e-9 <=
    n_z < WEDGE_FLAT_NZ) and downward faces (cos(WEDGE_MAX_DOWN_SLOPE_DEG) - 1e-9 <= -n_z <
    WEDGE_FLAT_NZ); W8's lattice "in" side is the solid side (below an upward plane, above a
    downward one), and a candidate is accepted only when, additionally, no point of the
    tightening lattice (sh.raw.origin_m + (n + 0.5) * TIGHTEN_STEP_M) inside its column on the
    air side of the plane by more than WEDGE_SLOPE_SKIP_M is shell_solid; otherwise it splits as
    on a failed lattice test. rises_positive: n_g < 0 for an upward face, n_g > 0 for a
    downward one; down: n_z < 0. A face steeper than its facing's limit, more than
    WEDGE_AXIS_TOL_DEG off an axis, or hidden (W2) gives no wedge."""

def interior_shapes(bsp):
    """\\brief (boxes, wedges, dropped) of an interior, wedges = slope_wedges(sh) after the
    covered rule.
    \\detail As before, except the covered rule: a wedge is covered when a box of cut_boxes
    overlaps its footprint (more than 1e-6 on both horizontal axes) and, upward, the box's bottom
    is below z_hi + TIGHTEN_STEP_M and its top above z_lo, or, downward, the box's top is above
    z_lo - TIGHTEN_STEP_M and its bottom below z_hi. A covered wedge is replaced, in place, by
    its parts outside the first covering box's footprint (low and high bands across the slope at
    full length, then the low and high parts along the slope in the middle band), each kept only
    when it passes W8's size minima, its lattice test and the air-side rule; cut_boxes then runs
    again, until no wedge is covered. No returned box overlaps a wedge column; boxes and columns
    partition the kept shell; no shell-solid tightening-lattice point inside a returned wedge's
    column lies on its air side beyond WEDGE_SLOPE_SKIP_M."""

# classic_placement.py
def place_interior_wedges(position_m, yaw_rad, wedges, origin_m, scale=(1.0, 1.0, 1.0)):
    """\\brief One manifest wedge per SlopeWedge, same order, untilted interior.
    \\pre as before; `down` is read with getattr (absent = upward).
    \\detail Upward wedges as before. A downward wedge has the same centre and half extents,
    yaw_deg = degrees(yaw_rad) + _WEDGE_TURN_DEG[(axis, not rises_positive)] normalised to
    (-180, 180] (omitted when 0), and roll_deg 180.0. Its structure_world_corners are the
    column's four corners at z_hi and two corners at z_lo on the slope's low end (a0 along axis
    when rises_positive, else a1), the low end spanning the whole width."""

def place_tilted_interior(position_m, angles_rad, boxes, wedges, origin_m, scale=(1.0, 1.0, 1.0)):
    """\\brief As before; a downward wedge's orientation is R·Rz(q)·Rx(pi), q from the mirrored
    turn above, decomposed and rounded as for upward wedges. Every structure's world corners
    equal position - origin + R·(S * local corners of its solid) to 1e-6 mm, up to the angle
    rounding."""
```

### Blast radius

- **No C++ file and no header change.**
- `bazel query 'rdeps(//..., …)'`:
  - `//maps/tools:interior_slopes.py`: 4;
  - `//maps/tools:classic_placement.py`: 5;
  - `//maps:t2_katabatic_source/t2_katabatic.json`: 54. Each manifest feeds its `.fpsmap`, the classic pack, `//maps:all_fpsmaps` and the tests that load maps.
- **Size:**
  - code: 3 changed files (`interior_slopes.py`, `classic_placement.py`, the two-line rename in `interior_slopes_test.py`) plus the README;
  - data: 10 regenerated manifests;
  - 1 deleted issue file;
  - 2 modules (`maps/tools`, `maps`);
  - about 60–90 coder turns.

### Derived data

- **Changed:** the ten T1/T2 manifests and their `.fpsmap` builds, the six default variants baked from them (`katabatic_t2`, `dangerous_crossing_t1`, `dangerous_crossing_t2`, `raindance_t1`, `raindance_t2`, `riverdance_t2`), and the classic pack zips `//dist:classic_t1_zip` and `//dist:classic_t2_zip`.
- **Unchanged:** layer PNGs, the map format, the kernel hash and the snapshot version: no source change outside `maps/`.
- **Status and playtest docs**, updated by the orchestrator on landing:
  - the "walkable slopes ... as upright wedges" sentence in `docs/status/maps.md` (line 6);
  - P-MAP-76 step 5's ISSUE 26-11-21-04 reference;
  - the new P-MAP-77.
- **Local `_lofi` copies** of today's sixteen `.fpsmap` files are the A/B baseline of P-MAP-77. The orchestrator makes them before the merge ("Before the merge (orchestrator)" in Sequencing). The developer is away from the machine.

## Acceptance criteria

1. Each of the ten regenerated `maps/<stem>_source/<stem>.json` is byte-identical to `generated/probe/classic-allslopes-3/manifests/<stem>.json`, while that folder exists. Its structure count equals the WAB column of the per-map table in "Measurements" in every case.
2. No `maps/*_source/*_layer0.png` changes in the diff.
3. `WEDGE_MAX_SLOPE_DEG == 89.0` and `WEDGE_MAX_DOWN_SLOPE_DEG == 89.0` in `interior_slopes.py`.
4. `slope_wedges` exists and `walkable_wedges` does not; `grep -rn walkable_wedges maps/` is empty.
5. `grep -rn '26-11-21-04' maps/ src/ docs/issues/` is empty, and the issue file is deleted.
6. Every wedge in the ten manifests has, on every map but t2_riverdance, either no `pitch_deg`/`roll_deg` or `roll_deg` 180.0 with no `pitch_deg`.
7. `bazel build //maps:all_fpsmaps` succeeds.
8. After the tester's updates, every test that depends on the ten manifests passes: `bazel query 'tests(rdeps(//..., set(maps/t1_dangerous_crossing_source/t1_dangerous_crossing.json … maps/t2_scarabrae_source/t2_scarabrae.json)))'`, the ten manifest paths, 25 tests at BASE 64e7ac9.
9. `maps/tools/README.md` Rule W names both limits as 89°, the mirrored downward rule, rule A and rule B, and no longer says that "slopes facing down" stay steps.
10. The six default variants are rebuilt from the regenerated sources without edits to `maps/BUILD.bazel`; `git diff --stat maps/BUILD.bazel` is empty.

## Test contract

- **The tester owns:** `maps/tools/interior_slopes_test.py`, `maps/tools/classic_placement_test.py`, `maps/tools/classic_interior_maps_test.py`, and one C++ smoke test. Relations only: no wedge counts per interior, no literal areas.
- **`slope_wedges` (with the testlib BSP builders already used in `interior_slopes_test.py`):**
  - **Upward faces:**
    - a 30° ramp gives one wedge with `down` False (existing tests keep their meaning);
    - a 50° ramp (between the old 45° limit and the 60° walkable limit) gives a wedge;
    - a ramp at `WEDGE_MAX_SLOPE_DEG - 1` whose plan footprint is at least `WEDGE_MIN_AREA_M2` gives a wedge;
    - a face at `(WEDGE_MAX_SLOPE_DEG + 90) / 2` gives none.
  - **Downward faces:**
    - the solid block with a 30° sloped underside (today's `test_sloped_underside_gives_none` BSP) now gives one wedge with `down` True;
    - its `rises_positive` matches the underside's gradient, `z_lo`/`z_hi` are the underside's heights at the footprint ends, and the column equals footprint × [z_lo, z_hi];
    - an underside at `(WEDGE_MAX_DOWN_SLOPE_DEG + 90) / 2` gives none;
    - an underside whose space below is sealed (hidden, W2) gives none.
  - **Rule A:**
    - a ramp with a solid block standing on its slope inside the would-be column, rising more than `WEDGE_SLOPE_SKIP_M` above the slope (for example a 1 m cube at the high end), gives wedges;
    - none of their columns holds a shell-solid tightening-lattice point on the air side beyond `WEDGE_SLOPE_SKIP_M`. The tester computes this from `shell_solid` and the lattice rule in the docstring.
  - **Kept:**
    - the axis tolerance, minimum area and side-by-side tests;
    - the slab tests, restricted to upward wedges (`down` False) where a slab over air now also offers its underside.
- **`interior_shapes`:**
  - **Rule B:**
    - a ramp with a box over half its width just above `z_hi` (bottom within `TIGHTEN_STEP_M` of `z_hi`) keeps a wedge on the uncovered half;
    - no returned wedge's footprint overlaps the box's footprint;
    - every point between the slope and the box under the box lies in a returned box.
  - **Full cover:** a box over the whole footprint gives no wedge (today's flush-box test keeps its meaning).
  - **Rule B, mirrored:** a box under part of an underside wedge's footprint, its top within `TIGHTEN_STEP_M` below `z_lo`, leaves no wedge over that part.
  - **Invariants on a ramp-plus-underside fixture:**
    - boxes never overlap a wedge column or each other;
    - every solid lattice point outside the columns lies in a returned box;
    - wedge columns are pairwise disjoint.
  - **`test_without_slopes_equals_interior_shape`:** keeps the box case only. The underside case now has a wedge.
- **`place_interior_wedges` / `place_tilted_interior`:**
  - **Upward wedges:** unchanged.
  - **Downward wedges, all four (axis, rises_positive) cases:**
    - `roll_deg` 180.0, no `pitch_deg`, and the mirrored yaw on the untilted path;
    - `structure_world_corners`: four corners at `z_hi`, two at `z_lo` with their `axis` coordinate at the low end;
    - on the tilted path at angles (0, 0, 0) the same corners as on the untilted path, and at a non-zero roll the corners equal `R·(local corners)` to 1e-6 mm.
  - **A value without `down`** is placed exactly as before.
- **`classic_interior_maps_test.py`:**
  - **`BUDGET`** becomes each map's interior structure count at WAB plus 5 %, rounded down. The comment states that rule:

    | Map | Budget |
    |---|---|
    | t2_scarabrae | 3177 |
    | t2_katabatic | 2983 |
    | t2_dangerous_crossing | 263 |
    | t2_raindance | 619 |
    | t2_riverdance | 709 |
    | t1_raindance | 439 |
    | t1_dangerous_crossing | 244 |
    | t1_rollercoaster | 1174 |
    | t1_stonehenge | 108 |
    | t1_scarabrae | 1093 |

  - **`WITH_WEDGES`:** all ten maps.
  - **Downward wedges:** every map but t1_stonehenge holds one (`roll_deg` 180).
  - **Replace the two tilt tests with one tilt test.** For every structure, the local z axis (third column of `R = Rz(yaw)·Ry(pitch)·Rx(roll)`, from `classic_placement._rotation`) is parallel or antiparallel to world z within 0.01°. On t2_riverdance it may instead make 9.740° ± 0.01° with world +z or -z (the bridge). A structure whose local z is antiparallel is a wedge.
  - **Kept:** the RiverDance bridge box test.
- **Smoke test (C++, in `src/unbound/physics`, data dep `//maps:t2_katabatic_fpsmap`):**
  - load `maps/t2_katabatic.fpsmap`;
  - take the untilted wedge with the largest footprint whose slope `atan(half_z / half_x)` lies strictly between 45° and 60°;
  - put the upright capsule `suitCapsule` (`unbound/kinematics/suit.hpp`) gives for the medium suit with its feet on its sloped face at the footprint centre (feet z = the face's height there);
  - `classifyFaceSupport` (`physics/volume_contact.hpp:168`) reports `supported` with `normal.z >= k_walk_support_cos`.

  This is the 45–60° walkable band end to end, from converter to stance.
- **Do not test:** the probe's per-map counts beyond `BUDGET`, wedge areas, conversion time, or the exact yaw value of a given wedge.

## Playtest steps

P-MAP-77, all slopes against today's maps:
- **Setup:**
  - the orchestrator copied today's sixteen T1/T2 `.fpsmap` files to `maps/<stem>_lofi.fpsmap` in the main checkout before the merge;
  - `./play --host`, 3D, `/force map <stem>` and `/force map <stem>_lofi` alternately;
  - medium suit, heavy suit for step 2.
1. **Frame rate:** `t2_katabatic` against `t2_katabatic_lofi`, then `t2_scarabrae` against `t2_scarabrae_lofi`. Stand at each base and fly around it.
   - Correct: no frame-rate difference you notice.
   - Wrong: a visible drop on the new maps.
2. **Walkable band:** `t2_katabatic` (166 wedges between 45° and 60°). Walk and ski the bases' steeper ramps, medium then heavy suit.
   - Correct: you stand and walk on ramps the `_lofi` map shows as 2 m steps.
   - Wrong: sliding off a ramp you can climb in `_lofi` as stairs.
   - Over-corrected: you stand on faces steeper than 60°.
3. **Undersides and overhangs:** `t2_scarabrae` (the base's large overhangs) and `t1_scarabrae`. Fly under them and jet into them.
   - Correct: smooth sloped undersides, a head bump that slides along them, the same shading as nearby faces.
   - Wrong: an underside drawn black or inside-out, a body caught on an underside edge, sky visible through a seam.
4. **Seams:** `t1_raindance`, `t1_rollercoaster`, `t2_raindance`. Fly along walls standing on slopes and along ramp ends.
   - Correct: no flickering where wedges meet boxes, no dark slot under a wall standing on a slope, no notch missing at a ramp end.
   - Wrong: any of these.
5. **Impression:** all ten maps against `_lofi`. Note slopes that are still stairs and bother you; off-axis slopes are expected to stay stairs.

## Sequencing

1. **`classic_placement.py`:** downward placement (`_wedge_local`, `place_interior_wedges`, `place_tilted_interior`) and docstrings. Values without `down` place as before, so every existing test and manifest stays as it is. The tree is green.
2. **`interior_slopes.py`:** the constants, `SlopeWedge.down`, the rename to `slope_wedges` (with the two test call sites), W1 for both facings, the mirrored lattice test, `_air_side_solid`, `_wedge_plane`, the mirrored `_covered`, `_first_cover`, `_uncovered_parts`, the new loop in `interior_shapes`, all docstrings, the README Rule W, and the removal of the issue link and file.
   - The manifests are not touched yet.
   - Not green until the tester's update: `test_steepness_bound`, `test_sloped_underside_gives_none`, the `under` case of `test_without_slopes_equals_interior_shape`, and possibly the slab-over-air tests assert today's rule and fail. The tester rewrites them per the test contract.
3. **Regenerate the ten manifests** as in "Regenerating the maps", run `bazel build //maps:all_fpsmaps`, and check criterion 1 against the probe manifests.
   - `classic_interior_maps_test` (`BUDGET` for the maps that grew, and the two tilt tests) fails until the tester's update.
   - If any manifest differs from the probe's, stop and report the first differing structure; do not adjust the rule to match.
   - Commit message: `maps: regenerate the T1/T2 classic manifests with wedges on every axis-aligned slope`.

**Before the merge (orchestrator, not a coder step).** The orchestrator does this in the main checkout `/ai/unbound`, on `main` before this plan's branch is merged, so the build still holds today's maps:
```sh
bazel build //maps:all_fpsmaps
for s in t1_raindance t1_dangerous_crossing t1_rollercoaster t1_scarabrae t1_stonehenge \
         t2_katabatic t2_dangerous_crossing t2_raindance t2_riverdance t2_scarabrae \
         katabatic_t2 dangerous_crossing_t1 dangerous_crossing_t2 raindance_t1 raindance_t2 riverdance_t2; do
  [ -e maps/${s}_lofi.fpsmap ] || cp bazel-bin/maps/$s.fpsmap maps/${s}_lofi.fpsmap
done
ls maps/*_lofi.fpsmap | wc -l    # 16
```
- The loop skips a copy that already exists, because the developer may have made it.
- `maps/*.fpsmap` is gitignored (`.gitignore:102`), so nothing is committed. The game lists the copies by file name (`discoverMapNames`).
- The usual refresh `cp -f bazel-bin/maps/*.fpsmap maps/` never overwrites them, because bazel-bin has no `_lofi` stems.
- If the merge has already happened, build the sixteen maps from commit 64e7ac9 instead, in a scratch worktree, and copy from there.
- Report in the landing summary that the copies exist.

The steps run in this order; none runs in parallel with PLAN-ta-refit's map regeneration if that touches `maps/tools/classic_placement.py`. The orchestrator checks the file overlap.

## Open questions

None. The bake check is done (`classic-allslopes-4`, see "Measurements").

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source (probes 2 and 3, `tuning.hpp:48`), and every criterion was recomputed from them (budgets from the WAB counts minus the two pedestals, times 1.05, rounded down).
- [x] Every "Current state" claim is cited from code read for this plan.
- [x] Premises carry probe results with passed sanity lines (`classic-allslopes-2`, `-3`, BASE 64e7ac9).
- [x] P-MAP-77 is free (the last is P-MAP-76); ISSUE 26-11-21-04 exists; no "with tests" in coder steps.
- [x] No new dependency edge; Python only.
- [x] Blast radius filled in; no shared C++ header touched.
- [x] Simulation invariants untouched (no sim code).
- [x] Acceptance criteria and test contract cover every "In" line.
- [x] Open questions empty.
