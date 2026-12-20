# PLAN-advent-19-v2: second version of video 19 "scoring"

Status: ready
Pair: low
Backlog source: docs/backlog/advent-19-improve.md (the developer's slide list). Runway `docs/plans/PLAN-RUNWAY-advent-19.md`, piece 11.
Concept sources: none (numbers from `rules/role_points.hpp`, `world/score_rules.hpp`, `unbound/game/rule_settings.hpp`, as the runway's "Facts" lists)
Owner of the plan: planner + developer. Coder and reviewer read it; the orchestrator trims it as sections land.

## Goal

Replace `tools/capture/advent/19/lesson.json` with the developer's six slides and render `generated/advent/final/19.mp4` again.
- Each slide is a point. Each main text is a segment's body and is narrated; sub texts are notes and are not read.
- The capper's timing beat runs: spawn call, then a "a few moments later..." card, then the timed grabs.
- The design note reads only its bold lines.

## Scope

- In:
  - `tools/capture/advent/19/lesson.json` (below, verbatim);
  - the README's "Lesson" section;
  - the render.
- Out:
  - Any tool change: pieces 9 and 10 provide everything.
  - New footage: piece 10 made it.

## Current state

- Piece 9 (`PLAN-lesson-holds-and-cards`), merged before this:
  - an overlay whose `to_ms == out_ms` stays through the hold;
  - `{"card": text, "duration_ms"}` segments, which are silent, faded both sides, and transparent to the "new lines only" narration rule;
  - design cards read only their level-0 lines.
- Piece 10 (`PLAN-advent-19-reshoot`), merged before this, made the captures and step files below. Video ms is the step's recording ms minus the capture's from-ms.

  | capture | window (recording ms) | beats in video ms |
  |---|---|---|
  | `b_ftdm` | 0–3000 | board |
  | `b_rabbit` | 0–2500 | board, chasers in frame to about 1500 |
  | `c_walk` | 0–1500 | grab +300 at 780 |
  | `c_fly150` | 0–1600 | grab +600 at 990 |
  | `c_fly250` | 0–1650 | grab +900 at 1030 |
  | `c_vr8_call` | 0–6000 | spawn hold, VR8 call at 3000 |
  | `c_vr8_x3` | 37970–39620 | grab +2700 at 1030 |
  | `c_vr8_x2` | 35970–37620 | grab +1800 at 1030 |
  | `c_vr8_x15` | 33970–35620 | grab +1350 at 1030 |
  | `r_offense` | 4300–6100 | Vex grabs at 720, Maul's disc kill +81 at 850 |
  | `r_defense` | 0–3150 | spot +10 at 190, Impaler kill +32 at 690, grab +50 at 1620, pistol kill +272 at 1820 |
  | `r_onflag` | 1300–4200 | Bastion's kill +220 at 760, Warden's return +100 at 2120 |

- The timer box of HUD set `cap` sits at about x 540–760, y 80–103 in every first-person capture (still `c_vr4_x3_700`). The ftdm board and score are at x 616–920, y 8–450; the rabbit board at x 624–914, y 121–255 (stills `b_ftdm_1500`, `b_rabbit_1000`).
- Text widths: probe `probes/advent-19-11-1/` (BASE 50a713fc4, `lesson.text_width`). Every note line below is ≤ 314 px (limit 328). The draft's "- flag holder's kills count x2" (331) and "calling a grab starts a timer" (334) are replaced by the measured "flag holder's kills: x2" (247, plus "- ") and "a grab call starts a timer" (296).
  - Keys: ≤ 344 px of 520, and 14 characters at most.
  - Summary bodies: ≤ 675 px of 1000.
  - Design lines: ≤ 768 px at level 0 and 1067 at level 1.
  - Callouts: ≤ 595 px.
- Defense +50 and +272 are 200 ms apart (1620, 1820), too short for a callout each. The plan shows "+322 (50 + 272)" from the pistol kill; the note explains the 50.

## Design

### `tools/capture/advent/19/lesson.json` (verbatim)

```json
{
  "logo_from": "core.effect",
  "kicker": "today we learn about",
  "title": "scoring",
  "narration": true,
  "points": ["non-ctf modes", "ctf (shared)", "ctf (capper)", "ctf (offense)", "ctf (defense)", "ctf (on stand)"],
  "segments": [
    {"split": "b_ftdm.mp4", "in_ms": 0, "out_ms": 1500, "point": 1,
     "body": "scoring depends on the mode",
     "spotlights": [{"x": 616, "y": 8, "w": 304, "h": 442, "from_ms": 800, "to_ms": 1500}]},
    {"split": "b_ftdm.mp4", "in_ms": 1500, "out_ms": 3000, "point": 1,
     "body": "in kill-based modes, you also score for damage",
     "note": ["ffa, tdm:", "- 100 per kill", "- 1 per 100 damage", "ftdm:", "- flag holder's kills: x2"],
     "spotlights": [{"x": 616, "y": 8, "w": 304, "h": 442, "from_ms": 1500, "to_ms": 3000}]},
    {"split": "b_rabbit.mp4", "in_ms": 0, "out_ms": 2400, "point": 1,
     "body": "rabbit focuses on the flag carrier",
     "note": ["while holding the flag:", "- 1 point per second", "- 10 points per kill"],
     "boxes": [{"x": 624, "y": 121, "w": 290, "h": 134, "from_ms": 0, "to_ms": 2400}]},
    {"table": {"header": ["shared ctf points", "points"],
               "rows": [["capture", "1000"], ["flag return", "100"], ["kill", "10"],
                        ["capture assist", "100"], ["carrier kill", "100"],
                        ["carrier assist", "50"], ["spot the capper", "10"],
                        ["spot anyone else", "1"]]},
     "duration_ms": 1500, "point": 2, "body": "objectives score most"},
    {"table": {"header": ["shared ctf points", "points"],
               "rows": [["capture", "1000"], ["flag return", "100"], ["kill", "10"],
                        ["capture assist", "100"], ["carrier kill", "100"],
                        ["carrier assist", "50"], ["spot the capper", "10"],
                        ["spot anyone else", "1"]]},
     "duration_ms": 1000, "point": 2, "body": "every role scores these"},
    {"table": {"header": ["shared ctf points", "points"],
               "rows": [["capture", "1000"], ["flag return", "100"], ["kill", "10"],
                        ["capture assist", "100"], ["carrier kill", "100"],
                        ["carrier assist", "50"], ["spot the capper", "10"],
                        ["spot anyone else", "1"]]},
     "duration_ms": 1000, "point": 2, "body": "additionally, there are points per role"},
    {"split": "c_walk.mp4", "in_ms": 0, "out_ms": 1500, "point": 3,
     "body": "grabbing score depends on speed",
     "note": ["grab: 300"],
     "callouts": [{"text": "+300", "from_ms": 780, "to_ms": 1500}]},
    {"split": "c_fly150.mp4", "in_ms": 0, "out_ms": 1600, "point": 3,
     "body": "grabbing score depends on speed",
     "note": ["grab: 300", "over 100 km/h: x2"],
     "callouts": [{"text": "+600", "from_ms": 990, "to_ms": 1600}]},
    {"split": "c_fly250.mp4", "in_ms": 0, "out_ms": 1650, "point": 3,
     "body": "grabbing score depends on speed",
     "note": ["grab: 300", "over 100 km/h: x2", "over 200 km/h: x3", "over 300 km/h: x4"],
     "callouts": [{"text": "+900", "from_ms": 1030, "to_ms": 1650}]},
    {"split": "c_vr8_call.mp4", "in_ms": 0, "out_ms": 6000, "point": 3,
     "body": "grabbing score depends on timing",
     "note": ["a grab call starts a timer"],
     "boxes": [{"x": 532, "y": 72, "w": 236, "h": 40, "from_ms": 3000, "to_ms": 6000}]},
    {"card": "a few moments later...", "duration_ms": 1500},
    {"split": "c_vr8_x3.mp4", "in_ms": 0, "out_ms": 1650, "point": 3,
     "body": "grabbing score depends on timing",
     "note": ["a grab call starts a timer", "within 2 s: x3"],
     "boxes": [{"x": 532, "y": 72, "w": 236, "h": 40, "from_ms": 0, "to_ms": 1030}],
     "callouts": [{"text": "+2700 (900 x 3)", "from_ms": 1030, "to_ms": 1650}]},
    {"split": "c_vr8_x2.mp4", "in_ms": 0, "out_ms": 1650, "point": 3,
     "body": "grabbing score depends on timing",
     "note": ["a grab call starts a timer", "within 2 s: x3", "within 4 s: x2"],
     "boxes": [{"x": 532, "y": 72, "w": 236, "h": 40, "from_ms": 0, "to_ms": 1030}],
     "callouts": [{"text": "+1800 (900 x 2)", "from_ms": 1030, "to_ms": 1650}]},
    {"split": "c_vr8_x15.mp4", "in_ms": 0, "out_ms": 1650, "point": 3,
     "body": "grabbing score depends on timing",
     "note": ["a grab call starts a timer", "within 2 s: x3", "within 4 s: x2", "within 6 s: x1.5"],
     "boxes": [{"x": 532, "y": 72, "w": 236, "h": 40, "from_ms": 0, "to_ms": 1030}],
     "callouts": [{"text": "+1350 (900 x 1.5)", "from_ms": 1030, "to_ms": 1650}]},
    {"split": "r_offense.mp4", "in_ms": 0, "out_ms": 1800, "point": 4,
     "body": "score depends on enemy flag vicinity and timing",
     "note": ["+20 for kills near the flag", "+50 for kills near the grab"],
     "boxes": [{"x": 532, "y": 72, "w": 236, "h": 40, "from_ms": 0, "to_ms": 720}],
     "callouts": [{"text": "+81", "from_ms": 850, "to_ms": 1800}]},
    {"split": "r_defense.mp4", "in_ms": 0, "out_ms": 3150, "point": 5,
     "body": "score rewards defense and returns",
     "note": ["+50 for kills near the grab", "+100 for flag returns"],
     "callouts": [{"text": "+10 spot", "from_ms": 190, "to_ms": 690},
                  {"text": "+32 kill", "from_ms": 690, "to_ms": 1620},
                  {"text": "+322 (50 + 272)", "from_ms": 1820, "to_ms": 3150}]},
    {"split": "r_onflag.mp4", "in_ms": 1900, "out_ms": 2900, "point": 5,
     "body": "score rewards defense and returns",
     "note": ["+50 for kills near the grab", "+100 for flag returns"],
     "callouts": [{"text": "Warden +100 return", "from_ms": 2120, "to_ms": 2900}]},
    {"split": "r_onflag.mp4", "in_ms": 0, "out_ms": 1900, "point": 6,
     "body": "score depends on own flag vicinity and timing",
     "note": ["+20 for kills near the flag"],
     "callouts": [{"text": "+220", "from_ms": 760, "to_ms": 1900}]}
  ],
  "summary_ms": 6000,
  "summary": [
    {"key": "non-ctf modes", "body": "kills and damage; rabbit: flag time",
     "say": "Today we learned about scoring in Unbound."},
    {"key": "ctf (shared)", "body": "objectives score most, for every role", "say": ""},
    {"key": "ctf (capper)", "body": "grab fast, call your grab, grab on time", "say": ""},
    {"key": "ctf (offense)", "body": "kills near their flag and your grab", "say": ""},
    {"key": "ctf (defense)", "body": "kills near their grab, and flag returns", "say": ""},
    {"key": "ctf (on stand)", "body": "kills near your own flag", "say": ""}
  ],
  "coda": [
    {"design": {"heading": "design note",
                "lines": ["scoring rewards good team play",
                          {"text": "not only the last hit or the last touch", "level": 1},
                          "flex earns 30 % of every role",
                          {"text": "partner roles 60 %: capper and offense, defense and on flag", "level": 1},
                          "every value is a first guess",
                          {"text": "will be tuned from your feedback", "level": 1}]},
     "left": {"file": "b_ftdm.mp4", "in_ms": 0},
     "right": {"file": "r_defense.mp4", "in_ms": 0},
     "duration_ms": 3000}
  ]
}
```

Where the choices come from:
- **Text:**
  - Bodies and notes are the draft's main and sub texts, except the two measured rewordings above.
  - There is no `say` except the summary's. The draft says "use the main text as only voiceover".
  - A repeated body (capper speed, capper timing across the card, the defense return) is read once, by the "new lines only" rule and piece 9's card rule.
- **Overlay timing:**
  - Callout `from_ms` values are the step times from the table in Current state.
  - Every overlay whose `to_ms` equals its `out_ms` stays through the narration hold (piece 9).
  - Boxes mark the timer row until the grab: Vex's own VR8 or VR1 row.
- **Defense callout:** "+322 (50 + 272)" (rule in Current state).
- **The return beat:** the defense slide's second segment is `r_onflag` 1900–2900, Bastion's view of Warden's return, because `r_defense` ends before it. Its callout names Warden. The on-stand slide uses the same capture's first 1900 ms (the kill).
- **Ftdm split:** the ftdm board is split at 1500 into two segments, one per main text, with the spotlight in each.

If `--dry-run` refuses a text, shorten that text only, keeping its numbers, and record the change in the README. Move no time.

### README "Lesson" section

Replace the segment table with the one this file gives. Record the dry-run length and the final ffprobe length.

### Blast radius

No Bazel target. Files: `lesson.json`, `README.md`. A render of a few minutes. About 20–30 coder turns.

### Derived data

`generated/advent/final/19.mp4` and `generated/advent/19/lesson/` are rebuilt; the narration cache is reused where texts repeat.

## Acceptance criteria

- `python3 tools/capture/advent/lesson.py 19 --dry-run` exits 0. The README records its length.
- `generated/advent/final/19.mp4` exists, 1920x1080, with audio. Its ffprobe length is in the README.
- Stills from the final file, taken at each listed segment's start in the dry-run edit list plus the offset, for the art critic:

  | segment | offset | the still shows |
  |---|---|---|
  | second ftdm segment | 1000 | note with five lines, spotlight on |
  | `c_vr8_call` | 4000 | spawn shell, box on the timer row |
  | the card | 700 | "a few moments later..." in the lettering, centred |
  | `c_vr8_x3` | 1600 | "+2700 (900 x 3)" still on screen in the hold |
  | `r_offense` | 1000 | "+81" |
  | `r_defense` | 2000 | "+322 (50 + 272)" |
  | coda | 1000 | six lines |

## Test contract

No code; nothing for the tester. The dry run is the check.

## Playtest steps

None. The developer watches the render; that is the series' review.

## Sequencing

1. `lesson.json` and the README Lesson section. Run `lesson.py 19 --dry-run` until it exits 0, shortening a refused text only as Design says. Commit "Advent 19: second lesson version".
2. Render: `python3 tools/capture/advent/lesson.py 19`. Then the stills and the README lengths. Commit "Advent 19: second render".

## Open questions

None.

## Out of scope / follow-ups

- A callout `y` option, so numbers do not cover the beat they name.
- The silence after the narrated summary.
- Crop or zoom on the scoreboards.
