# PLAN-tutorial-armory-strips: the armory's floors as stepped strips along the north wall, a shooting range to the south

Status: ready
Pair: normal
Backlog source: docs/backlog/PRIO1-tutorial-major-overhaul.md (tutorial playtest findings, developer 2026-10-27), "Shooting gallery overhaul":
- "The booths floors are far too deep, change as follows: top floor takes the first 25 % in W-E direction and is 5m deep (N-S); the next takes 25-50% etc. -> large weapons are above the cave entrance"
- "Melee and grenades are on the bottom floor"
- "Light armor is at light weapons, medium at medium (currently both are next to each other at medium)"
- "Bots naturally are now positioned along the south rather than the west" (developer decision 2026-10-27: the same range as today, about 87 m from the floors' edge, spread west to east: heavy before the large-weapons floor, the mediums in the middle, the light ring before the top floor)
The name tags and stat blocks of the same finding are PLAN-tutorial-signs.
Concept sources: the backlog's SE-building description ("5 floors ... a booth for each small weapon ... medium armor ... heavy armor ... ground floor ... melee weapons and thrown weapons + deployables"; "Bots in SE building"), superseded by the findings above. No CSV row fixes the armory; no deviation.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

The armory reads as a gallery. Four 5 m deep floors run along the north wall, each a quarter of the hall's length, stepping down 7 m per quarter from the pipe's landing in the east to the large-weapons floor over the tunnel in the west. Each floor's armour stands with its weapons. The target bots fly in the open hall to the south at a fixed range, so every floor shoots the same way.

## Scope

- In (`maps/tutorial_source/gen_tutorial.py` + outputs, `src/unbound/tutorial/map_test.cc`, `maps/tutorial_source/gen_tutorial_test.py`, two row texts in `src/unbound/tutorial/steps.hpp`):
  1. Four strip floors replace the four east-third slabs.
  2. Floor booths on each strip; suit booths with their category; ground booths (melee, arm items, grenades, mines) unchanged.
  3. The pipe ends over the top floor's middle; the east wall's pipe opening follows.
  4. `top_floor` target zone and spawn on the top floor's east apron.
  5. Bot zones along y = -111.
  6. Texts of k_booths and k_tunnel.
- Out: name tags, stat blocks, letters (PLAN-tutorial-signs); the pipe's hole and dash (PLAN-tutorial-pipe-dash); bot scripts and roster; booth logic in course.cpp/director.cpp (zones keep their names).

## Current state

`gen_tutorial.py`:
- SW building interior: x from `sample_x(0) + WALL_T` (-269) to `SW_X1 - WALL_T` (-5), y from the south wall to `SW_Y1 - WALL_T` (-19); roof at `SW_ROOF_Z` 45.
- `sw_building()` adds one slab per `FLOOR_TOPS` (8, 15, 22, 29), each x `ARMORY_X0` (-93) .. -5 over the whole depth.
- `BOOTH_FLOORS`: top floor (`FLOOR_TOPS[3]`) side arms; `[2]` small; `[1]` medium; `[0]` large incl. mortar and boom blaster; ground (`LOWLAND_Z`) three rows: melee/shock lance/railgun/grapple/protector/marker, the twelve grenades, the eight mines. `booths()` places rows `BOOTH_ROWS_Y` (-30, -38, -46) from `BOOTH_X0` -16 westward by `BOOTH_DX` 6. `SUIT_BOOTHS`: light and medium on `FLOOR_TOPS[1]`, heavy on `[0]`.
- `PIPE_B = (-5, -24, 32)`, `PIPE_OPENING` y (-28, -20) z (28, 36); `TOP_FLOOR_ZONE` (-21, -5, -32, -19), `TOP_FLOOR_SPAWN` (-13, -26).
- `BOT_ZONES`: heavy (-180, -200) r 3, mediums (-184, -130) / (-176, -130) r 2, ring (-180, -60) r 5, z `BOT_ZONE_Z` (0, 5).
- Tunnel mouth at `TUNNEL_X` -254, z up to `TUNNEL_FLOOR_Z + TUNNEL_H` (6) in the north wall.
- `map_test.cc` `TutorialMapArmoryTest.*` and `TheBotZonesLieInTheAtriumOnItsFloorWithoutSpawnZones` pin the old layout.

## Design

### Floors

- `HALL_X = (sample_x(0) + WALL_T, SW_X1 - WALL_T)` (-269, -5); `FLOOR_LEN = (HALL_X[1] - HALL_X[0]) / 4` (66 m); `FLOOR_DEPTH = 5.0` (developer); `STRIP_Y = (SW_Y1 - WALL_T - FLOOR_DEPTH, SW_Y1 - WALL_T)` (-24, -19).
- Floor quarter q = 0 (east) .. 3 (west) has top `FLOOR_TOPS[3 - q]` (29, 22, 15, 8) and spans x `HALL_X[1] - FLOOR_LEN * (q + 1)` .. `HALL_X[1] - FLOOR_LEN * q`, y `STRIP_Y`, z top - 1 .. top. The west quarter (-269 .. -203) lies over the tunnel mouth (x -259 .. -249, below z 6).
- `sw_building()` replaces the four full slabs with these four. `ARMORY_X0` goes.

### Booths

- `BOOTH_FLOOR_INSET = 13.0`: the first booth's centre is that far west of its floor's east edge (engineering choice: an 11 m clear run for a rider from the pipe, and for a drop from the floor above). Then `BOOTH_DX` 6 m westward; the row's y is `STRIP_Y`'s middle (-21.5).
- `BOOTH_FLOORS` keeps its weapon lists and order per floor, but each floor entry names its quarter. After its weapons, each lower floor gets its suit booth: small floor `suit_light`, medium floor `suit_medium`, large floor `suit_heavy`. `SUIT_BOOTHS` goes. That gives top 4 booths, small 6 + 1, medium 6 + 1, large 8 + 1 (9 x 6 m fits the 66 m strip).
- Ground booths: unchanged (`LOWLAND_Z`, rows `BOOTH_ROWS_Y` from `BOOTH_X0` westward): melee and the arm items, grenades, mines. They stand south of the top floor's strip, in the open hall.
- `booths()` returns (name, x, y, floor top) in the order floors top -> large, then ground; each floor's suit booth after its weapons. Zone names unchanged (`booth_<name>`), so `course.cpp` `booths()` / `resolveCourseMap` need nothing.

### Pipe and arrival

- `PIPE_B = (-5.0, -22.5, 32.0)` (the axis over the strip; outer radius `PIPE_R + PIPE_WALL` stays clear of the north wall's inner face at -19); `PIPE_OPENING = {"y": (-26.0, -19.0), "z": (28.0, 36.0)}`.
- `TOP_FLOOR_ZONE = (-12.0, -5.0, -24.0, -19.0)` (the apron east of the first booth), span unchanged; `TOP_FLOOR_SPAWN = (-8.5, -21.5)`, spawn circle 2 m (inside the strip).

### Bots

`BOT_RANGE_Y = STRIP_Y[0] - 87.0` (-111; 87 m = today's range from the floors' edge, x -93, to the bots, x -180). `BOT_ZONES`: heavy (-236, `BOT_RANGE_Y`) r 3 (before the large floor's middle); medium_a (-141, ...) and medium_b (-133, ...) r 2 (8 m apart about the hall's middle); ring (-38, ...) r 5 (before the top floor's middle). z `BOT_ZONE_Z` unchanged.

### Texts (`steps.hpp`)

- k_booths message: "This is the armory. Step onto a booth to take its weapon: side arms on this floor, then small, medium and large weapons on the floors stepping down to the west, melee and throwables on the ground. Bigger weapons need heavier armour: each of those floors has its armour booth at its west end. The floors are open to the hall; jet up from there."
- k_tunnel message: "A tunnel leads north under the hills from the armory's ground floor, at the hall's west end below the large-weapons floor. Find its entrance."
- The director's refusal lines (`director.cpp`) stay true ("Take the medium armour on this floor first." on the medium floor; the heavy armour on the large-weapons floor).

### Public API sketch

No C++ API changes. Generator docstrings (tested by `gen_tutorial_test.py`):

```python
def floor_quarters():
    """(x0, x1, top) per strip floor, east to west: quarter q spans HALL_X[1] - FLOOR_LEN * (q + 1)
    to HALL_X[1] - FLOOR_LEN * q with top FLOOR_TOPS[3 - q]; every floor spans STRIP_Y in y."""

def booths():
    """(name, centre x, centre y, floor top) per booth: per strip floor (top to large) its weapons
    from BOOTH_FLOOR_INSET west of the floor's east edge, BOOTH_DX apart westward on STRIP_Y's
    middle, then that floor's suit booth; then the ground rows BOOTH_ROWS_Y from BOOTH_X0
    westward."""
```

## Acceptance criteria

1. Four floors, each 5 m deep along the north wall, each a quarter of the hall's length, tops 29/22/15/8 from east to west; the large floor is over the tunnel mouth.
2. Every weapon booth is on its category's floor (side arm top, small, medium, large; melee, arm items and throwables on the ground), every floor booth's pad inside its floor, no two pads overlap. The light, medium and heavy armour booths are on the small, medium and large floors.
3. The pipe ends over the top floor's middle; a rider leaving it lands on the top floor and reaches the top_floor zone.
4. The bot zones lie on the hall floor south of the floors, 87 m from the floors' south edge, heavy west, mediums in the middle, ring east.
5. Every suit walks from the hall floor into the tunnel.
6. `resolveCourseMap(tutorial map).problems` is empty.

## Test contract

- Floors: per quarter, a slab whose x span equals the quarter, y span `STRIP_Y` and top its `FLOOR_TOPS` entry (read the generator's constants through the baked structures, not literals). Tops strictly descend westward; the west quarter's x span contains `TUNNEL_X`.
- Booths: per weapon booth zone, its z span starts at its category's floor top and its footprint lies inside that floor's slab footprint (strip floors) or on `LOWLAND_Z` (ground). Pad footprints per floor are disjoint. The suit booths sit on the small/medium/large floors in that order.
- Pipe: the last segment's centre lies over the top floor's footprint, and its bottom (centre z - PIPE_R) equals the top floor's top within 1 mm. The east wall is solid outside the new opening (rewrite `TheEastWallIsSolidExceptAtThePipeOpening` against `PIPE_OPENING`). A sampled straight descent through the last 5 m of the pipe ends with the body inside the `top_floor` zone (course_dims maneuver, light suit, as `ThePipeRidesFromTheRoofTopToTheTopFloor` does).
- Bots: each bot zone's centre has y = the floors' south edge - 87 m (from the strip slab's own min y), lies on the hall floor (`spawnSurfaceHeight` = LOWLAND_Z), and has no linked spawn zone. x order: heavy < mediums < ring.
- `EverySuitWalksFromTheArmoryIntoTheTunnel` still passes.
- Director tests that read booth and bot zones from the map need no literal change; any that pinned old coordinates are rewritten to read the zones.
- Must not be tested: `BOOTH_FLOOR_INSET`'s value, exact booth x positions.
- Smoke: the director idle-ego run through k_booths -> k_bots on the new map (existing smoke).

## Playtest steps

Tutorial from k_armory (3D, 720p and 1080p for the texts):
1. Ride the pipe: you land on a 5 m wide top floor along the north wall and walk west past the side arms.
2. Drop west onto the small floor: its light armour booth is at its west end; the medium and large floors likewise.
3. The bots fly south of the floors: you can hit them from every floor; nothing blocks the view.
4. The tunnel entrance is under the large floor at the west end.

## Sequencing

1. Floors + booths + suit booths (sections Floors, Booths), regenerate, rewrite the armory tests. Green.
2. Pipe end + opening + top_floor zone and spawn; tests. Green.
3. Bot zones; test. Green.
4. Texts.
Runs after PLAN-tutorial-course-geometry and before PLAN-tutorial-pipe-dash and PLAN-tutorial-signs (same files).

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real (generator docstrings).
- [x] Every number has a source.
- [x] No new dependency edge violates MAP.md (map data only).
- [x] Simulation invariants hold (no engine change).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
