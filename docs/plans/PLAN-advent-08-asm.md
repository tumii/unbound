# PLAN-advent-08-asm: video 08 "the arm slot", the lesson file and the render

Status: ready
Pair: low: one JSON file and a notes section, with every text, window, mark, box and pointer written below
Backlog source: `docs/backlog/advent-learning-arm-slot.md` (the slide texts), refined in `docs/plans/PLAN-RUNWAY-advent-learn.md` (piece L-08-asm, the learning-video template, the video 08 storyboard and its summary rows)
Concept sources: as the 08 scene plans (`tools/capture/advent/08/SCENES.md`).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Waits for

Nothing: every 08 footage piece is merged (the coda at 6e88fa7).

The grapple aim help in a first-person replay follow is merged; issue 26-12-13-09 is closed.
- Probe `probes/learn08-asm-1/`, BASE 7745e28, re-shot `c4_pov` with no source change.
- Length: 5000 ms, unchanged.
- At raw 600: the red X at the aim line's end, beside the orb.
- At raw 1500: the line ends in the orb, in a magenta dot.
- The F badge is lit at raw 600.
- So point 4 keeps "with visual guidance" (the developer's decision). Sequencing 1 re-shoots `c4_pov` in the main checkout with the other captures.

## Goal

Video 08 teaches the arm slot in four points: throw and place, grab and return, the weapon arm and the grapple arm.
- The four points are followed by a design note, the summary, a coda design note with "... except shenanigans", and the ad.
- `lesson.py 08` renders it from `tools/capture/advent/08/lesson.json` and the 08 captures. This plan writes that file and checks the render.

## Scope

- In:
  - `tools/capture/advent/08/lesson.json`;
  - a "Lesson" section at the end of `tools/capture/advent/08/SCENES.md`: the segment list, the expected length, the render command and the stills viewed.
- Out:
  - changes to `lesson.py`, `series.json`, the scene scripts, tracks or captures;
  - the main checkout's `generated/advent/final/08.mp4`: the orchestrator renders it from `main` after the merge, as for 07.

## Current state

- **Lesson format** (`tools/capture/advent/LESSON.md`, `load_lesson` in `lesson.py`):
  - splits with `marks`, `pointers` (`{"y", "text"}`, at most 2) and `boxes` (`{"x","y","w","h","from_ms","to_ms"}`, 4 px outline drawn inside the rectangle);
  - `design` segments `{"design": {"heading", "lines"}, "left", "right", "duration_ms", "hold_ms"}`;
  - `coda`: 1–2 design segments after the summary; it excludes `outro`.
- **Pointer limits:** the pointer's last baseline is at most 1040, and its first baseline is y + 9. So a one-line pointer reaches at most y 1031, and a two-line pointer at most y 999.
- **Timing** (`series.json`): logo 2000, title 1500, ad 4000, fade 300.
  - `length = logo + title + Σ segments + summary + ad − (runs + 3)·fade`;
  - add `Σ coda − len(coda)·fade` for the coda;
  - runs count every point change and every design segment.
- **Captures** (`08/SCENES.md`, ffprobe raw lengths):

  | capture | raw | capture | raw |
  |---|---|---|---|
  | `c1a_pov`, `c1a_tp` | 3517 each | `c2c` | 4617 |
  | `c1a_in` | 3817 | `c3a_pov` | 2516 |
  | `c1b_pov` | 2917 | `c3a` | 4016 |
  | `c1b_tp` | 2983 | `c3b_pov` | 8416 |
  | `c1c` | 2617 | `c3c_pov` | 2117 |
  | `c1d_pov` | 2517 | `c3c` | 4483 |
  | `c1d_tp` | 4517 | `c4_pov` | 5000 |
  | `c2a_pov`, `c2a_tp` | 2667 each | `c4_tp` | 4550 |
  | `c2b` | 3417 | `cn_b`, `cn_d` | 4983, 5483 |
  |  |  | `c_coda_pov`, `c_coda_tp` | 5016 each |

- **HUD rectangles in a 1536x1080 `keys` capture** (`08/SCENES.md`):
  - the F badge is `1324,1038,22,20`;
  - the weapons element's arm row (the flag row in `c2a`, the rail row in `c3c`) is `1344,1028,182,36`.

  Issue 26-12-13-08: the arm row reads dim when lit, and is unlit while a flag is carried. The developer's decision is to point at it as it is.
- **The main checkout's `generated/advent/08/`** holds no capture today. Every 08 script needs a display.

## Design

### Header

- `logo_from`: `"core.effect"`;
- `kicker`: `"today we learn about"`;
- `title`: `"the arm slot"`;
- `points`: `["throw & place", "grab & return", "weapon arm", "grapple arm"]`;
- `summary_ms`: 9000;
- `summary` (the runway's rows):

  | key | body |
  |---|---|
  | `throw & place` | `arm key: hold to wind up, release to throw` |
  | `grab & return` | `the arm grabs or returns a flag, not both` |
  | `weapon arm` | `any light weapon or the rail, laser-guided` |
  | `grapple arm` | `release to fire, press again to let go` |

### Panel bodies (lists, one string per line, from the draft)

- point 1: `["arm key:", "wind up and", "throw (on release)"]`;
- point 2: `["grab/return flag:", "reaches automatically", "for the flag"]`;
- point 3: `["arm key:", "select weapon"]`;
- point 4: `["arm key:", "wind up and", "fire (on release)"]`.

Every body, note and pointer text is the draft's (`docs/backlog/advent-learning-arm-slot.md`), verbatim, except the rail pointer (see Pointers).

### Segments (all splits except the design card; no `hold_ms` on splits)

- Each window runs from `in_ms` 100 to the raw length minus 17 ms, unless the table says otherwise.
- **Box B** is the F badge rectangle widened by 6 px on each side: `{"x": 1318, "y": 1032, "w": 34, "h": 32}`. The 4 px outline sits around the badge and does not cover it.
- **Mark edges** follow 07's rule: a mark starts where its ramp in starts and ends halfway through its ramp out (ramps from `SCENES.md`'s speed spans).

| # | file | in–out | point | note (list) | marks | boxes (B, from–to) | pointer |
|---|---|---|---|---|---|---|---|
| 1 | `c1a_pov.mp4` | 100–3500 | 1 | `minimum windup on tap` | | 2200–2900 | |
| 2 | `c1a_tp.mp4` | 100–3500 | 1 | `minimum windup on tap` | | 2200–2900 | |
| 3 | `c1a_in.mp4` | 100–3800 | 1 | `minimum windup on tap` | | | |
| 4 | `c1b_pov.mp4` | 100–2900 | 1 | `can be held indefinitely` | | 190–2300 | |
| 5 | `c1b_tp.mp4` | 100–2966 | 1 | `can be held indefinitely` | fast `x2` 1100–2100 | 100–700 | |
| 6 | `c1c.mp4` | 100–2600 | 1 | `also places deployables` | | | |
| 7 | `c1d_pov.mp4` | 100–2500 | 1 | `also throws the flag` | | | |
| 8 | `c1d_tp.mp4` | 100–4500 | 1 | `also throws the flag` | | | |
| 9 | `c2a_pov.mp4` | 100–2650 | 2 | `can grab enemy flag` | slow `x0.5` 940–1940 | | |
| 10 | `c2a_tp.mp4` | 100–2650 | 2 | `can grab enemy flag` | slow `x0.5` 940–1940 | | y 1031 `flag replaces equipped` |
| 11 | `c2b.mp4` | 100–3400 | 2 | `can return own flag` | | | |
| 12 | `c2c.mp4` | 100–4600 | 2 | `not both at once` | | | |
| 13 | `c3a_pov.mp4` | 100–2499 | 3 | `equip any light weapon` | | 300–1300 | |
| 14 | `c3a.mp4` | 100–3999 | 3 | `equip any light weapon` | | | |
| 15 | `c3b_pov.mp4` | 100–8300 | 3 | `with ballistic guidance` | fast `x2` 300–750, 1484–2235, 3168–3819, 4952–5453 | | |
| 16 | `c3c_pov.mp4` | 100–2100 | 3 | `unique weapon: rail` | | | y 1031 `slugs refill like grenades` |
| 17 | `c3c.mp4` | 100–4466 | 3 | `unique weapon: rail` | fast `x2` 2100–3800 | | |
| 18 | `c4_pov.mp4` | 100–4983 | 4 | `with visual guidance` | fast `x2` 2600–3600 | 190–1990, 3900–4200 | |
| 19 | `c4_tp.mp4` | 100–4533 | 4 | `tap to sever` | fast `x2` 1100–2100 | | |
| 20 | design card (below) | `duration_ms` 4800, `hold_ms` 2200 | | | | | |

Where each number comes from:
- **Box times** (raw ms; the time rule recording = scene − 10, raw = recording − the capture's start):
  - 1/2: tap 2290, F lit to 2440, sticky leaves 2850;
  - 4: key held 190–2190, sticky leaves 2260;
  - 5: held until raw 690;
  - 13: F lit from about 350;
  - 18: F lit 190–1990 and 3924–4074.
- **`c3b_pov` marks** are its speed spans, mapped from recording to raw ms with each 100 ms ramp at its average speed:
  - 200 % at raw 367–717, 1551–2201, 3235–3785 and 5019–5419;
  - ramps in at 300, 1484, 3168 and 4952;
  - ramps out end at 784, 2268, 3852 and 5486.
- **`c3b_pov` window:** it ends at 8300, after the air burst fades (`SCENES.md`: fades by 8200).
- **Pointers:**
  - Both point at y 1031, the highest row a one-line pointer may use. It lies inside the arm row (y 1028–1064).
  - The rail text is one line, "slugs refill like grenades" (295.5 px). The draft's "slugs regenerate like grenades" is 377 px. As two lines it could reach only y 999, the row above.
  - The flag pointer sits on shot 10, not 9, to keep shot 9 under the reading rule.
  - Both shots carry the `keys` HUD, so the row is at the same place.

### Design card (segment 20, before the summary)

```json
{"design": {"heading": "design note",
            "lines": ["arm holds all advanced mobility + flagplay options",
                      {"text": "no flag play without utility arm configuration => no grapple cap", "level": 1},
                      {"text": "not an option on outbound routes: impulse grenades, rubber grenades", "level": 1}]},
 "left": {"file": "cn_b.mp4", "in_ms": 100}, "right": {"file": "cn_d.mp4", "in_ms": 100},
 "duration_ms": 4800, "hold_ms": 2200}
```

### Coda

```json
"coda": [{"design": {"heading": "design note",
                     "lines": ["arm holds all advanced mobility + flagplay options",
                               {"text": "no grapple cap", "level": 1, "accent": "... except shenanigans"}]},
          "left": {"file": "c_coda_pov.mp4", "in_ms": 100}, "right": {"file": "c_coda_tp.mp4", "in_ms": 100},
          "duration_ms": 4800}]
```

Both clips need a raw length of at least 4900 (measured: 5016). If a measured `c_coda_*` is shorter, set `duration_ms` to that raw length minus 117 and recompute the length line.

### Fit (computed with `lesson.py`'s `text_width`)

The sanity value reproduced: "directional jetting" at 48 px bold is 432.0.
- **Keywords at 40 px bold:** 277.0, 272.2, 249.6 and 244.7 (limit 328).
- **Body lines at 30 px** (limit 328): the widest is "reaches automatically" at 308.0 ("throw (on release)" 255.9).
- **Note lines at 26 px** (limit 328): the widest is "minimum windup on tap" at 301.8.
- **Pointer texts at 26 px** (limit 328): 278.1 and 295.5.
- **Panel:** the deepest is point 2's, with 3 body lines and 1 note line: last baseline 190 + 64 + 2·42 + 72 = 410. A pointer at 1031 needs at least 451, which holds.
- **Design card:**
  - level 0 is 1201.3 px from x 160 (limit 1600);
  - the level-1 lines are 1128.7 and 1270.8 px from x 240 (limit 1520);
  - the coda's accent ends at x 913.6 (limit 1760);
  - baselines are 170, 224 and 278 (limit 500).
- **Summary keys** (≤ 19 characters, ≤ 520 px): 13/332.4, 13/326.6, 10/299.5 and 11/293.7.
- **Summary bodies** (≤ 52 characters, ≤ 1000 px): 42/754.6, 41/725.4, 42/733.7 and 38/629.6.
- `title` "the arm slot" (291.9 px at 48 bold) is in the logo alphabet. Every text is printable ASCII.

### Reading rule (as 06 and 07: new tokens ÷ visible seconds ≤ 5; a faded end costs 300 ms)

- Shot 1: 8 + 4 tokens over 3.1 s = 3.9/s.
- Shot 9: 7 + 4 over 2.25 s = 4.9/s.
- Shot 10: the pointer's 3 tokens over 2.55 s.
- Shot 13: 4 + 4 over 2.1 s = 3.8/s.
- Shot 16: 3 + 4 over 2.0 s = 3.5/s.
- Shot 18: 8 + 3 over 4.58 s = 2.4/s.
- Every other shot has 1–5 new tokens over at least 2.4 s.
- **Design card:** 31 tokens over 4.8 + 2.2 − 0.6 = 6.4 s = 4.8/s. That sets `hold_ms` at 2200.
- **Coda:** 16 tokens over 4.2 s = 3.8/s.
- **Summary:** 42 tokens. (9000 − 600)/1000 × 5 = 42, which sets `summary_ms` at 9000.

### Length

- Point 1: 3400 + 3400 + 3700 + 2800 + 2866 + 2500 + 2400 + 4400 = 25466.
- Point 2: 2550 + 2550 + 3300 + 4500 = 12900.
- Point 3: 2399 + 3899 + 8200 + 2000 + 4366 = 20864.
- Point 4: 4883 + 4433 = 9316.
- Design card: 7000.
- Σ = 75546; runs = 5 (four points and the design card).
- Body: 2000 + 1500 + 75546 + 9000 + 4000 − 8·300 = 89646.
- Coda: 4800 − 300 = 4500.
- **Expected length: 94146 ms (94.1 s)**, inside the runway's 85–95 s. No shot is dropped.

## Blast radius

No target and no code change: 2 files in `tools/capture/advent/08/`, about 25–35 coder turns, most of them on the render and the stills.

## Derived data

None in the tree. The final mp4 is rendered from `main` after the merge.

## Acceptance criteria

- `tools/capture/advent/08/lesson.json` holds exactly the header, the 20 segments (order, files, windows, points, bodies, notes, marks, boxes, pointers, the design card), the summary and the coda above, and no `outro`.
- `python3 tools/capture/advent/lesson.py 08 --dry-run` exits 0 against the main checkout's `generated/advent/08`.
- A full render with `--out generated/advent/final/08.mp4` (in the worktree) exits 0.
  - Its length (ffprobe) is 94146 ms within one frame per join, or the recomputed value after a raw-length adjustment (Sequencing 1).
  - The Lesson section of `SCENES.md` records it.
- Stills of the render, each named in `SCENES.md` with what it shows:
  - the title card ("today we learn about / the arm slot / in unbound");
  - segment 1 inside its box (green outline around the lit F badge, "1 / 4", "throw & place");
  - segment 5 during its `x2` mark;
  - segment 10 with the pointer's arrow at the arm row and its text;
  - segment 15 during a mark;
  - segment 16 with the rail pointer;
  - segment 18 at its raw 600: the red X beside the orb and the box;
  - segment 18 at its raw 1500: the aim line ending in the orb;
  - the design card (text top, `cn_b` left and `cn_d` right);
  - the summary (four rows inside the margins);
  - the coda card with the green "... except shenanigans".
- No other file changes. `tools/run_tests.sh` and the three merge-gate scripts exit 0.

## Test contract

None: there is no code. `lesson.py --dry-run` (`load_lesson`) validates the file.

## Playtest steps

P-REP-82 covers video 08, "the arm slot", the whole video.
1. From the main checkout with a display, run these in order:
   - `tools/capture/advent/08/throw.sh`, `flag.sh`, `weapon.sh`, `grapple.sh`, `notes.sh` and `coda.sh`;
   - then `python3 tools/capture/advent/lesson.py 08`.
2. Watch `generated/advent/final/08.mp4` (94 s) at 1080p.
- Correct:
  - the logo from CORE effect colour to green, then "today we learn about / the arm slot / in unbound";
  - point 1: eight shots cut together, a green box around the F key when it is pressed, `x2` while the heavy dies;
  - point 2: four shots, `x0.5` at the grab, an arrow at the weapon list's bottom row reading "flag replaces equipped";
  - point 3: five shots, the arrow "slugs refill like grenades" in the rail shot;
  - point 4: the grapple with the aim line ending in an X, then in the orb, and the rope cut over the roof;
  - the design note with the two tutorial jumps;
  - the summary;
  - the coda card with the swoop and the green "... except shenanigans";
  - the ad.
- Wrong:
  - a box or pointer that points at the wrong place;
  - a speed mark while the shot plays at 100 %;
  - text past the column's right edge;
  - a fade between shots of the same point.
- Texts: to change them, edit `lesson.json` and re-run the last command; that needs no plan.

These steps supersede none, but P-REP-77 to -81 become its inputs. The orchestrator may fold them in at merge.

## Sequencing

1. Captures. The main checkout's `generated/advent/08/` must hold all 25 files of the segment, design and coda tables. Today it holds none.
   - Run the six 08 scripts from the main checkout with a display. The orchestrator runs them before spawning the coder if the coder has no display.
   - Compare each raw length with the table. If one differs by more than 17 ms, set that `out_ms` to the new length minus 17 and recompute the length line.
2. Write `lesson.json`; run the dry run.
3. Render into the worktree, view the stills, and write the Lesson section of `SCENES.md`.

## Open questions

None. The developer decided: keep "with visual guidance" (the aim help now shows, probe `learn08-asm-1`); point at the arm row as it is.

## Out of scope / follow-ups

- **Trims**, if the developer finds 94 s too long after watching:
  - drop `c1a_in` (−3.7 s);
  - end `c3b_pov` after the high shot at 4900 (−3.4 s);
  - cut one of the `c2a` pair (−2.55 s).

## Ready checklist (planner)

- [x] No function; the file follows `load_lesson`'s contract (`LESSON.md`).
- [x] Every number has a source: timing from `series.json`; raw lengths, speed spans and rectangles from `08/SCENES.md` and the coda plan; widths from `lesson.py`'s `text_width` (sanity 432.0).
- [x] Pointer, box and mark limits checked against `LESSON.md`.
- [x] Length recomputed from the windows.
- [x] P-REP-82 follows P-REP-81 (coda); no "with tests" in coder steps.
- [x] No dependency edge; no target; 2 files.
- [x] Open questions empty; the waits are named.
