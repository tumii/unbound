# PLAN-advent-08-redo-p12: video 08 rework, points 1 and 2

Status: ready
Pair: low
Backlog source: `docs/backlog/advent-learning-improve-08.md`:
- "first scene: the throw key shall be pressed WHILE the gun is firing, directly at the start of the scene. We also need to make the press more visible => can we gray out the scene EXCEPT the border and its context? … both in first and third person view";
- "the other Clear could stand a few cem more to the right, so it does not see the hof (spell it HoF please) at first, but when it steps back, it sees it and throws its sticky. This does not need a third person, but again the focus for the first few hundred ms, so it is seen that the key IS HELD until the HoF comes into view";
- "throwing scene: thrower pov can be cut after the flag fell lower than the crosshair; pickuper could approach more closely aimed at the flag (not full on, but just slightly off, so that we see the arm in 1st person slomo, too)".

Developer's decisions in planning:
- in 1b the HoF backs into the Clear's view (the Clear does not move);
- the gray-out leaves the F badge plus a margin in colour, using `PLAN-lesson-spotlight`'s `spotlights`.

Concept sources: as for the original footage (`guidance/unbound - gunplay.csv` row "the arm slot"). No row changes.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

Rework video 08's points 1 and 2 after the developer's review:
- **1a:** the Clear taps the arm key with its first launcher shot, so the clip shows both at once and gets shorter.
- **1b:** the Clear holds the key while the HoF is out of sight on the stand and releases when the HoF backs into view at 1a's retreat point.
- **Gray-out:** both 1a clips and 1b open with everything but the F badge grayed.
- **1b third person:** dropped.
- **1d:** the thrower's first person ends once the flag falls below the crosshair.
- **2a:** the medium walks in looking down at the flag, 12° off its heading, so the arm's claw shows in first person during the slow motion.

This is the second of five video-08 rework plans. It needs `PLAN-lesson-spotlight` landed.

## Scope

- In, all under `tools/capture/advent/08/`:
  - `throw.sh`:
    - `s1a`: arm tap at 500, the heavy named `HoF`, one check line changed, `c1a_pov`/`c1a_tp` shortened;
    - `s1b`: rewritten (new Clear spot and pitch, the HoF on the stand, 1a's salvo), checks rewritten;
    - `c1b_pov` through a new track with an x2 span, `c1b_tp` removed;
    - `c1d_pov` shortened;
  - new `s1b_pov.track.ubd`; delete `s1b_tp.track.ubd`;
  - `flag.sh`: `s2a` gets one extra `look`;
  - `lesson.json`: the segments of `c1a_pov`, `c1a_tp`, `c1b_pov`, `c1d_pov`; delete the `c1b_tp` segment;
  - `SCENES.md`: the point-1 section and `s2a`'s rows.
- Out:
  - `s1c`, `s1d`'s scene, `c1a_in`, `c1c`, `c1d_tp`, `s2b`, `s2c`, `s3c` (the rail plan rewrites `s3c`);
  - `weapon.sh`, `grapple.sh`, `notes.sh`, `coda.sh`;
  - any C++ or `lesson.py` change.

## Current state

- `throw.sh` (quoted in full in `08/SCENES.md` point 1):
  - `s1a`: arm tap at 2600, heavy `name=hof`;
  - `s1b`: Clear at (−198470, −155643), `look:-11.70,10.09`, `throw_hold:2000@200`, the heavy at (−174103, −160687) and a spammer at (−145102, −183136);
  - captures `c1a_pov`/`c1a_tp` rec 300–3800, `c1b_pov` 0–2900 (`pov`), `c1b_tp` 1500–5400 (`s1b_tp`), `c1d_pov` 0–2500.
- `flag.sh`:
  - the `med` array sets `look:21.74,0@0` and `move:f:2500@4300`, aimed straight at the flag's rest (−188190, −125507);
  - `s2a` grabs at 5250, `c2a_pov` rec 4000–6200 through `s2a_pov` (x0.5 over rec 4940–5440).
- The time rule (`08/SCENES.md`): trace tick = scene + 3010; rec = scene − 10.
- `lesson.json`:
  - point-1 boxes are `1318,1032,34,32` around the F badge, whose rectangle is `1324,1038,22,20` (`SCENES.md` "F badge");
  - `c1b_tp` is segment 5 (`in_ms` 100, `out_ms` 2966) with an `x2` mark.
- Flag reach (`docs/status/animation.md`): from 5 m outside the grab radius the arm reaches as a chain; "a flag up to about 20° off the heading puts the claw in the first-person frame".

## Design

Numbers come from probes `redo08-p12-1` … `-4` (`probes/redo08-p12-{1,2,3,4}/`, BASEs `22b95fd`, `d555037`, `f5283e2`, `f5283e2`). They used `scene_replay` with the commands below. Sanity rows reproduced today's `throw.sh` and `flag.sh` checks.

One unconfirmed premise: round 1's static line-of-sight count missed its sanity row. It saw only 1 of 5 points of today's 1b heavy, which today's capture shows. The claims "the HoF on the stand is hidden from the new spot" and "it is visible at the retreat point" therefore rest on that count (stand 0/5, retreat 5/5, with 3 m of lateral margin on the hidden side) and are confirmed on stills below.

### 1a

`s1a` differs from today in two arguments: `--do throw_hold:150@500` (was `@2600`) and `name=HoF` (was `name=hof`).
- Measured (round 1, `s1a_e`):
  - the sticky leaves at 1060, between launcher shots 1 (510) and 2 (1010);
  - the HoF takes 155, 155, 141, backs out and rests at the retreat point alive;
  - the sticky bursts at 3500 at today's spot beside the −axis lower door;
  - projectile ids: launcher rounds 0, 1, 3, 4, sticky 2.
- Checks:
  - `event explosion 0 4 grenade -156063 -166793 120942` becomes `event explosion 0 2 grenade -156063 -166793 120942`;
  - the other four lines stay. Round 1 printed `event damage 0 1 141 explosion`, `event explosion 0 3 launcher_grenade -168718 -163770 119526` and both agent lines unchanged.
- Captures:
  - `c1a_pov` and `c1a_tp` rec 300–2400 (raw ≈ 2100). They show the tap at raw 190 during the first shot, the sticky leaving at raw 750, and launcher shots 2–4;
  - `c1a_in` unchanged.

### 1b

```sh
scene08_run s1b --mode ctf "${loadout[@]}" --ego-team 2 --spawn-xy -202874,-154947 --until 7000 \
    --do look:-9.90,2@0 --do throw_hold:2800@200 \
    --agent suit=heavy,team=1,x=-168800,y=-163656,z=119486,yaw=-29.16,armor=4,name=HoF \
    --do 1:move:b:700@2400 \
    --agent suit=medium,team=2,x=-150545,y=-184680,weapons=sword\;pistol\;disc_launcher_s\;grenade_launcher_m,grenade=sticky:explosive,slot=3,name=spam \
    --do 2:look:107.13,8.89@0 --do 2:aim_point:-156085,-166700,121986@480 \
    --do 2:fire@500 --do 2:fire@1000 --do 2:fire@1500 --do 2:fire@2000
```

- **The Clear** stands 34 m out along the tunnel axis and 9 m to the side, at stand + 34·(−0.8732, 0.4873) − 9·(0.4873, 0.8732) m. That is 4 m further out and 1.5 m further right than today. Round 1's grid gives stand 0/5 and retreat 5/5 there, with stand 0 from lateral −7 to −13 m.
- **The HoF** starts on the stand as in 1a, at armour 4 % (140) because 1a's salvo is absorbed by its shield (round 1: 140 armour, 49 shield at 3500). The spammer fires 1a's salvo from 1a's Clear spot; the HoF backs out at 2400 for 700 ms to 1a's retreat point (−174356, −159926).
- **The Clear** holds F from 200 and releases at 3000. Measured (round 4):
  - the sticky leaves at 3070 and hits the HoF at 3750 (1 projectile damage), sticking to it;
  - it bursts at 5750 for 188 damage and kills the HoF;
  - margins: at release 3000 or 3200, yaw −9.90 kills at pitches 1, 2, 3 and 4; yaw −9.40 kills at 1–3. Pitches 5–14 fly over the HoF.

Checks (replace today's five `s1b` lines):

| line |
|---|
| `event fire 0 0 grenade` |
| `agent 1 1 -174356 -159926 119486 0 0 -32 140 49 4000 4 mortar 5 grenade 0 0 0 0 0 0 0` (the HoF at rest at the retreat point before the burst) |
| `event damage 0 1 1 projectile` |
| `event damage 0 1 188 explosion` |
| `event death 0 1` |
| `event explosion 0 0 grenade -174758 -159444 120677` |

`s1b_pov.track.ubd` (new; delete `s1b_tp.track.ubd`):
```
# s1b_pov.track.ubd: scene s1b in the Clear's first person; double speed through the sticky's fuse (rec 3300 to 5500).
pov     @0 0
speed   @3300 200 ramp 100
speed   @5400 100 ramp 100
```

Capture `c1b_pov` from `s1b`, track `s1b_pov`, rec 0–6000, `keys` HUD:
- raw = 3300 + 67 + (5400 − 3400) / 2 + 67 + 500 = 4934;
- the release at raw 2990, the hit at rec 3740 → raw 3300 + 67 + 170 = 3537, the kill at rec 5740 → raw 3300 + 67 + 1000 + 67 + 240 = 4674.

Delete the `c1b_tp` capture.

### 1d

- Measured (round 1, `s1d` flight from the thrower's eye, 1665 mm over its feet):
  - the flag leaves 31° up at 860, crosses the 20° view pitch at about 990, and is 10° below it at 1400.
- `c1d_pov`: rec 0–1500; scene unchanged.

### 2a

In `flag.sh`, `s2a` alone gets `--do look:9.74,-30@4000` after the `med` array:
- the heading turns 12° right of the flag's bearing (21.74), so the flag stands about 12° left of centre;
- the view pitches down 30° (the flag is 5 m below the eye at 8 m).
- Measured (round 1, the same look from 10 ms): the medium still grabs, at 5240, with pitch −20 and −30 giving identical lines, and 6° and 9° grab at 5230.
- Placing the look at 4000 leaves `s2a`'s 4000 check line unchanged: the input at 4000 acts on the block at 4010. The medium only stands until 4300, and its walk follows the view yaw from 4300 on, so the probe's walk is the scene's.
- Checks: both `s2a` lines unchanged. `s2b`, `s2c` and `s3c` do not get the look.
- `c2a_pov` and `c2a_tp`: unchanged rec 4000–6200. The grab at rec 5230 falls inside `s2a_pov`'s x0.5 span (rec 5140–5440).

### Lesson (`lesson.json`)

Spotlight rectangle: the F badge `1324,1038,22,20` grown to three times its size about its centre, `1302,1018,66,60` (inside the 1536 × 1080 area; y + h = 1078).

| segment | in–out | boxes | spotlights | marks |
|---|---|---|---|---|
| `c1a_pov` | 100–2100 | `1318,1032,34,32` 150–900 | `1302,1018,66,60` 150–750 | none |
| `c1a_tp` | 100–2100 | `1318,1032,34,32` 150–900 | `1302,1018,66,60` 150–750 | none |
| `c1b_pov` | 100–4900 | `1318,1032,34,32` 190–2990 | `1302,1018,66,60` 190–790 | `x2` fast 3300–4434 |
| `c1d_pov` | 100–1400 | none | none | none |

- The `c1b_tp` segment is deleted. Its panel text and note are the same as `c1b_pov`'s, which keeps "can be held indefinitely".
- Bodies and notes are unchanged.
- The lesson's length changes by (2000 − 3400) · 2 + (4800 − 2800) − 2866 + (1300 − 2400) = −4766 ms. Removing a mid-run cut segment changes no fade.

### Blast radius

No Bazel target and no header. Files: `throw.sh`, `flag.sh`, `s1b_pov.track.ubd` (new), `s1b_tp.track.ubd` (deleted), `lesson.json`, `SCENES.md`. About 40–60 coder turns.

### Derived data

`throw.sh`'s checks change as listed; `flag.sh`'s do not. The final render is rebuilt by the orchestrator's playtest step.

## Acceptance criteria

- `THROW_CHECKS_ONLY=1` and `FLAG_CHECKS_ONLY=1` runs exit 0 with the lines above. `throw.sh`'s summary echo states the new check count (fifteen today, sixteen after: 1a five, 1b six, 1c three, 1d two).
- The captures `c1a_pov`, `c1a_tp` (raw within 50 ms of 2100), `c1b_pov` (of 4934) and `c1d_pov` (of 1500) exist. `c1b_tp` is no longer captured.
- `lesson.py 08 --dry-run` prints a `total_ms` exactly 4766 below the same command on this plan's base commit, and loads without error (the spotlights pass `PLAN-lesson-spotlight`'s checks).
- `SCENES.md` point 1 and the `s2a` rows describe the new scenes, checks, captures and measured raw lengths. The probe's line-of-sight caveat is noted, with these stills (raw ms) and a verdict each:
  - `c1a_pov` 300: FIRE and F lit together, the frame gray except the F badge;
  - `c1a_pov` 900: the sticky leaving while the launcher stays in hand, the frame in colour;
  - `c1a_tp` 300: the same gray-out in third person;
  - `c1b_pov` 400: the frame gray except the F badge;
  - `c1b_pov` 1500: F held, no heavy visible through the +axis lower door;
  - `c1b_pov` 2950: the HoF visible in or at the door, F still lit;
  - `c1b_pov` 4674: the burst on the HoF;
  - `c1d_pov` 1300: the flag below the crosshair;
  - `c2a_pov` 1300 (in the x0.5 span): the arm's claw reaching for the flag in the frame.
- **Fallbacks** (record each applied in `SCENES.md`; no question needed):
  - `c1b_pov` 1500 shows the heavy: keep the scene and note "HoF visible before its retreat" in `SCENES.md` and the hand-off, so the orchestrator opens a backlog note;
  - `c2a_pov` 1300 shows no claw: change the look to `look:12.74,-30@4000` (9° off; round 1 grabs at 5230), re-run the checks and the two `c2a` captures.
- No file outside `tools/capture/advent/08/` changes. `tools/run_tests.sh` and the three merge-gate scripts exit 0.

## Test contract

None: no public function and no target. The scene checks are the regression net, and the stills are the review material.

## Playtest steps

P-REP-84. Video 08 points 1 and 2 footage. With a display, from the repo root, run `tools/capture/advent/08/throw.sh` and `flag.sh`, then `python3 tools/capture/advent/lesson.py 08`, and watch the first 30 s of `generated/advent/final/08.mp4` at 1080p.
- Correct:
  - in the first two shots the Clear fires the launcher and presses F at the same moment, while everything but the F key is gray for about half a second;
  - in the 1b shot F stays lit for about three seconds with no heavy in sight, the heavy backs into the doorway, F goes dark as the sticky flies onto it, and it dies after a double-speed stretch;
  - the flag-throw first-person shot ends shortly after the flag drops below the crosshair;
  - in the grab first-person shot the claw reaches into view during the slow motion.
- Wrong:
  - the gray-out covering the F key or the right-hand panel;
  - the heavy visible before F is released;
  - a box or gray-out on the wrong spot.

## Sequencing

1. `throw.sh` (`s1a`, `s1b`) and `s1b_pov.track.ubd`; delete `s1b_tp.track.ubd`; run `THROW_CHECKS_ONLY=1`.
2. `flag.sh` (`s2a`); run `FLAG_CHECKS_ONLY=1`.
3. Captures and stills; fallbacks.
4. `lesson.json`, the dry run, `SCENES.md`.

Every step leaves a green tree (no target). Land after `PLAN-lesson-spotlight` (needs `spotlights`). It shares `lesson.json` and `SCENES.md` with the other rework plans (disjoint segments and sections), so the orchestrator lands them one after another.

## Out of scope / follow-ups

- `PLAN-advent-08-redo-p4` (point 4, design card, coda), `PLAN-advent-08-redo-p3` (point 3: drop `c3a_pov`, the 3b sweep) and `PLAN-advent-08-redo-rail` (3c) follow.
- The static line-of-sight probe's undercount of today's 1b heavy (1 of 5) may mean the `clearanceAlong` sampling misreads the tunnel mouth. That only matters for future probes; no issue is opened from a probe.

## Open questions

None.

## Ready checklist (planner)

- [x] No public function.
- [x] Scene numbers come from probes with passing sanity rows, except the line-of-sight count, whose sanity failed. That premise is stated as such and confirmed on stills with a fallback.
- [x] Raw lengths and the lesson delta were recomputed from the speed keys and segment spans.
- [x] Playtest step absolute; P-REP-84 is free.
- [x] Times are multiples of 10.
- [x] No target; no dependency edge.
- [x] Open questions empty.
