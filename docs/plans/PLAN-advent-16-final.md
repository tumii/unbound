# PLAN-advent-16-final: video 16 with the thanks card and imot's climb and Peero's shot as the shenanigans

Status: ready
Pair: low
Backlog source: developer request in the planning session of docs/backlog/advent-improve-17.md (no draft file)
Concept sources: none (presentation data)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Independent of `PLAN-playtest-stats.md` and `PLAN-advent-17-shenanigans.md` (other `series.json` entry, other directory); can run in parallel with either, but the orchestrator merges `series.json` line by line.

## Goal

The developer's request, verbatim: "small plan for final 16 adjustments: it is missing the "thanks for the playtest" slide and: move the long imot jumping and finally shot by Peero scene to the back as ".. and shenanigans" section".

Video 16 gets the same frame as videos 15 and 17: a "thanks for the playtest, guys!" card after the logo, the gameplay, then "... and shenanigans" with imot's rubber climb and Peero's shot (scene s5) as the closing section.

## Scope

- In: `16/gameplay_edit.json` without the three s5 clips; new `16/shenanigans_edit.json` with them; `16/gameplay.sh` renders both cuts; `series.json` video 16 reel; README; still names.
- Out: any capture, track or timing change (no recapture of content: every capture keeps its window, track and HUD); other videos.

## Current state

`tools/capture/advent/16/gameplay.sh` (10 captures, header "about 55 s", renders the marks x0.25 x0.3 x0.4 x0.5 x3 x4, then `edit.py gameplay_edit.json gameplay.mp4`, then stills including `still gameplay 540 gameplay_mark_x0.3` and `still gameplay 2220 gameplay_mark_x4`). `gameplay_edit.json` clips in order: s1 0-5610, s2 1000-6450 (xfade 200 black), s3_pov1 1000-3630 (xfade 200 black), s3_ride 0-960, s3_after 0-4810, s4 0-10560 (xfade 200 black), **s5_climb 0-14260, s5_pov 1000-3340, s5_tp 0-4440** (cuts, with x4, x0.3 and x0.25 overlays), s6 1000-5530 (xfade 200 black). `series.json`: `"16": {"logo_from": "deep.effect", "reel": ["gameplay.mp4"]}`; video 15's reel shows the pattern: `{"message": {"lines": ["thanks for the playtest, guys!"], "ms": 2500}}`, ..., `{"title": "... and shenanigans"}`, `"shenanigans.mp4"`. `16/README.md` sections Scenes, Captures (gameplay expected 54790, final 60200), Stills (frames 540 and 2220 of gameplay.mp4 for the marks). Playtest step P-REP-109 describes the current single cut.

## Design

### Edit lists

`gameplay_edit.json`: delete the clips s5_climb, s5_pov and s5_tp; every other clip byte-identical (s6 keeps its 200 ms black fade, now from s4 on dangerous crossing to drop, still a map change).
Length: 5610 + 5450 + 2630 + 960 + 4810 + 10560 + 4530 = 34550, less four 200 ms fades = **33750 ms** (range 32700-34800).

`shenanigans_edit.json` (new), the three removed clip objects moved verbatim, in order, with the `output` block of `gameplay_edit.json`:
```
{
  "output": {"width": 1920, "height": 1080, "fps": 60, "crf": 18},
  "clips": [
    <the s5_climb object of today's gameplay_edit.json, unchanged>,
    <the s5_pov object, unchanged>,
    <the s5_tp object, unchanged>
  ]
}
```
None of the three has an `xfade_ms` today, so they join by cuts as now. Length 14260 + 2340 + 4440 = **21040 ms** (range 20400-21700).

### `gameplay.sh`

- After the gameplay edit line: `python3 tools/clip_edit/edit.py "$here/shenanigans_edit.json" "$out/shenanigans.mp4"`.
- Stills: `still gameplay 540 gameplay_mark_x0.3` stays (timeline 9000 lies in s2, which does not move); `still gameplay 2220 gameplay_mark_x4` becomes `still shenanigans 180 shenanigans_mark_x4` (timeline 3000 of shenanigans.mp4 is s5_climb at 3000, inside its x4 window 1900-4194).
- Header: "Builds generated/advent/16/gameplay.mp4 (about 34 s) and shenanigans.mp4 (about 21 s), the playtest highlights of video 16, ..., in 10 captures joined by gameplay_edit.json and shenanigans_edit.json (...)"; the s5 bullet says it goes to shenanigans.mp4.

### Reel (`series.json` video 16)

```
"16": {"logo_from": "deep.effect",
       "reel": [{"message": {"lines": ["thanks for the playtest, guys!"], "ms": 2500}},
                "gameplay.mp4",
                {"title": "... and shenanigans"},
                "shenanigans.mp4"]},
```
Length (ASSEMBLY.md reel rule, title_ms 1500, fade 300): 2000 + 2500 + 33750 + 1500 + 21040 + 4000 - 5 x 300 = **63290 ms**.

### README

`16/README.md`: the first paragraph names both outputs; the scenes table marks s5 as the shenanigans section; the Captures section gives gameplay expected 33750 and shenanigans expected 21040 with the measured values, and the final as the reel formula above with its measured value; the stills list replaces `gameplay_mark_x4` (frame 2220) with `shenanigans_mark_x4` (frame 180 of shenanigans.mp4).

### Blast radius

Data only, `tools/capture/advent/16/` (gameplay.sh, gameplay_edit.json, shenanigans_edit.json new, README.md) and `series.json`. No code, no BUILD. About 20-30 coder turns, mostly one run of `gameplay.sh` (about 10 minutes).

### Derived data

`generated/advent/16/gameplay.mp4` (shorter), `shenanigans.mp4` (new), `stills/gameplay_mark_x4.png` (stale, no longer written), `generated/advent/final/16.mp4` (re-assembled by the orchestrator after merge).

## Acceptance criteria

- `gameplay_edit.json` has the 7 clips listed, each byte-identical to today's; `shenanigans_edit.json` has the three s5 clip objects byte-identical to today's and the same `output` block.
- `gameplay.sh` runs both edits and writes `shenanigans_mark_x4`; no capture line, track or window changed (`git diff` shows no change to any `capture` line or `.track.ubd` file).
- `gameplay.mp4` measures 32700-34800 ms and `shenanigans.mp4` 20400-21700 ms; README records both.
- `series.json` video 16 equals the block above; `python3 tools/capture/advent/assemble.py 16 --dry-run` succeeds with four items between logo and ad; no other video's entry changes.
- Still (art critic): `shenanigans_mark_x4` shows the x4 mark at the top centre over imot's climb.

## Test contract

No code changes; nothing for the tester (`edit.py` and `assemble.py` check the lists).

## Playtest steps

- P-REP-111 Advent video 16, "highlights II". From the main checkout, with a display: run `tools/capture/advent/16/gameplay.sh`, then `python3 tools/capture/advent/assemble.py 16`; watch `generated/advent/final/16.mp4` at 1080p (about 63 s).
  - Correct:
    - the logo, then "thanks for the playtest, guys!", then five scenes on four maps (drop, rabbit hole, arx novena, dangerous crossing, drop);
    - in s2, Busch's first disc throws imot up and the slowed second disc catches him in the air;
    - in s3 (the conc story) and s4 (Katar): the burst knocks the flag loose, Katar craters, tumi's walk under 2 s, the capture between two slowed midairs;
    - s6 stays in imot's first person, slowed from the fire to the hit, the kill line shows before the end;
    - then "... and shenanigans": imot's three bounces at normal speed, the climbs between them fast with an x4 mark; Peero's first disc misses and the second, slowed, leaves towards imot; the bullet cam crosses the map; the camera stops, swings once as the disc passes, follows the disc up to imot and holds imot falling after the hit; then the ad;
    - a speed mark at the top centre for every slowed or sped stretch.
  - Wrong: imot's climb or Peero's shot inside the gameplay part; a cut onto an unrelated first-person view; a victim invisible at the fire; the stopped camera looking at empty sky when the disc arrives; the swing after the stop longer than about half a second.
  - Over: the swing so fast the disc is never seen leaving the camera.

Supersedes P-REP-109.

## Sequencing

1. `shenanigans_edit.json` (move the three clips), `gameplay_edit.json`.
2. `gameplay.sh` (second edit line, still, header); run it; check both lengths.
3. `series.json`; `assemble.py 16 --dry-run`.
4. README.

Each step leaves the tree buildable (no Bazel target reads these files).

## Open questions

None.

## Ready checklist (planner)

- [x] No API; the test contract says why.
- [x] Every number is arithmetic on today's `gameplay_edit.json` and the series timing (shown above).
- [x] Current state cited from `16/gameplay.sh`, `16/gameplay_edit.json`, `series.json`, P-REP-109.
- [x] No geometry or timing premise: no capture changes, so no probe.
- [x] Playtest ID P-REP-111 free (P-REP-110 is claimed by `PLAN-advent-17-shenanigans.md`); supersedes P-REP-109.
- [x] One directory plus `series.json`, no code; fits the size limit.
- [x] Open questions empty.

Not established: nothing beyond the measured lengths, which the coder records.
