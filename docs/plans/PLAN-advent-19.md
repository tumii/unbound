# PLAN-advent-19: lesson.json and first render of video 19 "scoring"

Status: ready
Pair: normal
Backlog source: docs/backlog/advent-19-scoring.md (runway `docs/plans/PLAN-RUNWAY-advent-19.md`, piece 7)
Concept sources: none (scoring numbers are code tables, see the runway's "Facts")
Owner of the plan: planner + developer. Coder and reviewer read it; the orchestrator trims it as sections land.

## Goal

The first narrated render of advent video 19, `generated/advent/final/19.mp4`, built by `lesson.py` from the footage of pieces 5, 6a and 6b.

It covers:
- the mode scores (ftdm, rabbit);
- the shared ctf points as a table;
- the capper's grab speed and grab clock, the showcase;
- one short example each for offense, defense and on flag;
- the draft's design note as a coda.

Every "+X" on screen is a step the game credited, read from the step files.
This is the first version: the developer watches it and a second round of plans improves the details (runway decision "Card texts").

## Scope

- In:
  - new `tools/capture/advent/19/lesson.json` (below, verbatim);
  - `tools/capture/advent/19/roles.sh`: two capture windows lengthened (`r_offense` to 3100, `r_onflag` to 4200), so the "+80" and the return callout stay up long enough to read;
  - `tools/capture/advent/19/README.md`: the new windows and raw lengths, and a "Lesson" section;
  - the render.
- Out:
  - Any change to `lesson.py`, including a crop or zoom for the small scoreboards. The board blurs at 720p; this version uses a spotlight and a box instead (follow-ups).
  - The faint timer text, the carried-flag view clip (issue 26-12-17-03), the tan tube (26-12-20-01) and the missing tracer (26-12-20-02). They are known and filed, and none is fixed here.
  - A `series.json` entry. `lesson.py` does not need one (LESSON.md: "`NN` need not be in `series.json`").

## Current state

- `lesson.py` and its format are in `tools/capture/advent/LESSON.md`:
  - split, table and design segments;
  - `callouts` (72 px bold, baseline at frame y 460, shown only in the played span, never in the hold);
  - `blackout`, `boxes`, `spotlights`;
  - list bodies, where a following segment of the same point reads only the new entries when the earlier list is its prefix;
  - `say` overrides;
  - a `coda` of design segments after the summary;
  - narration on by default: a segment's voice grows its `hold_ms`, never its played span.

  `--dry-run` loads and checks the lesson and measures the captures. Video 18's `18/lesson.json` is the latest example.
- Kokoro is installed at `generated/kokoro` (`venv/`, `models/`), the `--kokoro` default.
- Captures in `generated/advent/19/` (1536x1080, all with aac audio; ffprobe lengths in s):
  - `b_ftdm` 3.017, `b_rabbit` 2.517;
  - `c_walk` 1.517, `c_fly150` 1.617, `c_fly250` 1.667;
  - `c_vr4_call` 3.017; `c_vr4_x3`, `c_vr4_x2`, `c_vr4_x15` 1.667 each;
  - `r_offense` 1.317, `r_defense` 3.167, `r_onflag` 2.417.

  A capture's clock is recording ms minus its from-ms.
- Step files (`<ms> <delta>`, recording ms), converted to video ms with the capture windows of `capper.sh` and `roles.sh`:

  | step file | step | capture (from) | video ms |
  |---|---|---|---|
  | `c_walk.step` | 780 +300 | `c_walk` (0) | 780 |
  | `c_fly150.step` | 990 +600 | `c_fly150` (0) | 990 |
  | `c_fly250.step` | 1030 +900 | `c_fly250` (0) | 1030 |
  | `c_vr4_x3.step` | 19000 +2700 | `c_vr4_x3` (17970) | 1030 |
  | `c_vr4_x2.step` | 17000 +1800 | `c_vr4_x2` (15970) | 1030 |
  | `c_vr4_x15.step` | 15000 +1350 | `c_vr4_x15` (13970) | 1030 |
  | `r_offense.grab.step` | 1620 +300 | `r_offense` (1300) | 320 |
  | `r_offense.kill.step` | 2360 +80 | `r_offense` (1300) | 1060 |
  | `r_defense.step` | 190 +10 | `r_defense` (0) | 190 |
  | `r_defense.clear.step` | 990 +32 | `r_defense` (0) | 990 |
  | `r_defense.grab.step` | 1620 +50 | `r_defense` (0) | 1620 |
  | `r_defense.capper.step` | 2060 +272 | `r_defense` (0) | 2060 |
  | `r_onflag.capper.step` | 2060 +220 | `r_onflag` (1300) | 760 |
  | `r_onflag.return.step` | 3420 +100 | `r_onflag` (1300) | 2120 |

  - `c_vr4_call`'s VR4 call is at video 500 (its scene says it at 500 ms).
  - `r_defense` ends at recording 3150, before the return, so the return is shown in `r_onflag`, where Warden picks the flag up in Bastion's view: still `r_onflag_2200`, with the kill feed "(2 m) Warden returned [CORE FLAG]".
- Why the windows change:
  - Callouts never show in the hold. The current `r_offense` window (1300–2600) leaves the "+80" only 256 ms, and `r_onflag` (1300–3700) leaves the return only 296 ms.
  - The `r_offense` trace has no event after the kill (`voice 8 VREQ8` at 0, grab 1620, `event death 9 0` 2360; scene `--until 3500`). `r_onflag` runs to 5000.
- On-screen positions (stills in `generated/advent/19/stills/`):
  - `b_ftdm_1500`: the team score "18 : 16" with its clock at about y 15–60, and the board at x 624–912, y 129–442.
  - `b_rabbit_1000`: the board at x 632–905, y 129–247.
  - The offense timer box (HUD set `cap`) at x 540–760, y 80–103, in every first-person capture.
- Speed rule (`rules/role_points.hpp` `grabSpeedMultiplier`, `rules/speed_class.hpp`): ×1 up to 100 km/h, ×2 above, ×3 above 200, ×4 above 300. The storyboard's "up to x3" was wrong; this plan says ×4.
- Touch speeds measured in 6a: 30, 145 and 228 km/h.

## Design

### `roles.sh` capture windows

- `scene19_capture r_offense r_offense r_pov9 1300 2600 cap` becomes `... 1300 3100 cap`.
- `scene19_capture r_onflag r_onflag r_pov0 1300 3700 cap` becomes `... 1300 4200 cap`.
- Nothing else changes: the stills keep their video ms, and the scenes and checks are untouched.
- The README's capture table gets the new windows and the measured raw lengths.

### `tools/capture/advent/19/lesson.json` (verbatim)

```json
{
  "logo_from": "core.effect",
  "kicker": "today we learn about",
  "title": "scoring",
  "narration": true,
  "points": ["modes", "ctf", "capper", "offense", "defense", "on flag"],
  "segments": [
    {"split": "b_ftdm.mp4", "in_ms": 0, "out_ms": 3000, "point": 1,
     "body": "ftdm: 100 a kill, 1 per 100 damage",
     "note": "a staged match: 18 : 16 lives left of 50",
     "spotlights": [{"x": 616, "y": 8, "w": 304, "h": 442, "from_ms": 800, "to_ms": 3000}],
     "say": "In flag team deathmatch, a kill scores one hundred, and every hundred damage scores one."},
    {"split": "b_rabbit.mp4", "in_ms": 0, "out_ms": 2400, "point": 1,
     "body": "rabbit: 1 a second holding the flag",
     "note": "a kill while holding banks 10",
     "boxes": [{"x": 624, "y": 121, "w": 290, "h": 134, "from_ms": 0, "to_ms": 2400}],
     "say": "In rabbit, you score one point for every second you hold the flag."},
    {"table": {"header": ["shared ctf points", "points"],
               "rows": [["capture", "1000"], ["flag return", "100"], ["kill", "10"],
                        ["capture assist", "100"], ["carrier kill", "100"],
                        ["carrier assist", "50"], ["spot the capper", "10"],
                        ["spot anyone else", "1"]]},
     "duration_ms": 5000, "point": 2,
     "body": "every role earns these",
     "note": "plus the points of your role",
     "say": "In capture the flag, objectives pay most, and every role earns these shared points."},
    {"split": "c_walk.mp4", "in_ms": 0, "out_ms": 1500, "point": 3,
     "body": ["grab: 300"],
     "note": "touch at 30 km/h",
     "callouts": [{"text": "+300", "from_ms": 780, "to_ms": 1500}],
     "say": "A capper's grab scores three hundred."},
    {"split": "c_fly150.mp4", "in_ms": 0, "out_ms": 1600, "point": 3,
     "body": ["grab: 300", "over 100 km/h: x2"],
     "note": "touch at 145 km/h",
     "callouts": [{"text": "+600", "from_ms": 990, "to_ms": 1600}],
     "say": "Over one hundred kilometers per hour, times two."},
    {"split": "c_fly250.mp4", "in_ms": 0, "out_ms": 1650, "point": 3,
     "body": ["grab: 300", "over 100 km/h: x2", "over 200: x3", "over 300: x4"],
     "note": "touch at 228 km/h",
     "callouts": [{"text": "+900", "from_ms": 1030, "to_ms": 1650}],
     "say": "Over two hundred, times three. Over three hundred, times four."},
    {"split": "c_vr4_call.mp4", "in_ms": 0, "out_ms": 3000, "point": 3,
     "body": ["call: VR4 = 20 s"],
     "note": "V, R, a digit: 5 s a step",
     "blackout": {"to_ms": 2400, "fade_ms": 500},
     "say": ""},
    {"split": "c_vr4_x3.mp4", "in_ms": 0, "out_ms": 1650, "point": 3,
     "body": ["call: VR4 = 20 s", "within 2 s: x3"],
     "note": "grab 1 s before the call",
     "boxes": [{"x": 532, "y": 72, "w": 236, "h": 40, "from_ms": 0, "to_ms": 1030}],
     "callouts": [{"text": "+2700 (900 x 3)", "from_ms": 1030, "to_ms": 1650}],
     "say": "Call your grab time. Grab within two seconds of it: times three."},
    {"split": "c_vr4_x2.mp4", "in_ms": 0, "out_ms": 1650, "point": 3,
     "body": ["call: VR4 = 20 s", "within 2 s: x3", "within 4 s: x2"],
     "note": "grab 3 s before the call",
     "boxes": [{"x": 532, "y": 72, "w": 236, "h": 40, "from_ms": 0, "to_ms": 1030}],
     "callouts": [{"text": "+1800 (900 x 2)", "from_ms": 1030, "to_ms": 1650}],
     "say": "Within four: times two."},
    {"split": "c_vr4_x15.mp4", "in_ms": 0, "out_ms": 1650, "point": 3,
     "body": ["call: VR4 = 20 s", "within 2 s: x3", "within 4 s: x2", "within 6 s: x1.5"],
     "note": "grab 5 s before the call",
     "boxes": [{"x": 532, "y": 72, "w": 236, "h": 40, "from_ms": 0, "to_ms": 1030}],
     "callouts": [{"text": "+1350 (900 x 1.5)", "from_ms": 1030, "to_ms": 1650}],
     "say": "Within six: times one and a half."},
    {"split": "r_offense.mp4", "in_ms": 300, "out_ms": 1800, "point": 4,
     "body": "clear their stand: +20 a kill near their flag, +50 right after your capper grabs",
     "note": "second clock: Wisp, west to east in 40",
     "boxes": [{"x": 532, "y": 72, "w": 236, "h": 40, "from_ms": 300, "to_ms": 1060}],
     "callouts": [{"text": "+80", "from_ms": 1060, "to_ms": 1800}],
     "say": "Offense clears the enemy stand: twenty a kill near their flag, and fifty more right after your capper grabs."},
    {"split": "r_defense.mp4", "in_ms": 0, "out_ms": 3150, "point": 5,
     "body": "spot the capper, stop the attack, return the flag",
     "note": "+50: your kill just before their grab",
     "callouts": [{"text": "+10 spot", "from_ms": 190, "to_ms": 990},
                  {"text": "+32 kill", "from_ms": 990, "to_ms": 1620},
                  {"text": "+50 grab window", "from_ms": 1620, "to_ms": 2060},
                  {"text": "+272 capper kill", "from_ms": 2060, "to_ms": 3150}],
     "say": "Defense spots the capper, stops the attack, and returns the flag."},
    {"split": "r_onflag.mp4", "in_ms": 0, "out_ms": 2900, "point": 6,
     "body": "hold the stand: +20 a kill near your flag, and 60 % of defense points",
     "note": "the return: +100 for the defender",
     "callouts": [{"text": "+220", "from_ms": 760, "to_ms": 2120},
                  {"text": "Warden +100 return", "from_ms": 2120, "to_ms": 2900}],
     "say": "On flag holds the stand: twenty a kill near your flag, and sixty percent of defense points."}
  ],
  "summary_ms": 6000,
  "summary": [
    {"key": "modes", "body": "ftdm kills and damage, rabbit flag time",
     "say": "Today we learned about scoring in Unbound."},
    {"key": "ctf", "body": "objectives and team play, for every role", "say": ""},
    {"key": "capper", "body": "grab fast, call your grab, grab on time", "say": ""},
    {"key": "offense", "body": "clear their stand around your grab", "say": ""},
    {"key": "defense", "body": "spot, stop and return", "say": ""},
    {"key": "on flag", "body": "hold the stand, share defense points", "say": ""}
  ],
  "coda": [
    {"design": {"heading": "design note",
                "lines": ["scoring rewards good team play",
                          {"text": "not only the last hit or the last touch", "level": 1},
                          "flex earns 30 % of every role",
                          {"text": "partner roles 60 %: capper and offense, defense and on flag", "level": 1},
                          "every value is a first guess",
                          {"text": "tuned from your feedback", "level": 1}]},
     "left": {"file": "b_ftdm.mp4", "in_ms": 0},
     "right": {"file": "r_defense.mp4", "in_ms": 0},
     "duration_ms": 3000}
  ]
}
```

Where the choices come from:
- **Callouts:** each `from_ms` is its step file's video ms, from the table in Current state. Each ends at the next callout or at the segment's `out_ms`. The texts are the credited steps; the defense labels name the beat.
- **Narration:**
  - Each card speaks its main text, through `say` wherever the body abbreviates ("ftdm", "km/h", "x2").
  - The VR4 call card is silent (`"say": ""`), so the captured call ("Grabbing in 20") plays undimmed under the black. A voice would start at 400 ms, over the call at 500.
  - The capper's bodies are cumulative lists, so the panel builds the rule line by line while each card reads only its own line.
- **Boxes and spotlights:**
  - The spotlight dims the ftdm battlefield from 800 ms and leaves the team score and board lit.
  - The boxes mark the small rabbit board and, until each grab or kill, the timer row: Vex's "grab 1s/3s/5s", Wisp's "west to east".
- **Rabbit trim:** the rabbit clip ends at 2400, where the chasers fall out of frame (runway note).
- **Offense trim:** the offense split starts at 300, about 1 s before the kill, as the draft asks ("only show last 1s").
- **Return:** the defense return is the on-flag card's second callout (runway note: `r_defense` ends before it).
- **Coda clips:** fit the limits — 3000 ms within `b_ftdm` (3017) and `r_defense` (3167).

Checks the coder relies on, all done by `lesson.py`:
- `load_lesson` refuses any list line wider than 328 px, any callout wider than 1400 px, a table cell over its limit, a summary key or body over its limit, and a design line past x 1760 or a baseline below 500.
- The capture lengths are checked against every `out_ms`. The lengthened `r_offense` (about 1817 ms) and `r_onflag` (about 2917 ms) must cover `out_ms` 1800 and 2900.

If `--dry-run` refuses a text:
- shorten that text only, keeping its numbers;
- write the change into the README's Lesson section;
- do not move any time.

### README "Lesson" section

- how to run;
- `lesson.py 19 --dry-run`;
- the render command;
- the segment table: file, in/out, point, callouts with the step file each comes from;
- the dry-run's total length;
- the final file's ffprobe length.

### Blast radius

- No Bazel target; 0 dependents. Files: `lesson.json` (new), `roles.sh` (2 lines) and `README.md`.
- Run time:
  - the three role captures again, about a minute (needs a display);
  - narration synthesis for about 15 texts;
  - the render, a few minutes.
- About 30–50 coder turns.

### Derived data

- `generated/advent/19/r_offense.mp4` and `r_onflag.mp4` are re-captured (longer).
- `generated/advent/19/lesson/` (work dir, narration cache) and `generated/advent/final/19.mp4` are new.

## Acceptance criteria

- `python3 tools/capture/advent/lesson.py 19 --dry-run` exits 0. The README records its total length.
- `generated/advent/final/19.mp4` exists, 1920x1080, with audio. Its ffprobe length is in the README and lies within 1 s of the dry run's length plus the narration growth (`lesson.py` prints the stretched edit list).
- `r_offense.mp4` and `r_onflag.mp4` are at least 1800 and 2900 ms long (README).
- Stills for the art critic, from the final file, taken at each listed segment's start in the dry-run edit list plus the given offset:
  - the ftdm board segment + 1500 ms: spotlight on, board readable at 1080p;
  - the table + 1000 ms: eight rows;
  - `c_fly250` + 1200 ms: "+900" above the crosshair;
  - `c_vr4_call` + 1000 ms: black video area, panel lit;
  - `c_vr4_x3` + 1200 ms: "+2700 (900 x 3)", timer row in view;
  - `r_defense` + 2300 ms: "+272 capper kill";
  - `r_onflag` + 2300 ms: "Warden +100 return";
  - the coda + 1000 ms: six design lines over two clips.

  The faint timer text and the issues named in Scope "Out" are known and no finding.

## Test contract

No code; nothing for the tester. `lesson.py`'s own tests cover the format. The `--dry-run` is the check of this lesson file.

## Playtest steps

None in PLAYTEST.md. The developer watches `19.mp4` and states the second round's changes; that is the series' normal review, not a playtest step.

## Sequencing

1. `roles.sh` windows. Then re-capture all first-person footage with `PLAN-hud-followed-team-colors` merged, so the HUD frames wear the followed agent's team colours:
   - run `tools/capture/advent/19/capper.sh` and `tools/capture/advent/19/roles.sh` outside the sandbox (display);
   - update the README capture tables with the measured raw lengths.

   Commit "Advent 19: team-coloured HUD captures; longer offense and on-flag windows".
2. `19/lesson.json` and the README Lesson section. Run `lesson.py 19 --dry-run` until it exits 0, shortening a refused text only as Design says. Commit "Advent 19: lesson file".
3. Render: `python3 tools/capture/advent/lesson.py 19`, needing the display-free ffmpeg tools and Kokoro. Then the stills and the README lengths. Commit "Advent 19: first render".

## Open questions

None. Wording is a first version by the developer's own rule; the second round takes his notes.

## Out of scope / follow-ups

- A crop or zoom for `lesson.py` splits (punch in on the 285x310 px board, which blurs at 720p).
- A narration cue that waits for a capture's own voice line, so the VR4 card could be narrated after the call.
- The cast duplication between `capper.sh` and `roles.sh` (from 6b).

## Ready checklist (planner)

- [x] Every callout time is a step file's value minus its capture's from-ms (table above), and every callout lies within its split and capture.
- [x] Every capture length was measured (ffprobe). The two lengthened windows are covered, and the trace shows no event after the offense kill.
- [x] Every number on screen is a credited step or a code table value (`role_points.hpp`, `score_rules.hpp`, `rule_settings.hpp`). The storyboard's "up to x3" is corrected to ×4 above 300 km/h.
- [x] Every "Current state" claim is cited from LESSON.md, the README, the stills or the step files.
- [x] Pixel boxes were read from the stills at capture size, which is frame size.
- [x] No playtest step; no "with tests" in coder steps.
- [x] Open questions empty.
