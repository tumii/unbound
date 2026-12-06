# PLAN-advent-02-raindance-clip: the raindance clip of "Grab a flag" on the re-searched route

Status: ready
Pair: art-ultra
Runway: `PLAN-RUNWAY-advent-videos.md`, V2 feature (phase A: runs on `main`).
Backlog source: ISSUE 26-12-06-24 (clip part) and the developer's request through the orchestrator: "re-probe the raindance route" after `flag-touch-line` merged. The flag line rule stopped the old route's grab from under the stand's deck, and `routes/raindance_t1.json` was re-searched.
Concept sources: none (video content).
Probes:
- `generated/probe/raindance-clip-1/` (BASE `983a11bf`; sanity: grab 23740 and capture 43220 reproduced exactly; two namespace-only compile fixes);
- `generated/probe/raindance-clip-2/` (same BASE, cumulative patch; round-1 rows reproduced identically; no fixes).

Both evaluate candidate keys through the production `shell::cameraTrackShot` with the map (eye clipping included). They count a sample as "in frame" when the line from the eye is clear and the target is within 35° of yaw and 20° of pitch of the camera's aim.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

Re-shoot the raindance third of the "Grab a flag" section (`generated/advent/02/feature.mp4`, 8.00 s) on the new route. The bot is seen at its grab with the flag, fast-forwarded home, and seen at its capture with the home flag. The section keeps its length and its other two routes.

## Scope

- In, under `tools/capture/advent/02/`:
  - `feature_raindance_t1.track` rewritten;
  - `feature.sh`: the raindance `route` line's two times and the header comment;
  - `feature_edit.json`: the raindance clips;
  - README: the raindance track description, its capture line and the raindance stills' names.
- Out:
  - katabatic and dangerous crossing (unchanged; their routes' grabs are clear under the line rule, probe flaggrab-1);
  - the gameplay section (`PLAN-advent-02-gameplay-midairs.md`);
  - the route search survey and the Doxygen nits of ISSUE 26-12-06-24, which stay in that issue;
  - code.

## Current state

- **`feature.sh`** runs `route raindance_t1 24970 43490`.
  - `route` records the bot's run with `scene_replay`, and stops with "shift feature_edit.json and feature_raindance_t1.track" unless the digest's grab and capture times equal the two arguments.
  - It then captures from grab − 1400 to capture + 600 with `feature_raindance_t1.track`.
- **`feature_raindance_t1.track`** is cut for the old route, which grabbed from under the deck:
  - an orbit at 23570;
  - a follow from 25270 with smooth 400;
  - `pov` at 41990;
  - a follow at 43090.
- **`feature_edit.json`**, raindance clips:
  - 700–1700 with audio;
  - 1700–19570 at 2329 %;
  - 19570–19953 with audio;
  - then a 517 ms image still of `cap_raindance_t1/frame_001197.png`, because the old bot ran into the base and out of every shot.

  Each route gets about 2667 ms of the 8000 ms section:
  - katabatic: 900 + 22690 / 29.58 + 1000;
  - dangerous crossing: 1000 + 23860 / 32.85 + 940.
- **New route** (probes): the grab is at 23740 and the capture at 43220 (recording ms = digest ms).
  - The bot comes in from the west at about 50 m/s: direction (0.964, 0.266), climbing 6-15 m/s. At grab − 1400 it is 70 m from the flag; it takes the flag on top of the stand at (-104613, 293405, 56352).
  - At the capture it comes south at about 29 m/s and ends 1.4 m from its own flag at (54187, -326205).
- **Candidate scores** (both = bot and flag in frame):

  | window | key | score |
  |---|---|---|
  | grab − 700 … grab + 300 (what the edit shows; 20 ms steps) | `orbit 0 radius 10000 height 3000 rate 0 phase 225` | both 1.00 (10 of 19 candidates reach 1.00; printed order picks this one) |
  | grab + 300 … capture − 1500 (200 ms steps) | `follow 0 eye 4500,-8000,5000 at 1500,6000,0` (the old run-home shot) | bot 1.00, carried flag 1.00 |
  | capture − 1400 … capture + 600 (50 ms steps) | `orbit 0 radius 10000 height 3000 rate 0 phase 45` | bot 1.00, both 0.80 (the best; ties `phase 90`) |

  - At the grab instant the phase-225 orbit's eye is at (-111684, 286334, 59352), 10.4 m from the bot, with the flag 3.2° above the bot in the picture.
  - At the capture instant the phase-45 eye is at (61891, -317928, 43598), with the home flag 2.1° beside the bot.

## Design

### `feature_raindance_t1.track`

```
# raindance_t1 route bot (agent 0): grab 23740, capture 43220.
# The bot comes in from the west at about 50 m/s and takes the flag on top of the stand. A fixed
# orbit 10 m out and 3 m up, south-west of the bot, keeps the bot and the flag in one frame
# through the grab.
orbit   @22340            0 radius 10000 height 3000 rate 0 phase 225
# The run home from higher and further back, looking past the bot's right: the carried flag sits
# left of the path.
follow  @24040 smooth 400 0 eye 4500,-8000,5000 at 1500,6000,0
# The capture from a fixed orbit 10 m out and 3 m up, north-east of the bot, the home flag beside
# it; the bot stays in frame after the capture, so no held still is needed.
orbit   @41820            0 radius 10000 height 3000 rate 0 phase 45
```

The orbit at 41820 cuts inside the fast-forward clip (2801 %), where a cut is not visible.

### `feature.sh`

- `route raindance_t1 24970 43490` becomes `route raindance_t1 23740 43220`.
- In the header comment, "(raindance ends on a held still of a capture frame, taken just after its capture)" is deleted.

The capture window follows from the arguments: 22340 to 43820 (21480 ms of mp4).

### `feature_edit.json`, raindance clips

The three katabatic and three dangerous crossing clips are unchanged. The four raindance entries become three; the image still goes:

| # | file | in_ms | out_ms | speed | length |
|---|---|---|---|---|---|
| 4 | `raindance_t1.mp4` | 700 | 1700 | audio | 1000 (grab − 700 … grab + 300) |
| 5 | `raindance_t1.mp4` | 1700 | 20380 | `speed_percent` 2801 | 18680 / 28.01 = 666.9 |
| 6 | `raindance_t1.mp4` | 20380 | 21380 | audio | 1000 (capture − 500 … capture + 500) |

- The capture lies at mp4 time 43220 − 22340 = 20880.
- The raindance third is 2666.9 ms; the section stays 8000 ms within a frame (2667.1 + 2666.9 + 2666.3).

### README

- **Track description:** the raindance part of the `feature_*.track` line now reads: "raindance: a fixed orbit south-west of the bot through the grab, the run-home follow shot, a fixed orbit north-east of the bot through the capture".
- **Edit description:** drop "Raindance's capture clip is 0.38 s of video and a 0.52 s held still of capture frame 1197 …".
- **Capture line:** `--capture-from 22340 --capture-to 43820`.
- **Stills:** the raindance range stays frames 160-319 with no held still. Frame 300 becomes `feature_09_raindance_after_capture` (the capture is at about frame 290). Frames 185, 202, 212 and 280 keep their names.

### Blast radius

No code: 4 files in `tools/capture/advent/02/`, no BUILD targets, no dependents. About 15-25 coder turns; most of the time is one `feature.sh` run (three scene replays and three captures).

### Derived data

- `generated/advent/02/raindance_t1.ubreplay`, `.digest`, `cap_raindance_t1/`, `raindance_t1.mp4`, `feature.mp4` and the stills are rebuilt by `feature.sh`.
- P-REP-34's "(the raindance capture ends on a half-second still)" and its ISSUE 26-12-06-24 note go (orchestrator).
- ISSUE 26-12-06-24 keeps only its survey and Doxygen parts (orchestrator).

## Acceptance criteria

1. `feature_raindance_t1.track` equals the block above, except for a fallback named in the commit message.
2. `feature.sh` runs to the end: the digest check passes with 23740 and 43220.
3. `python3 tools/clip_edit/edit.py tools/capture/advent/02/feature_edit.json /dev/null --dry-run` exits 0 with a total of 8000 ms ± 17 ms (one frame).
4. The commit message gives the `ffprobe` duration of `feature.mp4` (8.00 s ± 1 frame).
5. The art critic passes the raindance stills:
   - at the grab, the bot and the flag are in one frame;
   - the run home shows the carried flag;
   - at the capture, the bot and its home flag are in one frame;
   - no frame inside a wall or the bot.

## Fallbacks, decided now

- **The grab orbit frames the flag behind the stand's parapet, or the bot is too small.** Use `phase 180` (also 1.00 in round 2). If that fails too, use `radius 14000 height 1500 phase 225` (1.00).
- **The capture orbit loses the home flag behind a wall in the edited second.** Use `phase 90` (tied at 0.80 in round 1).

Name any fallback in the commit message.

## Test contract

No code, so no tests. The edit list is checked by `--dry-run`, the route times by `feature.sh`'s digest check.

## Playtest steps

P-REP-34 stands; the orchestrator drops its raindance still note.

## Sequencing

1. `feature_raindance_t1.track`, the `feature.sh` route line and comment, and the raindance clips of `feature_edit.json`, in one commit. The digest check ties them together.
2. Run `feature.sh`, judge the frames, apply a fallback if needed, then README and stills.

## Out of scope / follow-ups

- ISSUE 26-12-06-24's survey part (the access-fan flood ignores `flagLineClear`) and its three Doxygen nits.
- `PLAN-advent-02-gameplay-midairs.md` edits other README sections of the same file; whichever merges second rebases its README hunk.

## Open questions

None.

## Ready checklist (planner)

- [x] No API.
- [x] Every number has a source: route times (probe sanity), keys and scores (probes 1-2); edit arithmetic recomputed (capture at 20880; fast-forward 18680 / 28.01 = 666.9 ms; section 8000 ± 1 ms).
- [x] Every "Current state" claim is cited from the scripts, the edit list and the probes.
- [x] Premises carry probe results with passed sanity lines; round 2 decided by the rule fixed before it ran.
- [x] Track times are 10 ms multiples; P-REP-34 and ISSUE 26-12-06-24 exist.
- [x] No dependency edge; fits the size limit.
- [x] Acceptance criteria cover every "In" line; open questions are empty.
