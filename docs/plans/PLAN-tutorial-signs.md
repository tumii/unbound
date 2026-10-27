# PLAN-tutorial-signs: letters A-F over the legs, name tags and stat blocks at every booth, glowing targets

Status: ready
Pair: normal
Backlog source: docs/backlog/PRIO1-tutorial-major-overhaul.md (tutorial playtest findings, developer 2026-10-27):
- "Better target visibility: have large letters A,b, c,.. over the pillars (tutor hints at the internal naming, so let's make it public) -> the target zone may get a glow to be better visible, same for the active letter; a logical step would be an F over the leaky pipe"
- "All weapons get a name tag on the wall behind them in large (readable from afar) and have a small block with their descriptions/stats (readable when standing directly before it)"
Concept sources: docs/GUIDELINES.md "Data, one source of truth" (names and stats come from the tables through PLAN-map-signs' `signLines`); guidance/unbound - progression.csv `,core tutorials,...`. No deviation.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

The player sees where to go. Big letters A to E stand over the pillars and the roof and F over the pipe; the active leg's letter and its target zone glow. In the armory every booth has its name on the wall behind it, readable from the hall, and a small stand with the weapon's or armour's numbers, readable up close. The tutor already says "pillar A"; now the world says it too.

## Scope

- In:
  - Map (`gen_tutorial.py`): the signs (six letters, a name tag and a stats sign per booth) and a stand per booth.
  - `Step::sign`: the active row's letter glows via `TutorialView::lit_sign` -> `FrameScene::lit_signs`.
  - `resolveCourseMap` checks that each named letter exists.
  - The course marker (target zone) gains glowing edges in 3D.
  - One text tweak (k_pipe names the F).
- Out: the sign engine (PLAN-map-signs, must have landed); lowercase letters; signs in 2D; any booth logic.

## Current state

- After PLAN-map-signs: `GameMap::signs` (`MapSign` with `SignContent`), manifest `signs`, `FrameScene::lit_signs`, 3D stroke text.
- After PLAN-tutorial-armory-strips: strip floors along the north wall (`STRIP_Y` -24..-19), `booths()` (name, x, y, floor top), ground rows `BOOTH_ROWS_Y`; booth pads `BOOTH_PAD` 2.5, `BOOTH_COLOR`.
- After PLAN-tutorial-course-geometry and -pipe-dash: pillars (`PILLARS`, `top_radius`, `stopper_h`), roof `ROOF_X` (70, 156.5), pipe `PIPE_A` -> `PIPE_B`.
- `ui::TutorialView::marker` (one target box) -> `shell/frame_assembly.cpp` ~437 -> `FrameScene::course_markers` -> `renderer3d_impl.cpp` ~1444 draws a translucent box (`addTranslucentOrientedBox`).
- `tutorial/course.hpp` `resolveCourseMap`, `CourseMap`; `tutorial/director.cpp` `rebuildView`.

## Design

### Map signs (`gen_tutorial.py` `signs()`, manifest key `signs`)

- Letters, text signs, no yaw (they turn to the camera), `LETTER_H = 6.0` m cap height, colour `LETTER_COLOR = [0.9, 0.9, 0.95, 1.0]`, no max distance. Engineering choices: readable across the course, the glow adds the emphasis.
  - "A", "B", "C", "D" over their pillars' centres at z `TOP_Z + p["stopper_h"] + LETTER_H`.
  - "E" over the roof at (`ROOF_X[1] - 8`, `-ROOF_HALF_Y + 4`, `TOP_Z + LETTER_H`), the corner leg E lands on.
  - "F" over the pipe's middle, `lerp(PIPE_A, PIPE_B, 0.5)`, z + `PIPE_R + LETTER_H`.
- Per booth of `booths()`:
  - a stand box: centre x = booth x, y = booth y + `BOOTH_PAD / 2 + STAND_GAP + STAND_DEPTH / 2`, from the floor top up `STAND_H`, half widths (`STAND_W / 2`, `STAND_DEPTH / 2`). `STAND_W = 1.4`, `STAND_DEPTH = 0.6`, `STAND_H = 1.1`, `STAND_GAP = 0.1` (engineering: a lectern behind the pad, clear of the north wall at y -19 on the strips);
  - a name sign: content `{"weapon": <name>, "show": "name"}` or `{"suit": <light|medium|heavy>, "show": "name"}` (from the booth's `suit_<x>` name), position (x, booth y + `BOOTH_PAD / 2 + TAG_BACK`, floor top + `TAG_Z`), `TAG_H = 0.4`, `TAG_BACK = 1.2`, `TAG_Z = 3.0`, `yaw_deg = -90` (facing the hall to the south), colour `BOOTH_COLOR`, `max_distance_mm` = mm(`TAG_RANGE` 60). On a strip floor the tag stands 0.05 m in front of the north wall;
  - a stats sign: `"show": "stats"`, position (x, stand's south face - 0.03, floor top + 0.75), `STATS_H = 0.06`, `yaw_deg = -90`, colour white, `max_distance_mm` = mm(`STATS_RANGE` 6).
  Name tags wrap at 14 characters (`signLines`), so at 0.4 m a tag is at most 4.5 m wide (booths are 6 m apart).
- `structures()` gains the stands (after the booth pads).

### Glow

- `Step` gains `std::string_view sign` (empty = none): k_leg_a "A", k_leg_b "B", k_leg_c "C", k_leg_d "D", k_leg_e "E", k_pipe "F", k_armory "F".
- `CourseMap` gains `std::array<std::optional<std::size_t>, k_phase_count> lit_sign`: the index into `map.signs` of the first `k_text` sign whose text equals `step(p).sign`. `resolveCourseMap` adds a last pass: for each row with a sign (phase order, each text once) and no such map sign, the line "sign \"<text>\" missing".
- `ui::TutorialView` gains `std::optional<std::size_t> lit_sign`: `lit_sign[active phase]`, nullopt without one and once completed.
- `shell/frame_assembly.cpp`: `FrameScene::lit_signs` = `{*tutorial.lit_sign}` when set, else empty.
- Target glow: `renderer3d_impl.cpp` draws, for each course marker, besides its translucent box, its 12 edges as boxes of `k_course_marker_edge_mm` (60 mm, engineering choice) square cross-section in the marker colour at `glowForAlpha(GlowLevel::k_bright, 1)`.

### Text

k_pipe message: "From the roof's south-west corner a leaky pipe -- the F -- runs down into the big building in the south-west: the armory. Go to its mouth."

### Public API sketch

```cpp
// tutorial/steps.hpp, Step
/// The text of the map sign that glows while this step is active (a k_text MapSign), empty =
/// none: k_leg_a..k_leg_e "A".."E", k_pipe and k_armory "F".
std::string_view sign;

// tutorial/course.hpp, CourseMap
/// Per phase: index into map.signs of the first k_text sign whose text is step(p).sign; nullopt
/// for rows without a sign.
std::array<std::optional<std::size_t>, k_phase_count> lit_sign{};
// resolveCourseMap \detail gains a last pass: per row with a non-empty sign (phase order, each
//   text once) without such a sign: "sign \"<text>\" missing".

// ui/tutorial_view.hpp, TutorialView
/// \brief The map sign that glows: index into the map's signs of the active row's letter
///   (CourseMap::lit_sign); nullopt for a row without one and once completed.
std::optional<std::size_t> lit_sign;

// render/renderer_api.hpp, CourseMarker \brief gains: "drawn in 3D as a translucent box with its
//   twelve edges glowing (GlowLevel::k_bright, k_course_marker_edge_mm thick)".
```

## Acceptance criteria

1. Over pillars A-D, the roof's south-east part and the pipe's middle stand the letters A-F, 6 m tall, readable from each leg's start.
2. During legs A-E, the pipe and the pipe ride, exactly the active leg's letter glows and the target zone's box has glowing edges; nothing glows before leg A or once the course is complete.
3. Every booth (floors and ground) has its name tag above and behind it, readable from about 60 m, and a stand with its stats readable within about 6 m. Weapon booths show weapon stats, armour booths suit stats. The numbers equal the loadout screen's for the same weapon or suit.
4. Name tags do not overlap neighbouring tags at 1280x720 or 1920x1080 from in front of the floor.
5. `resolveCourseMap(tutorial map).problems` is empty, and a map missing a letter names it.

## Test contract

- Map (`map_test.cc`, signs read from the baked map):
  - for each pillar, a text sign with its letter whose x/y lies within the pillar's top radius and whose z exceeds the stopper's top; "E" over the roof's footprint above TOP_Z; "F" within 2 m (x/y) of the pipe axis midpoint and above the pipe;
  - per booth zone, exactly one name sign and one stats sign of that booth's weapon or suit (content source and token), both facing -y. The name sign is above and north of the pad, the stats sign on the south face of a solid stand behind the pad. Stand footprints never overlap a pad or another stand.
- `resolveCourseMap`: a map without "C" reports `sign "C" missing`; on the tutorial map `lit_sign[k_leg_c]` indexes a text sign "C".
- Director: `view().lit_sign` equals `lit_sign[phase]` for every leg row, k_pipe and k_armory; nullopt for k_roof and k_map; nullopt once completed.
- Frame assembly: `lit_signs` mirrors `tutorial.lit_sign` (one element or none).
- Renderer: not unit-tested (GPU); scene-viewer shots of pillar A with its letter lit and of a booth floor for the art critic.
- Must not be tested: sign sizes and colours, the letter heights, the edge thickness.
- Smoke: the director idle-ego run from k_roof through k_leg_a: lit_sign switches from none to "A".

## Playtest steps

Tutorial from k_roof, 3D, 720p and 1080p:
1. On the roof: a big A over pillar A, glowing; the target box's edges glow. At pillar A, A stops glowing and B glows.
2. The pipe: an F over its middle glows during the pipe steps.
3. Armory: from the hall, each booth's name is readable on the wall; at a booth the stand shows its numbers; they match the loadout screen (N).
4. Medium armour booth: suit numbers (armor, energy, ...).
Wrong: letters missing, all letters glowing, tags overlapping. Over-corrected: glow so strong it hides the pillar.

## Sequencing

1. Map: stands + signs (`gen_tutorial.py`), regenerate, map tests. Green (no code reads signs yet beyond the renderer).
2. `Step::sign`, `CourseMap::lit_sign`, resolveCourseMap pass, `TutorialView::lit_sign`, director, frame assembly; tests.
3. Marker edge glow in renderer3d_impl.cpp.
4. k_pipe text.
Requires PLAN-map-signs, PLAN-tutorial-armory-strips and PLAN-tutorial-pipe-dash to have landed; last in the tutorial map chain.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source (engineering choices named).
- [x] No new dependency edge violates MAP.md (tutorial -> world for GameMap::signs, ui; shell -> ui).
- [x] Simulation invariants hold (presentation only).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
