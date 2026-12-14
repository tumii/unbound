# PLAN-advent-09-asm: video 09 "throwables", the lesson file and the render

Status: ready
Pair: low (one JSON file and a notes section; every text, window and mark is written below)
Backlog source: `docs/backlog/advent-laerning-throwables.md`, refined in `docs/plans/PLAN-RUNWAY-advent-learn.md`:
- piece L-09-asm;
- the video 09 storyboard;
- the bullet table with its measured widths;
- the summary rows.

Concept sources: as the 09 scene plans (`tools/capture/advent/09/SCENES.md`).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Waits for

Nothing. All three 09 footage pieces are on `main` (main at 30a7750).

## Goal

Video 09 teaches throwables in three points:
1. the five chassis;
2. the four payloads;
3. the two deployables.

After the points come the summary and the ad. `lesson.py 09` renders it from `tools/capture/advent/09/lesson.json` and the 09 captures. This plan writes that file and checks the render.

## Scope

- In:
  - `tools/capture/advent/09/lesson.json`;
  - a "Lesson" section at the end of `tools/capture/advent/09/SCENES.md`: the segment list, the expected and measured length, the render command and the stills viewed.
- Out:
  - changes to `lesson.py`, `series.json`, the scene scripts, the tracks or the captures;
  - the main checkout's `generated/advent/final/09.mp4`: the orchestrator renders it from `main` after the merge, as for 08;
  - the recaptures that issues 26-12-14-09, -10 and -11 ask for (see Out of scope / follow-ups).

## Current state

- **Lesson format** (`tools/capture/advent/LESSON.md`, `load_lesson` in `lesson.py`):
  - splits carry `point`, `body` and `note` (each a list of 1–6 lines; each line at most 328 px: body at 30 px, note at 26 px, measured by `text_width`), plus optional `marks` (`{"from_ms", "to_ms", "kind": "fast"|"slow", "label"}`, label at most 6 characters, `in_ms <= from_ms < to_ms <= out_ms`);
  - the keyword is the segment's point's entry in `points`, wrapped at 40 px bold to 328 px;
  - `summary` takes 1–6 rows: the key at most 19 characters and 520 px, the body at most 52 characters and 1000 px at 38 px;
  - the panel's last baseline must be at most 1040.
- **Timing** (`series.json`): logo 2000, title 1500, ad 4000, fade 300. `length = logo + title + Σ segments + summary + ad − (runs + 3)·fade`, where runs counts the first segment and every point change. `09` need not be in `series.json`.
- **Captures** (`09/SCENES.md`, ffprobe raw lengths in ms):

  | capture | raw | capture | raw |
  |---|---|---|---|
  | `c1a` | 2317 | `c2a_pov`, `c2b_pov`, `c2c_pov` | 2017 each |
  | `c1b` | 2917 | `c2a_in`, `c2b_in`, `c2c_in` | 1717 each |
  | `c1c` | 4317 | `c2d_pov`, `c2d_tp` | 5383 each |
  | `c1d`, `c1e` | 6117 each | `c3a_pov` | 4833 |
  |  |  | `c3b_pov`, `c3b_tp` | 4900 each |

- **Speed spans and their raw times** (`09/SCENES.md`). Raw time under a ramp is the integral of 1/speed along a smoothstep (`src/unbound/replay/time_remap.hpp`), so a 200 ms ramp between 100 and 200 % costs about 141 raw ms.
  - `c2d_tp` and `c2d_pov` run at 200 % from recording 1500 (ramp 200) and are back at 100 % from 4700 (ramp 200). The fast span starts at raw 1500; the ramp out runs from raw 3141 to 3282.
    - Measured: the bounce falls at raw 3500–3530 and the doorway crossing at about raw 4820.
  - `c3a_pov` runs at 200 % from recording 1000 (ramp 200) and is back from 3300 (ramp 200). The fast span starts at raw 1000; the ramp out runs from raw 2191 to 2332.
    - Measured: the HoF is in the bay at about raw 2180, and the knowledge tag holds on the wall from about raw 2200 to the end.
  - `c3b_pov` and `c3b_tp` (capture from recording 2500) run at 25 % from recording 3400 (ramp 100) and are back from 3800 (ramp 100). The slow span starts at raw 900.
    - Measured in `c3b_tp`: the first shell leaves at raw 1060, and the bursts start at raw 2033, 3050, 3750 and 4450.
- **Camera changes since the scene plans:**
  - `c3b_pov` is a fixed eye just ahead of the HoF, not its first person: from beside the flag, the banner hid the doorway;
  - `c1b` cuts at raw 1700 to a fixed eye in the stand's centre for the bouncy's burst;
  - in `c2a` the capper's pieces carry past the flag; the body never lies in the corridor.
- **The main checkout's `generated/advent/09/`** holds only the five point-1 captures today. The point-2 and point-3 captures were made in worktrees that no longer exist. Every 09 capture script needs a display and calls `./play`, an untracked symlink that worktrees lack.
- **Panel text widths**, measured with `lesson.text_width`:
  - keywords at 40 px bold: "chassis" 143, "payload" 158, "or a deployable" 307;
  - summary keys at 48 px bold: 171, 190 and 263 px (limit 520);
  - every body line at 30 px and every note at 26 px is in the runway's bullet table, all at most 324 px;
  - summary bodies at 38 px: 794, 633 and 560 px.

## Design

### Header

- `logo_from`: `"core.player"` (the runway's series table);
- `kicker`: `"today we learn about"`;
- `title`: `"throwables"`;
- `points`: `["chassis", "payload", "or a deployable"]`;
- `summary_ms`: 7000;
- `summary`:

  | key | body |
  |---|---|
  | `chassis` | `impact, bouncy, sticky, mine or ground mine` |
  | `payload` | `explosive, impulse, shock or rubber` |
  | `deployable` | `a marker or a protector instead` |

### Bodies and notes

The body is a growing list within a point (the developer's decision): each segment's body is every bullet of its point so far, newest last. There is no highlight of the newest line.

| segment | body (list) | note (list) |
|---|---|---|
| 1 | `impact: bursts on hit` | `same arc for all` |
| 2 | + `bouncy: bounces, 2 s` | `same arc for all` |
| 3 | + `sticky: sticks, 2 s` | `same arc for all` |
| 4 | + `mine: hovers, on touch` | `armed after 3 s` |
| 5 | + `ground mine: on touch` | `armed after 3 s` |
| 6, 7 | `explosive: damage` | `capper: 20 % armour` |
| 8 | + `impulse: pushes` | `capper: 40 % armour` |
| 9 | + `shock: drains, no grab` | `capper: 40 % armour` |
| 10, 11 | + `rubber: a bounce pad` | `lasts 5 s` |
| 12 | `marker: spots enemies` | `seen through walls` |
| 13, 14 | + `protector: kills shells` | `shells, discs, grenades` |

"+" means the previous segment's list plus this line. So segment 5's body is all five chassis lines; segments 10 and 11 carry all four payload lines; segments 13 and 14 carry both deployable lines.

Panel fit, at its tallest (segment 5): keyword baseline 190; five body lines at 254–422; note at 494. That is under 1040.

### Segments (all splits; no `hold_ms`, boxes, pointers or spotlights)

| # | file | in–out | point | marks |
|---|---|---|---|---|
| 1 | `c1a.mp4` | 100–2300 | 1 | |
| 2 | `c1b.mp4` | 100–2900 | 1 | |
| 3 | `c1c.mp4` | 100–4300 | 1 | |
| 4 | `c1d.mp4` | 1500–6100 | 1 | |
| 5 | `c1e.mp4` | 1500–6100 | 1 | |
| 6 | `c2a_pov.mp4` | 100–2000 | 2 | |
| 7 | `c2a_in.mp4` | 100–1700 | 2 | |
| 8 | `c2b_in.mp4` | 100–1700 | 2 | |
| 9 | `c2c_in.mp4` | 100–1700 | 2 | |
| 10 | `c2d_tp.mp4` | 100–5366 | 2 | fast `x2` 1500–3210 |
| 11 | `c2d_pov.mp4` | 3300–5366 | 2 | |
| 12 | `c3a_pov.mp4` | 300–4816 | 3 | fast `x2` 1000–2260 |
| 13 | `c3b_pov.mp4` | 700–2500 | 3 | slow `x0.25` 900–2400 |
| 14 | `c3b_tp.mp4` | 2500–4883 | 3 | |

Where the numbers come from:
- **Windows** end at most at the raw length minus 17 ms, as in 08.
  - Segments 4 and 5 start at 1500. By then the mine hovers in the doorway (settled at recording 1780) or lies on the floor (850), and each ends 0.7 s after its burst (recording 5380 and 5390).
  - Segment 6 is the HoF's throw in first person (F lit at raw 570–720, burst at raw 1440). Segment 7 shows the explosive's result from the inside eye. Segments 8 and 9 show only the inside eye, so 2a–2c compare from one camera.
  - Segment 11 starts after segment 10's fast span (ramp out ends at raw 3282). It covers the bounce (raw 3500–3530) and the doorway crossing (about raw 4820) in first person.
  - Segment 13 carries the first shell in slow motion (it leaves at raw 1060 and bursts at 2033). Segment 14 carries the other three bursts (3050, 3750, 4450) from the corridor eye, at 100 %.
- **Mark edges** follow 08's rule: a mark starts where its ramp in starts and ends halfway through its ramp out.
  - Segment 10: the ramp out runs 3141–3282, so the mark ends at 3210.
  - Segment 12: the ramp out runs 2191–2332, so the mark ends at 2260.
  - Segment 13: the slow span starts at 900. It ends about 50 ms later than the average-speed estimate of raw 2260 (`SCENES.md`), and its 100 ms ramp out to 100 % takes about 160–200 raw ms, so halfway is about 2400.

### Length

- Point 1: 2200 + 2800 + 4200 + 4600 + 4600 = 18400.
- Point 2: 1900 + 1600 + 1600 + 1600 + 5266 + 2066 = 14032.
- Point 3: 4516 + 1800 + 2383 = 8699.
- Σ = 41131; runs = 3.
- **Expected length:** 2000 + 1500 + 41131 + 7000 + 4000 − 6·300 = 53831 ms (53.8 s). The runway aimed at about 55 s.

## Blast radius

No target and no code change: 2 files in `tools/capture/advent/09/`, about 20–30 coder turns, most of them on the render and the stills.

## Derived data

None in the tree. The final mp4 is rendered from `main` after the merge.

## Acceptance criteria

- `tools/capture/advent/09/lesson.json` holds exactly the header, the 14 segments (order, files, windows, points, bodies, notes, marks) and the summary above, and no `outro` or `coda`.
- `python3 tools/capture/advent/lesson.py 09 --dry-run` exits 0 against the main checkout's `generated/advent/09`.
- A full render with `--out generated/advent/final/09.mp4` (in the worktree, `--sections` left at its default, the main checkout's `generated/advent/09`) exits 0.
  - Its length (ffprobe) is 53831 ms within one frame per join, or the recomputed value after a raw-length adjustment (Sequencing 1).
  - The Lesson section of `SCENES.md` records it.
- Stills of the render, each named in `SCENES.md` with what it shows:
  - the title card ("today we learn about / throwables / in unbound");
  - segment 1: "1 / 3", "chassis", one bullet and the note "same arc for all";
  - segment 5: five bullets and "armed after 3 s", inside the panel;
  - segment 6: "2 / 3", "payload", the note "capper: 20 % armour";
  - segment 10 during its `x2` mark;
  - segment 12 during its `x2` mark, and again after it with the knowledge tag on the wall;
  - segment 13 during its `x0.25` mark;
  - segment 14 with a burst outside the doorway;
  - the summary (three rows inside the margins).
- No other file changes. `tools/run_tests.sh` and the three merge-gate scripts exit 0.

## Test contract

None: there is no code. `lesson.py --dry-run` (`load_lesson`) validates the file.

## Playtest steps

P-REP-92 (video 09, "throwables", the whole video). It supersedes the footage steps P-REP-89, -90 and -91 if they are in `docs/PLAYTEST.md`; the orchestrator deletes them at merge.
1. From the main checkout, with a display, run `tools/capture/advent/09/chassis.sh`, `payload.sh` and `deploy.sh`, then `python3 tools/capture/advent/lesson.py 09`.
2. Watch `generated/advent/final/09.mp4` (54 s) at 1080p.
   - Correct:
     - the logo from CORE player colour to green, then "today we learn about / throwables / in unbound";
     - point 1: five shots, the bullet list growing by one chassis per shot;
     - point 2: the throw in first person, then three runs of the light from the same inside camera with different endings, then the rubber bounce with `x2` over the rise and fall;
     - point 3: the marker shot with `x2` over the walk to the side room, then the protector with the first shell at `x0.25`;
     - the summary with three rows;
     - the ad.
   - Wrong:
     - a speed mark while the shot plays at 100 %;
     - a line past the column's right edge;
     - a fade between shots of the same point.
   - Texts: to change them, edit `lesson.json` and re-run the last command; that needs no plan.

## Sequencing

1. Captures. The main checkout's `generated/advent/09/` must hold all 15 files of the segment table; today it holds the five `c1*` files.
   - Run `payload.sh` and `deploy.sh` (and `chassis.sh`, if a `c1*` file is missing) from the main checkout with a display. The orchestrator runs them before spawning the coder if the coder has no display. In a worktree, `./play` must be linked first.
   - Compare each raw length with the Current-state table. If one differs by more than 17 ms, set that segment's `out_ms` to the new length minus 17 and recompute the length line.
2. Write `lesson.json`, then run the dry run.
3. Render into the worktree, view the stills, and write the Lesson section of `SCENES.md`.

## Out of scope / follow-ups

- **Recaptures** after the art critics' issues are fixed, followed by a re-render (no plan needed for the re-render):
  - 26-12-14-09: a marked enemy has no cue of its own (`c3a_pov`);
  - 26-12-14-10: a rubber patch on a slope sinks into the terrain (`c2d_tp`);
  - 26-12-14-11: shock shares CORE's cyan (`c2c_in`).
- **Trims**, if the developer finds 54 s too long:
  - drop segment 7 (−1.6 s);
  - drop segment 11 (−2.1 s).

## Open questions

None. The developer decided the growing bullet list with no highlight, and the capper armour of 20 % / 40 %, which the notes state openly.

## Ready checklist (planner)

- [x] No function; the file follows `load_lesson`'s contract (`LESSON.md`).
- [x] Every number has a source:
  - timing from `series.json`;
  - raw lengths, speed spans and burst times from `09/SCENES.md`;
  - text widths from `lesson.py`'s `text_width` (the runway's table, plus the keywords and the summary here).
- [x] Mark limits (label ≤ 6 characters, inside the window) and the panel height checked against `LESSON.md`.
- [x] Length recomputed from the windows.
- [x] P-REP-92 is free (the highest step in `docs/PLAYTEST.md` is P-REP-88; 89–91 were named by the scene plans). No coder step says "with tests".
- [x] No dependency edge, no target, 2 files.
- [x] Open questions empty.
