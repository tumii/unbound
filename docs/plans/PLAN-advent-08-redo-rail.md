# PLAN-advent-08-redo-rail: video 08 rework, scene 3c (the rail light)

Status: ready
Pair: low
Backlog source: `docs/backlog/advent-learning-improve-08.md`:
- "rail scene: shooter shall be on the other side of the building, at around the pagoda further uphill, shoots the flag carrier from up there once, and then again while skiing down";
- "keep first person, but speed up the ski to the flag";
- "the bot runs through the flag 2 times on cam, at 1x".

The developer decided in planning: first person through both slugs and the ski, then a fixed third-person eye near the flag at 1x.

Concept sources: as for the original footage (`guidance/unbound - gunplay.csv` row "the arm slot": a weapon in the arm slot leaves no hand for the flag). No row changes.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

Scene 3c of video 08 shows a team-1 light with the railgun on its arm:
- it shoots the flag carrier from the pagoda uphill, then again while skiing down, which kills the carrier;
- it skis straight through the dropped flag and leaves it lying, because the arm holds a weapon.

Both clips run at 1x through the same pass: the first person at double speed over the ski and 1x from 0.6 s before the flag, then a fixed third-person eye beside the flag.

The draft asks for two run-throughs. The scene can only make one, so it shows that one pass twice: once in first person and once from the third-person eye, both at 1x. Probe rounds 5 and 6 found no second pass:
- after the pass the light leaves the slope at 18 m/s;
- in the air no `look` or `move` changes its path;
- a turn before the take-off stops it on the ground 28 m beyond the flag.

A real second pass is a follow-up.

This is the last of five video-08 rework plans. It replaces P-REP-82 with a step for the whole reworked video.

## Scope

- In, all under `tools/capture/advent/08/`:
  - `flag.sh`: scene `s3c`, its checks, its two captures, and the header comment's `s3c` line;
  - `s3c_pov.track.ubd` and `s3c.track.ubd` rewritten;
  - `lesson.json`: the `c3c_pov` and `c3c` segments;
  - `SCENES.md`: the `s3c` rows, checks, captures, speed spans and the `s3c.track.ubd` paragraph.
- Out:
  - `s2a`, `s2b`, `s2c` (`s2a` is `PLAN-advent-08-redo-p12`'s);
  - other scripts; any C++ or `lesson.py` change.

## Current state

- `flag.sh` lines 52–55: the rail light stands at (−190967, −145313), yaw 82.02. It fires at 5450 and 7050 under `aim_lead:0` from 5250, then walks at yaw 58.29 from 7260.
- Checks, lines 69–71: `agent 0 2 -187842 -124238 107361 …` at 5500, `event damage 2 0 176 projectile`, `flag 0 1 dropped 0 -176333 -121631 107982`. Plus the no-grab check (lines 72–75). The summary echo says "fifteen".
- Captures, lines 86–87: `c3c_pov` rec 5300–7400 (`pov @0 2`) and `c3c` rec 5300–11400 (a wide `pose` with x2 7400–10600).
- `lesson.json`:
  - `c3c_pov` is `in_ms` 100, `out_ms` 2100, with the pointer "slugs refill like grenades";
  - `c3c` is `in_ms` 100, `out_ms` 4466 with an x2 mark.
- The time rule (`08/SCENES.md`): trace tick = scene + 3010; rec = scene − 10. Ramps play at their average speed (a 100 ms ramp from 100 % to 200 % takes 67 ms raw).
- The pagoda: `pagoda1` in world (−204183, −239544), base top 141.1 m (`world/dangerous_crossing_t1_test.cc`).

## Design

Numbers come from probes `redo08-p12-2` (the line-of-sight grid on the slope), `-3`, `-4`, `-5` and `-6` (`probes/redo08-p12-{2,3,4,5,6}/`, BASEs `d555037`, `f5283e2`, `f5283e2`, `970728d`, `d6150ff`). Each later round reproduced the previous round's numbers as its sanity row.

```sh
scene08_run s3c "${med[@]}" --armor 30 --shield 0 --until 13500 \
    --agent suit=light,team=1,x=-205000,y=-235000,yaw=80,weapons=speed_lance\;pistol\;disc_launcher_s\;none\;none\;railgun,arm=weapon,slot=5,name=rail \
    --do 2:aim_lead:0@4500 --do 2:fire@5450 \
    --do 2:jump@5700 --do 2:ski:7000@5700 --do 2:move:f:10000@5700 --do 2:jet:800@5700 \
    --do 2:fire@7100 --do 2:look:69,0@7300 --do 2:jet:1000@10500
```

- **The light** stands 6 m east and 4.5 m north of the pagoda, on the slope at feet z 150.1 m. That is 42.6 m above the medium. Round 2's grid sees the medium on both of its runs from there (5/5 points).
- **The two slugs** (round 4):
  - slug 1 is fired at 5460 and hits at 5480 for 275;
  - the light jumps and skis down from 5700;
  - slug 2 is fired at 7110 and kills at 7130 for 182;
  - the flag drops at (−176239, −121685, 107959).
- **The steer:**
  - from 7300 the light looks at yaw 69. After the carrier dies, `aim_lead` has no live target and the view follows `look`; dropping the earlier `aim_point` changed nothing (round 6).
  - The light lands at 9580 (59 environment damage), jets at 10500, lands again at 11890 (21) and skis through the flag at 12440, 0.96 m from it at 18.6 m/s.
- **Margins:** yaw 70 passes at 1.43 m and yaw 71 at 2.02 m (rounds 4 and 5).
- **The flag stays `dropped`** in every run: the light carries no flag hand while its arm holds the railgun.

Checks (replace the three `s3c` lines; the no-grab check stays):

| line | meaning |
|---|---|
| `event damage 2 0 275 projectile` | slug 1 from the slope |
| `event damage 2 0 182 projectile` | slug 2 while skiing |
| `event death 2 0` | the kill |
| `flag 0 1 dropped 0 -176239 -121685 107959` | the drop, still dropped at the end |
| `agent 2 1 -177142 -121354 108396 6407 17516 8824 420 500 470 5 railgun 1 weapon 1 0 0 0 311 855 416` | the light on the flag at 12440 |

The summary echo becomes "all seventeen checks and the no-grab check pass". The header comment's `s3c` line becomes: "s3c: a team-1 light with the railgun on its arm shoots the medium from the slope by the pagoda, skis down, kills it with its second slug at 7130, and skis through the dropped flag at 12440 without taking it".

### Tracks and captures

`s3c_pov.track.ubd`:
```
# s3c_pov.track.ubd: scene s3c in the rail light's first person; double speed through the ski,
# back to normal speed 0.6 s before it skis through the flag.
pov     @0 2
speed   @7400 200 ramp 100
speed   @11700 100 ramp 100
```

`scene08_capture c3c_pov s3c s3c_pov 5300 12700 keys 1536x1080 config`:
- raw = (7400 − 5300) + 67 + (11700 − 7500) / 2 + 67 + (12700 − 11800) = 5234;
- slug 1 at raw 150 (rec 5450);
- the kill at raw 1820 (rec 7120);
- x2 from raw 2100 to 4300;
- the flag at raw 2100 + 67 + 2100 + 67 + 630 = 4964 (rec 12430).

`s3c.track.ubd`:
```
# s3c.track.ubd: scene s3c from 11.8 m west of the dropped flag, a few metres over the ground,
# looking east: the rail light skis in from the right and through the flag.
pose    @0 eye -188000,-121685,113000 at -176239,-121685,108500 fov 70
```

- At 11.8 m the frame's half-width is 8.3 m (horizontal half-angle 35°), so the light at 18 m/s stays in frame for about 0.9 s around the pass.

`scene08_capture c3c s3c s3c 11600 13000 no 1536x1080 config`: raw ≈ 1400; the flag pass at raw 830 (rec 12430).

### Lesson

- `c3c_pov`: `in_ms` 100, `out_ms` 5200, `marks` `[{"from_ms": 2100, "to_ms": 4300, "kind": "fast", "label": "x2"}]`. The pointer, body and note are unchanged.
- `c3c`: `in_ms` 100, `out_ms` 1380, no `marks`; body and note unchanged.
- Length change: (5100 − 2000) + (1280 − 4366) = +14 ms.

### Blast radius

No target, no header. Five files (`flag.sh`, two tracks, `lesson.json`, `SCENES.md`). About 30–45 coder turns.

### Derived data

`flag.sh`'s `s3c` checks, as listed.

## Acceptance criteria

- `FLAG_CHECKS_ONLY=1 tools/capture/advent/08/flag.sh` exits 0 with the lines above and the no-grab check.
- The full script writes `c3c_pov` (raw within 50 ms of 5234) and `c3c` (raw at least 1380).
- `lesson.py 08 --dry-run`'s `total_ms` is exactly 14 above the same command on this plan's base commit.
- `SCENES.md` describes the new `s3c`, its checks, captures with measured raw lengths and speed spans, and these stills (raw ms), each with a verdict:
  - `c3c_pov` 100: the medium far below, the pagoda's slope underfoot;
  - `c3c_pov` 1820: the kill, the flag dropping;
  - `c3c_pov` 4900: the flag ahead near the crosshair;
  - `c3c` 830: the light on the flag, the flag still on the ground after it.
- **Fallback** (recorded in `SCENES.md` if applied): if `c3c` at 830 shows terrain covering the light or the flag, raise the eye to z 118000 and keep `at` unchanged.
- No file outside `tools/capture/advent/08/` changes. `tools/run_tests.sh` and the three merge-gate scripts exit 0.

## Test contract

None: no public function and no target.

## Playtest steps

P-REP-87. Video 08 scene 3c footage. With a display, from the repo root, run `tools/capture/advent/08/flag.sh` and watch `generated/advent/08/c3c_pov.mp4` and `c3c.mp4`.
- Correct:
  - from the slope by the pagoda the light hits the flag carrier far below, jumps, and while skiing down fires again and kills it;
  - the ski runs at double speed and slows to normal just before the light skis straight over the dropped flag, which stays on the ground;
  - the third-person shot shows the same pass from beside the flag.
- Wrong:
  - the flag picked up or moved by the light;
  - the speed change after the pass;
  - the light outside the third-person frame at the pass.

P-REP-88 (supersedes P-REP-82; the orchestrator also deletes P-REP-84 … P-REP-87 when this one is confirmed). Video 08, "the arm slot", after the rework. With a display run `tools/capture/advent/08/throw.sh`, `flag.sh`, `weapon.sh`, `grapple.sh`, `notes.sh`, `coda.sh`, then `python3 tools/capture/advent/lesson.py 08`. Watch `generated/advent/final/08.mp4` (about 85 s) at 1080p. Texts change in `tools/capture/advent/08/lesson.json`.
- Correct:
  - The logo, from the CORE effect colour to green, then "today we learn about / the arm slot / in unbound".
  - **Point 1:** seven shots. In the opening shots the F key lights up together with the first launcher shot while the rest of the frame is gray. In the held-throw shot F stays lit until the heavy backs into view. The flag-throw first-person shot ends after the flag drops below the crosshair.
  - **Point 2:** four shots; at the grab under `x0.5` the claw reaches into view.
  - **Point 3:**
    - first, one third-person parade shot;
    - then the bridge sweep, whose rounds land on the laser dot until the crosshair shows an X and then burst in the air;
    - then the rail light shooting from the slope, skiing down and over the flag, with the arrow "slugs refill like grenades".
  - **Point 4:** the view rising smoothly from the roof's E to the orb, the X turning into the orb, the hook catching; then the third-person swing.
  - **The design note:** both tutorial jumps open close on the throw, then cut wide. The light lands standing on pillar B.
  - **The summary.**
  - **The coda:** the view turns down onto the flag and up again, the light jets after the catch; the green "... except shenanigans"; the ad.
- Wrong:
  - a box, gray-out or pointer at the wrong place;
  - a speed mark while the shot plays at 100 %;
  - text past the column's right edge;
  - a fade between shots of the same point.

## Sequencing

1. `flag.sh` (`s3c`, checks, header comment, captures) and both tracks; run `FLAG_CHECKS_ONLY=1`.
2. Captures, stills, the fallback.
3. `lesson.json`, the dry run, `SCENES.md`.

Each step leaves a green tree. Land last: after `PLAN-lesson-spotlight`, `-p12`, `-p4` and `-p3`, all of which edit `lesson.json`; `-p12` also edits `flag.sh` (`s2a`, a different scene).

## Out of scope / follow-ups

- **A real second run-through.** After the turn at 12500 (round 6, `early_-120`) the light stops on the ground at about (−175199, −97729), 28 m past the flag. A walk back from there toward the flag is unmeasured. A later probe round can add it as a third leg and a second check line.
- **The flag-hold rule.** The light passes 0.96 m from the dropped flag of its own team at speed and does not return it. In `s2b` a team-1 light without an arm weapon returns it by touch. The scene relies on this rule (`gunplay.csv` "the arm slot"), and the check pins it.

## Open questions

None.

## Ready checklist (planner)

- [x] No public function.
- [x] The whole scene ran in the sim (rounds 4–6, identical events in every run; each round's sanity row reproduced the last).
- [x] Raw lengths and the lesson delta were recomputed from the speed keys.
- [x] Playtest steps absolute; P-REP-87 and P-REP-88 free; the superseded steps are named.
- [x] Times are multiples of 10.
- [x] No target.
- [x] Open questions empty.
