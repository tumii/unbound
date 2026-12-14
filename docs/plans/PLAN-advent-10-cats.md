# PLAN-advent-10-cats: video 10 point 1 (weapon categories), scenes 1a–1d

Status: ready
Pair: normal
Backlog source: `docs/backlog/advent-learning-weapon-slots.md`, "4 categories". The draft:
- "deep Heavy stands on the bastion";
- "a) two light core offenders come up the long side ram: Heavy shoots a mortar, they explode (bullet point: large)";
- "b) a medium core offender comes up the long side ramp: Heavy takes out a medium disc launcher, shoot him off the ramp (bullet point: medium)";
- "c) a light core offender discjumps up to the front of the bastion: Heavy takes out a light impaler, midairs the offender twice, dead. (bullet point: light)";
- "d) a light core Capper comes in fast from the right, Heavy turns around quickly (we look at it in slowmo, to see the handgun pull out animation nicely), pulls out the shotgun, shoots the capper dead at almost point blank range (bullet point: side arm)".

It is refined in `docs/plans/PLAN-RUNWAY-advent.md`: "Video 10: weapons", the point 1 rows, "Point 1 picks (L-10-stage)", and piece L-10-cats.

Concept sources:
- `guidance/unbound - loadout.csv`, "specific": "a mortar ... is only available in 'large' and thus restricted to 'heavy armor'".
- `guidance/unbound - weapons - public summary.csv`, "unique weapons" / heavy "(large)": "mortar".

The mortar's fuse follows `guidance/deviation-mortar-fuse.md`: it arms 0.5 s after launch and bounces 1 s before it bursts. No other deviation or under-playtest file touches these rows.

Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

Footage for point 1 of the weapons lesson: the four weapon categories, each shown by one kill of the DEEP heavy "Bastion" on the north (DEEP) bastion of `ubd_stalactite_s`.
- **1a, large:** the mortar, fired down the gangway, kills two CORE lights at the ramp head.
- **1b, medium:** the medium disc launcher knocks a CORE medium off the serpentine.
- **1c, small:** two small-impaler rounds kill a CORE light in mid-air as it flies up the cliff.
- **1d, side arm:** the heavy turns to a CORE capper coming in fast from behind and draws the shotgun, shown slowed to 10 %. One blast at 4 m kills it.

The plan also writes video 10's shared `scene_lib.sh`, which L-10-lines and L-10-orbits source.

## Scope

- In:
  - `tools/capture/advent/10/scene_lib.sh`;
  - `tools/capture/advent/10/cats.sh`: four scenes, their checks, four captures;
  - four tracks: `s1a.track.ubd`, `s1b.track.ubd`, `s1c.track.ubd`, `s1d.track.ubd`;
  - `tools/capture/advent/10/SCENES.md`: the point-1 sections.
- Out:
  - points 2–5 (L-10-lines, L-10-orbits);
  - `10/lesson.json`, the texts and the `slow` speed mark on 1d (L-10-asm takes its times from `SCENES.md`);
  - any game, map, HUD or tool change.

## Current state

- **Map** `ubd_stalactite_s`, north (DEEP, team 2) bastion; world mm (runway, "Stage (developer)", probe `learn10-stage-1`).
  - The flag sits at (0, 237000), z 186670.
  - The terrace spans x −98…+37 m, y 246…290 m. Its floor is 186.67 m from the front edge back to y 261, falling to 183.33 m at the back.
  - The gangway runs along y = 285 m (floor 183.33 m, ceiling 211–222 m) to the ramp head at x ≈ 217–270 m.
  - The serpentine's top strip runs west of the terrace (y 241–249 m), with a drop of more than 30 m south of it.
- **scene_replay** (`tools/scene_replay/scene_replay_run.hpp`, `runSceneReplay` \detail):
  - It pre-rolls until the match is live, then places every scene body (`placeAgent`), so a body spawned in the air (1d's capper, `z=`) starts its flight at scene tick 0.
  - A body with `shield=` keeps that shield while no damage reaches it for the first `k_shield_regen_delay` − 10 ms.
- **Time rule:** the same as video 09 (`tools/capture/advent/09/SCENES.md`). In `ctf` the first trace `tick` line reads 3020000000, and a world at scene time P carries `tick` (P + 3010) ms. All four scenes measured this (`learn10-cats-1`, the `F` lines). Captures and track keys take recording ms = scene ms − 10.
- **Tracks** (`src/unbound/shell/camera_track.hpp`, `parseCameraTrack`):
  - `follow` places eye and look point in the agent's body frame by its view yaw alone (`bodyFramePoint(anchor, yaw, …)`).
  - `speed @<ms> <percent> [ramp <ms>]` takes a percent that is a multiple of 5, from 5 to 400 (`unbound/common/playback_speed.hpp`: `k_playback_speed_step_percent = 5`, max 400). Each speed key's time plus its ramp must not pass the next key's time.
  - At fov 70 and 1536 × 1080 the half-angles are 35° horizontal and 26.2° vertical; at fov 20 they are 10° and 7.1°.
- **Side-arm draw:** 50 ms (`k_sidearm_switch_divisor`, `unbound/game/loadout.hpp`; runway, "Side-arm draw").
- **Helpers to copy:** `tools/capture/advent/09/scene_lib.sh` (`scene09_setup`, `scene09_run`, `scene09_expect_trace`, `scene09_capture`, `scene09_sweep`). The HUD set `keys` (`tools/capture/advent/config.sh`) shows the followed agent's keys, here those of the viewer, agent 0 (the heavy).
- **Blast push:** `main` has the Tribes 2 agent blast push as its only rule (`393a62d`, merged in `e007c84`). It throws a hit suit much further than the earlier rule did.
- **Measurements:**
  - Probe `learn10-lines-2`, BASE `b69c2b7`, after the blast-push merge (`probes/learn10-lines-2/output.txt`). It ran exactly the commands below under `scene_replay --mode ctf --viewer 0`. Its sanity lines passed. Every number and check line below comes from it.
  - Probe `learn10-lines-3`, BASE `166a439`, chose 1b's camera on that path. Between that BASE and `b69c2b7` only voice and rules files changed.
  - Probe `learn10-cats-1`, BASE `399acc0`, before the push change, checked the 1a, 1c and 1d cameras. Its 1a, 1c and 1d paths match `learn10-lines-2` within 1 m: the jumper at 3500 is at (128373, 187450) in cats-1 and (128167, 188111) now.
  - The picks come from `learn10-stage-2`, `-3`, `-8` and `-10` (runway, "Point 1 picks").

## Design

### The cast

The heavy "Bastion" is the ego in every scene: team 2, `--weapons buckler,shotgun,impaler_s,disc_launcher_m,mortar` (slots 1 shotgun, 2 impaler S, 3 disc M, 4 mortar). Its attackers are team 1 (CORE), agent 1 (and 2 in 1a). In every scene the viewer is agent 0.

```
HEAVY = --suit heavy --name Bastion --ego-team 2 --weapons buckler,shotgun,impaler_s,disc_launcher_m,mortar
```

### Scenes (`cats.sh`)

Each scene runs through `scene10_run <name> --mode ctf <args>`, with the `--do` order exactly as written.

**`s1a`** (mortar). The heavy stands on the terrace's back, at the gangway's west end, and fires the mortar east along the gangway. Two lights climb the ramp and turn west onto the gangway.
```
HEAVY --slot 4 --spawn-xy 33000,278000 --until 4500 --do look:3.75,11.25@0 --do fire@750
--agent suit=light,team=1,x=245280,y=273280,yaw=157.5,name=Runner1 --do 1:look:157.5,0@0 --do 1:move:f:20000@0 --do 1:look:180,0@3850
--agent suit=light,team=1,x=248975,y=271750,yaw=157.5,name=Runner2 --do 2:look:157.5,0@0 --do 2:move:f:20000@0 --do 2:look:180,0@4440
```

**`s1b`** (disc M). The heavy stands at the terrace's west edge, above the serpentine's top strip, with `aim_lead` on the climber.
```
HEAVY --slot 3 --spawn-xy -55000,251000 --until 9000 --do aim_lead:1@0 --do fire@5250
--agent suit=medium,team=1,x=-95000,y=245000,yaw=0,name=Climber --do 1:look:0,0@0 --do 1:move:f:20000@0
```

**`s1c`** (impaler S). The heavy stands near the terrace's front. The light, at 60 % armour, runs, jumps and jets, and fires its thumper straight down to boost up the cliff.
```
HEAVY --slot 2 --spawn-xy 25000,252000 --until 7000 --do aim_lead:1@0 --do fire@5500 --do fire@5800
--agent suit=light,team=1,x=199999,y=156107,yaw=152,weapons=speed_lance;thumper;impaler_s,slot=1,armor=60,name=Jumper
--do 1:look:152,0@0 --do 1:move:f:15000@0 --do 1:jump@500 --do 1:jet:4500@500 --do 1:thrust_z:u:800@500
--do 1:look:152,-89@780 --do 1:fire@800 --do 1:look:152,0@820 --do 1:look:175,0@5000
```

**`s1d`** (shotgun). The heavy faces south (yaw −90) with the disc M in hand. The capper (armour 40 %, shield 0) spawns 9 m over the gangway at the back wall's wedge and jets forward toward the flag. At 1400 the heavy turns to it and switches to the shotgun, then fires at 1700.
```
HEAVY --slot 3 --spawn-xy 3000,257000 --until 2500 --do look:-90,0@0 --do aim_at:1@1400 --do switch:1@1400 --do fire@1700
--agent suit=light,team=1,x=-3000,y=283000,z=192000,yaw=-86.0,weapons=speed_lance;pistol;disc_launcher_s,slot=2,armor=40,shield=0,name=Capper
--do 1:look:-86.0,0@0 --do 1:move:f:6000@0 --do 1:dash@40 --do 1:jet:1500@0
```
The developer decided the staged health (1c's 60 % armour, 1d's 40 % armour and zero shield) and that no note on screen states it (runway, "Staged health").

### Measured scene results (`learn10-lines-2`)

Scene ms throughout.
- **`s1a`:** the mortar fires at 760.
  - At 1300 the runners are still on the ramp, below the gangway (z 176–178 m).
  - At 3700 the shell bursts at (218461, 283591, 184191) on the gangway beside both runners. Each takes 1000 and dies (killer 0).
- **`s1b`:** the disc fires at 5260. At 5310 it hits the climber at (−53947, 245000) on the strip: 31 projectile plus 623 explosion, and the climber survives.
  - The push throws it south-east, off the strip's edge by about 5800. At 7000 it is at (−47316, 229276), z 173.6 m, falling. At 9000 it is at (−40293, 211738), z 129.6 m, 57 m under the terrace.
  - It takes fall damage at 10270, after the scene's end, so it does not die in the scene.
- **`s1c`:** the light's thumper fires at 810, and the light flies up the cliff toward the terrace front, reaching its apex of 202.5 m at 4660. The impaler rounds fire at 5510 and 5810.
  - The first round hits at 5850 (401). The second hits at 6070 (211) and kills the light in mid-air, about 17 m in front of the terrace edge. At 6000 the light is at (43330, 228651), at about 194 m.
- **`s1d`:** the heavy has the shotgun in hand from 1450.
  - At 1390 the capper is at (−1371, 260916), 5.8 m from the heavy, running at 14.4 m/s.
  - At 1710 all 8 pellets fire. Six hit for 32 and one for 8. The capper, 4.0 m away at (−1034, 256859), dies on that tick.
- **Margins** (the `M` lines; each variant reaches the same outcome):
  - 1b: fire 5000 and 5500;
  - 1c: first round 5250 and 5750, each followed by a second 300 ms later (kills at 5880 and 6260);
  - 1d: turn 1300 and 1500, firing 300 ms later. Armour 30 also kills, measured before the push change; the push does not touch the shotgun.

### Checks

Whole trace lines, through `scene10_expect_trace`, each one in the probe's output for exactly these commands. If one fails, the coder stops and reports it instead of re-pinning.

| scene | line |
|---|---|
| `s1a` | `event fire 0 0 mortar` |
| `s1a` | `event explosion 0 0 mortar 218461 283591 184191` |
| `s1a` | `event death 0 1` |
| `s1a` | `event death 0 2` |
| `s1b` | `event fire 0 0 disc` |
| `s1b` | `event explosion 0 0 disc -54008 245567 182806` |
| `s1b` | `event damage 0 1 623 explosion` |
| `s1b` | `agent 1 1 -40293 211738 129601 3412 -8533 -31062 1346 0 2000 3 disc_launcher_m 4 grenade 0 0 0 0 0 0 0` |
| `s1c` | `event fire 0 0 bolt` |
| `s1c` | `event fire 0 1 bolt` |
| `s1c` | `event damage 0 1 401 projectile` |
| `s1c` | `event damage 0 1 211 projectile` |
| `s1c` | `event death 0 1` |
| `s1d` | `event fire 0 0 bullet_light` |
| `s1d` | `event death 0 1` |
| `s1d` | `agent 0 2 3000 257000 186670 0 0 0 3500 500 4000 1 shotgun 5 grenade 0 0 0 0 0 0 0` |
| `s1d` | `agent 1 1 -1034 256859 186670 702 -8605 6 200 0 225 2 disc_launcher_s 3 grenade 0 0 0 0 0 0 0` |

What the lines show:
- `s1b`'s agent line: the climber at 9000, 57 m under the terrace and falling.
- `s1d`'s first agent line: the heavy holding the shotgun.
- `s1d`'s second agent line: the capper 4 m from the heavy, the tick before the blast.

### Tracks (`tools/capture/advent/10/`)

Each track starts with a comment saying what it shows, in the style of 09's. Times are recording ms.

`s1a.track.ubd`: over the heavy's right shoulder for the shot, then a cut to a telephoto down the gangway.
```
follow  @0 0 eye 1200,-3500,2200 at 0,6000,1500 fov 70
pose    @1300 eye 40000,283000,190000 at 218461,283591,185000 fov 20
```
From the pose eye (6.7 m over the gangway floor, 27 m under the ceiling):
- the burst point sits on the view axis (offset −0.3° in pitch), with a clear line of sight;
- Runner1 is in sight from 2900, Runner2 from about 3500. Before that, the gangway's edge hides them on the ramp below, so they come up into view.

`s1b.track.ubd`: a fixed eye over the drop east of the strip, looking west at the strip, the heavy on the terrace edge and the fall.
```
pose    @0 eye -20000,232000,193000 at -48000,238000,178000 fov 70
```
`learn10-lines-3`, candidate B2:
- the eye is 80.5 m over the floor below it and 23.7 m under the ceiling;
- the burst point is at (−9.7°, 12.1°) from the view axis, and the heavy at (−16.4°, 20.0°) throughout;
- the climber is in frame with a clear line at every sample from 4600 to 7400 (15 of 15). It walks in on the left at (−6.2°, 10.7°), is thrown across the centre, and falls toward the lower right, reaching (25.8°, −14.7°) at 7400.

`s1c.track.ubd`: over the heavy's right shoulder, its view yaw following the light (`aim_lead`).
```
follow  @0 0 eye 1200,-3500,2200 at 0,6000,2500 fov 70
```
The jumper is in frame with a clear line from 3500 to 5900, within 6.7° of the centre horizontally and 1.8–10.2° above it. The probe took the heavy's yaw as the bearing to the light.

`s1d.track.ubd`: a fixed eye south-west of the heavy, 1.8 m over the flag's overhang, looking north-east. Slowed to 10 % over the turn and the draw (switch at scene 1400 = recording 1390, drawn by 1440).
```
pose    @0 eye -4000,249000,188500 at 1000,259000,187500 fov 70
speed   @1350 10 ramp 40
speed   @1460 100 ramp 40
```
- The eye is 2.8 m over the floor below it.
- The heavy is in frame at (−14.6°, 0.6°) throughout.
- The capper is in frame with a clear line from 200 to 1600: from (24.5°, 12.8°) high on the right down to (8.7°, 0.1°).

### Captures

All use config dir `generated/advent/10/config`, size 1536x1080 and HUD `keys`.

| name | scene | track | from–to (recording ms) | expected raw |
|---|---|---|---|---|
| `c1a` | `s1a` | `s1a` | 0–4400 | about 4.4 s |
| `c1b` | `s1b` | `s1b` | 3800–7600 | about 3.8 s |
| `c1c` | `s1c` | `s1c` | 3500–6800 | about 3.3 s |
| `c1d` | `s1d` | `s1d` | 0–2400 | about 3.1 s (slowed) |

Each capture ends about 0.7 s after its kill, at recording 3690, 6060 and 1700 (`c1a`, `c1c`, `c1d`). `c1b` ends as the climber falls toward the frame's lower right edge. The coder records the ffprobe lengths in `SCENES.md`. For `c1d` it also records the raw times at which playback runs at 10 % (from the frame where the heavy starts to turn to the frame after the draw), which L-10-asm uses for its `slow` mark.

### `scene_lib.sh` (10)

A copy of 09's with these changes:
- the prefix `scene10_`, and `$scene10_script` in failure messages;
- `scene10_here=tools/capture/advent/10`, `scene10_out=generated/advent/10`;
- `scene10_run` passes `--map "${scene10_map:-ubd_stalactite_s}"`;
- `scene10_sweep` stays unchanged.

The header comment describes the five functions and the `scene10_map` variable, as 09's does.

### `cats.sh`

- `set -euo pipefail`, with a header comment in the style of `09/chassis.sh`;
- `source tools/capture/advent/10/scene_lib.sh`, then `scene10_setup cats`;
- the four runs, then all seventeen checks, then `echo "cats: all seventeen checks pass"`, then the captures in table order;
- with `CATS_CHECKS_ONLY=1` it stops after the checks with exit 0.

### Blast radius

- No Bazel target and no C++ or Python code changes.
- Seven new files, all in `tools/capture/advent/10/`. About 30–40 coder turns.

### Derived data

None in the tree. The checks pin today's kernel and map. A change to combat, movement, the thumper or the map stops `cats.sh` at its `expected` line.

## Acceptance criteria

- The seven files exist, and each track holds the plan's key lines.
- `scene_lib.sh` defines `scene10_setup`, `scene10_run`, `scene10_expect_trace`, `scene10_capture` and `scene10_sweep`, and honours `scene10_map` (default `ubd_stalactite_s`).
- `cats.sh` runs the four scenes with the plan's commands, checks all seventeen lines before the first capture, and makes the four captures. `CATS_CHECKS_ONLY=1 tools/capture/advent/10/cats.sh` prints `cats: all seventeen checks pass` and exits 0.
- `SCENES.md` holds, for point 1:
  - the time rule and the map frame;
  - the scenes in words, and the checks;
  - the measured results above;
  - the captures with their measured raw lengths, and `c1d`'s measured 10 % stretch in raw ms;
  - the stills below, with what each shows and its frame number.
- Stills, extracted with `ffmpeg -ss` from the coder's captures. In `c1a`–`c1c` (no speed keys), raw ms = recording ms − from:
  - `c1a` raw 800: the heavy's shoulder and the raised mortar in the lower part of the frame, the gangway ahead, the shell leaving;
  - `c1a` raw 3290: the telephoto down the gangway, Runner1 on the gangway near its far end;
  - `c1a` raw 3690: the burst at the far end of the gangway at the runners;
  - `c1b` raw 1500: the disc's burst at the climber on the strip, the heavy on the terrace edge above it;
  - `c1b` raw 3200: the climber in the air over the drop, off the strip;
  - `c1c` raw 2340: the light in the air ahead of and above the heavy, at the first hit;
  - `c1c` raw 2560: the second hit, the light in mid-air in front of the terrace edge.

  In `c1d` (slowed), the coder finds the frames by stepping through the capture (the still-time rule runs short on slowed captures, ISSUE 26-12-08-03):
  - the heavy turned toward the capper with the shotgun half drawn;
  - the blast at the capper, 4 m in front of the heavy.

  In every still the action named is in frame and not hidden by the key caps.
- **Framing fallback** (no question needed; one change per failed criterion, each recorded in `SCENES.md`; no other number changes):
  - When Runner1 is not visible at `c1a` raw 3290, set the pose's `fov 20` to `fov 30`.
  - When the light is above the frame at `c1c` raw 2340, set `s1c`'s look point to `at 0,6000,4500`.
  - When the heavy hides the capper at either `c1d` still, move `s1d`'s eye 2 m west, to `eye -6000,249000,188500`.
- No file outside `tools/capture/advent/10/` changes. `tools/run_tests.sh` and the three merge-gate scripts exit 0.

## Test contract

None: there is no public function and no target. The scene checks are the regression net, and the stills are the review material.

## Playtest steps

P-REP-94 (video 10, point 1 footage):
1. With a display, run `tools/capture/advent/10/cats.sh` from the repo root. It ends without an error line.
2. Open `generated/advent/10/c1a.mp4` … `c1d.mp4` in turn, at normal speed.
   - Correct:
     - `c1a`: the mortar shell lands at the far end of the gangway as two lights come up the ramp, and both die in its burst.
     - `c1b`: the disc bursts at the medium on the serpentine and throws it off the edge and down the drop.
     - `c1c`: a light flies up from below the terrace and dies in the air at the second impaler round.
     - `c1d`: the heavy turns, and you can follow the shotgun coming out of the holster into its hands in slow motion. Then one blast kills the light in front of it.
   - Wrong: a kill happens out of frame; a suit pops into or out of view; the draw shows no hand or weapon movement.

No existing step is superseded.

## Sequencing

1. `scene_lib.sh`.
2. The four tracks.
3. `cats.sh` with the four runs and seventeen checks. Run it with `CATS_CHECKS_ONLY=1`: the checks pass.
4. The `cats.sh` captures. Run it, view the stills, and apply a fallback if one is needed.
5. `SCENES.md`.

The tree stays green after every step, since there is no target. L-10-lines and L-10-orbits source `scene_lib.sh` and start after this plan merges.

## Out of scope / follow-ups

- The `slow` mark and 1d's speed-label timing in `10/lesson.json` (L-10-asm).
- 1b's thin margin (one heavy spot, fire 5000–5500) is accepted. A map change near the strip shows up at the check.

## Open questions

None.

## Ready checklist (planner)

- [x] No public function; the `scene_lib.sh` functions are documented as in 09.
- [x] Every number has a source (probes `learn10-lines-2` and `learn10-lines-3` on `main` with the blast push, `learn10-cats-1` for the 1a/1c/1d cameras, `learn10-stage-*`), and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim is cited from code or probe output read for this plan.
- [x] The manoeuvre and camera premises carry probe results with passed sanity lines.
- [x] The playtest steps hold only what a human must see, in absolute terms; P-REP-94 is free (P-REP-93 is taken by `PLAN-local-play-recording.md`).
- [x] Scene, track and capture times are multiples of 10 ms, and speed percents are multiples of 5; no "with tests" in coder steps.
- [x] No dependency edge and no target.
- [x] Blast radius filled in; the plan fits the size limit.
- [x] Simulation invariants: not touched.
- [x] The acceptance criteria cover every "In" scope line.
- [x] Open questions empty.
