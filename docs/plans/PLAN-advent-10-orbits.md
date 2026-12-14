# PLAN-advent-10-orbits: video 10 points 4 and 5 (unique weapons, slots per suit), the orbit footage

Status: ready
Pair: low
Backlog source: `docs/backlog/advent-learning-weapon-slots.md`. The draft:
- "unique weapons: short 3 quarter (from left behind to right behind around the front) orbits about different models (core/deep/merc) taking out each of the weapons and fireing them once";
- "slots per suite: short 3 quarter orbits again, this time around the back, of a merc light, core medium, deep heavy just showing the mounted weapons".

It is refined in `docs/plans/PLAN-RUNWAY-advent.md`, "Video 10: weapons": rows 4a–5c, "Rules fixed for the scene plans" (Orbits, Factions), "Points 2–5 picks" (orbit centres) and piece L-10-orbits.

Concept sources:
- `guidance/unbound - weapons - public summary.csv`, "unique weapons": "armor specific weapons that can have special effects"; heavy "(large)": "mortar" and "boom blaster"; "arm slot weapons" / "railgun".
- `guidance/unbound - loadout.csv`: "general" ("Slots in comon: melee, sidearm and small weapon slots"), "light" ("comes with no additional slot"), "medium" ("comes with an additional medium slot"), "heavy" ("comes with a medium and a large slot").

No deviation or under-playtest file touches these rows.

Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

Six orbit captures on the north terrace of `ubd_stalactite_s`. The suits stand facing south over the drop.
- **4a:** a DEEP light draws the railgun from its arm and fires once.
- **4b:** a MERC medium draws the revolver and fires, then a CORE medium beside it draws the shotgun and fires.
- **4c:** a DEEP heavy fires the mortar, then a second DEEP heavy beside it fires the boom blaster. A heavy has one large slot, so it cannot carry both.
- **5a, 5b, 5c:** a MERC light, a CORE medium and a DEEP heavy, each standing with the sword in hand, so their mounted weapons show.

Point 4's orbits turn 270° from behind-left, round the front, to behind-right. Point 5's turn 270° round the back.

## Scope

- In:
  - `tools/capture/advent/10/orbits.sh`: six scenes, their checks, six captures;
  - four tracks: `s4a.track.ubd`, `s4bc.track.ubd`, `s5a.track.ubd`, `s5.track.ubd`;
  - `tools/capture/advent/10/SCENES.md`: point 4 and point 5 sections, appended.
- Out:
  - `10/lesson.json` and its texts (L-10-asm);
  - points 1–3;
  - any game, map, HUD or tool change.
- **Waits for:** L-10-cats merged (`scene_lib.sh`). It touches no file of L-10-lines except the appended `SCENES.md` sections.

## Current state

- **`scene_lib.sh` (10)** comes from L-10-cats: `scene10_setup`, `scene10_run` (`scene_replay` on `ubd_stalactite_s`, viewer 0), `scene10_expect_trace` and `scene10_capture`.
  - Time rule: trace times are scene ms; capture and track times are recording ms = scene ms − 10.
  - In `ctf` the first trace tick is scene 10.
- **Orbit key** (`src/unbound/shell/camera_track.hpp`, `parseCameraTrack` and the shot rule): `orbit @<ms> [<blend>] <id> radius <mm> height <mm> rate <deg/s> [phase <deg>] [fov <deg>]`.
  - θ = phase + rate · (t − key time) in degrees, in the world frame (0° = +x, 90° = +y).
  - eye = centre + (radius cos θ, radius sin θ, height), where centre is the agent's position plus half its suit's capsule height. The target is the centre.
- **Teams** (`unbound/game/game_mode.hpp`): team 0 is MERC. `scene_replay` accepts a team-0 agent in `ctf`, since it checks only team > `team_count`. `learn10-orbits-1` ran a team-0 `--agent` beside a team-1 ego for the whole scene.
  - A team-0 *ego* leaves the trace after 110 ms, in both ctf and roam (`learn10-orbits-1`, `-2`). So the 5a MERC is `--agent` 1, with the ego parked 120 m away on the gangway.
- **Weapons and slots** (`unbound/game/loadout.hpp` `defaultLoadout`, `capacityHolds`; `unbound/common/weapon/weapons.hpp`):
  - mortar and boom blaster are large;
  - revolver and shotgun are side arms;
  - the railgun fits the arm slot only, with `--arm-item weapon` and the sixth `--weapons` token.

  Point 5 uses each suit's default loadout:
  - light: sword, pistol, disc S;
  - medium: + chaingun S, disc M;
  - heavy: shotgun, chaingun S, disc M, mortar.
- **Orbit centre** (runway, "Points 2–5 picks"): (−82000, 256000), floor 186670. The floor is flat within 7 m, with at least 32.5 m of headroom.
- **Measurements:** probe `learn10-orbits-1`, BASE `656f5df` (`probes/learn10-orbits-1/output.txt`), and `learn10-orbits-2` (same BASE) for 5a. Both ran exactly the commands below under `scene_replay --viewer 0`.
  - S1 of orbits-1 passed.
  - S2 of orbits-2 expected `last_t=10` for the team-0 ego and got 110. The 10 was the planner's misreading of orbits-1, which sampled only t = 0, 10 and the end. The behaviour (the ego leaves the trace) reproduced, and no plan number depends on that time.

## Design

### Scenes (`orbits.sh`)

Each scene runs through `scene10_run <name> --mode ctf <args>`, with the `--do` order exactly as written. Every suit stands at its spawn looking yaw −90 (south), pitch 10.

**`s4a`** (railgun):
```
--suit light --ego-team 2 --name Rail --weapons sword,pistol,disc_launcher_s,none,none,railgun --slot 0
--spawn-xy -82000,256000 --arm-item weapon --do look:-90,10@0 --do switch:5@800 --do fire@1800 --until 3700
```

**`s4b`** (revolver, then shotgun). The MERC medium stands 1.6 m west of the CORE medium.
```
--suit medium --ego-team 1 --name Core --weapons sword,shotgun,disc_launcher_s --slot 0 --spawn-xy -82000,256000
--do look:-90,10@0
--agent suit=medium,team=0,x=-83600,y=256000,yaw=-90,weapons=sword;revolver;disc_launcher_s,slot=0,name=Merc
--do 1:look:-90,10@0 --do 1:switch:1@500 --do 1:fire@1300 --do switch:1@2000 --do fire@2800 --until 4600
```

**`s4c`** (mortar, then boom blaster):
```
--suit heavy --ego-team 2 --name Mortar --weapons sword,shotgun,chaingun_s,disc_launcher_m,mortar --slot 0
--spawn-xy -82000,256000 --do look:-90,10@0
--agent suit=heavy,team=2,x=-83600,y=256000,yaw=-90,weapons=sword;shotgun;chaingun_s;disc_launcher_m;boom_blaster,slot=0,name=Boom
--do 1:look:-90,10@0 --do switch:4@500 --do fire@1300 --do 1:switch:4@2000 --do 1:fire@2800 --until 4600
```

**`s5a`** (MERC light, agent 1):
```
--suit light --ego-team 1 --name Core --spawn-xy 40000,285000 --do look:180,0@0
--agent suit=light,team=0,x=-82000,y=256000,yaw=-90,weapons=sword;pistol;disc_launcher_s,slot=0,name=Merc
--do 1:look:-90,10@0 --until 3100
```

**`s5b`** (CORE medium) and **`s5c`** (DEEP heavy):
```
s5b: --suit medium --ego-team 1 --name Core --weapons sword,pistol,chaingun_s,disc_launcher_m --slot 0 --spawn-xy -82000,256000 --do look:-90,10@0 --until 3100
s5c: --suit heavy --ego-team 2 --name Deep --weapons sword,shotgun,chaingun_s,disc_launcher_m,mortar --slot 0 --spawn-xy -82000,256000 --do look:-90,10@0 --until 3100
```

### Measured results

Scene ms. Agent 0 is the ego.
- **`s4a`:** the light switches to the arm at 800. The railgun fires a slug at 1810, and the light ends with the railgun in hand and 2 slugs left.
- **`s4b`:** the MERC's revolver fires at 1310 (`bullet_heavy`); the CORE's shotgun fires 8 pellets at 2810. Neither suit moves, and nobody is hurt.
- **`s4c`:** the mortar fires at 1310; it flies out over the drop and bursts 114 m south at 2810, out of the shot. The boom blaster fires 7 `shockwave` rounds at 2810.
  - The boom blaster's recoil moves its heavy 0.6 m north; it ends at (−83578, 256603). Nobody is hurt.
- **`s5a`–`s5c`:** each suit stands still with the sword in hand for the whole scene.
- **Orbit clearance:** every sample, every 250 ms along every orbit below, has the eye at least 1.9 m over the floor and 30.6 m under the ceiling. Every sample has a clear line to the orbited suit and, in 4b/4c, to its partner.

### Checks

Whole trace lines (`scene10_expect_trace`), each one in the probes' output for exactly these commands. If one fails, the coder stops and reports it instead of re-pinning.

| scene | line |
|---|---|
| `s4a` | `event fire 0 0 rail_slug` |
| `s4a` | `agent 0 2 -82000 256000 186670 0 0 0 500 500 1000 5 railgun 2 weapon 0 0 0 0 0 0 0` |
| `s4b` | `event fire 1 4294967296 bullet_heavy` |
| `s4b` | `event fire 0 0 bullet_light` |
| `s4b` | `agent 0 1 -82000 256000 186670 0 0 0 1500 500 2000 1 shotgun 4 grenade 0 0 0 0 0 0 0` |
| `s4b` | `agent 1 0 -83600 256000 186670 0 0 0 1500 500 2000 1 revolver 4 grenade 0 0 0 0 0 0 0` |
| `s4c` | `event fire 0 0 mortar` |
| `s4c` | `event fire 1 4294967296 shockwave` |
| `s4c` | `agent 0 2 -82000 256000 186670 0 0 0 3500 500 4000 4 mortar 5 grenade 0 0 0 0 0 0 0` |
| `s4c` | `agent 1 2 -83578 256603 186670 0 0 45 3500 500 4000 4 boom_blaster 5 grenade 0 0 0 0 0 0 0` |
| `s5a` | `agent 1 0 -82000 256000 186670 0 0 0 500 500 1000 0 sword 3 grenade 0 0 0 0 0 0 0` |
| `s5b` | `agent 0 1 -82000 256000 186670 0 0 0 1500 500 2000 0 sword 4 grenade 0 0 0 0 0 0 0` |
| `s5c` | `agent 0 2 -82000 256000 186670 0 0 0 3500 500 4000 0 sword 5 grenade 0 0 0 0 0 0 0` |

Thirteen lines. The agent lines show:
- each suit with the drawn weapon in hand, at its spawn (4a, 4b, 4c);
- the boom heavy after its recoil;
- each point-5 suit at its spawn with the sword in hand.

### Tracks (`tools/capture/advent/10/`)

Each track starts with a comment saying what it shows, in the style of 09's. Times are recording ms.

With the suits facing south (yaw −90):
- behind-left is θ = 45°;
- the front is θ = −90°;
- behind-right is θ = −225°;
- the back is θ = 90°.

```
s4a.track.ubd:   orbit   @0 0 radius 4500 height 1000 rate -75 phase 45 fov 70
s4bc.track.ubd:  orbit   @0 0 radius 5500 height 1200 rate -60 phase 45 fov 70
s5a.track.ubd:   orbit   @0 1 radius 4500 height 1200 rate 90 phase -45 fov 70
s5.track.ubd:    orbit   @0 0 radius 4500 height 1200 rate 90 phase -45 fov 70
```
- **4a:** 270° in 3600 ms. The camera passes the front (θ −90°) at recording 1800, when the slug fires (recording 1800).
- **4b and 4c:** 270° in 4500 ms, round the east suit (agent 0); the partner stands 1.6 m west. The first shot (recording 1300) comes at θ −33° (front-left), the second (2800) at θ −123° (front-right).
- **5a–5c:** 270° in 3000 ms, from front-left (θ −45°) round the back (θ 90° at recording 1500) to front-right (θ 225°).

### Captures

All use config dir `generated/advent/10/config` and size 1536x1080:

| name | scene | track | recording ms | HUD |
|---|---|---|---|---|
| `c4a` | `s4a` | `s4a` | 0–3600 | `keys` |
| `c4b` | `s4b` | `s4bc` | 0–4500 | `no` |
| `c4c` | `s4c` | `s4bc` | 0–4500 | `no` |
| `c5a` | `s5a` | `s5a` | 0–3000 | `no` |
| `c5b` | `s5b` | `s5` | 0–3000 | `no` |
| `c5c` | `s5c` | `s5` | 0–3000 | `no` |

The keys HUD shows the viewer's (agent 0's) keys. Only in 4a is the viewer the one suit that acts. In 4b and 4c the keys would show only one of the two shooters, and in point 5 no key is pressed, so those use `no`.

The coder records each capture's ffprobe length in `SCENES.md`.

### `orbits.sh`

- `set -euo pipefail`; a header comment in the style of `09/deploy.sh`;
- `source tools/capture/advent/10/scene_lib.sh`, then `scene10_setup orbits`;
- the six runs, then the 13 checks, then `echo "orbits: all thirteen checks pass"`, then the captures in table order;
- with `ORBITS_CHECKS_ONLY=1` it stops after the checks with exit 0.

### Blast radius

- No Bazel target and no C++ or Python code changes.
- Five new files and one appended file, all in `tools/capture/advent/10/`. About 25–35 coder turns.

### Derived data

None in the tree. The checks pin today's kernel and map.

## Acceptance criteria

- `orbits.sh` and the four tracks exist; the tracks hold the plan's key lines.
- `orbits.sh` runs the six scenes with the plan's commands, checks all 13 lines before the first capture, and makes the six captures at the plan's settings.
- `ORBITS_CHECKS_ONLY=1 tools/capture/advent/10/orbits.sh` prints `orbits: all thirteen checks pass` and exits 0.
- `SCENES.md` gains point 4 and point 5 sections with:
  - the scenes in words;
  - the checks;
  - the measured results above, including the boom blaster's recoil and the mortar bursting out of shot;
  - the captures with their measured raw lengths;
  - the stills below.
- Stills from the coder's captures (raw ms = recording ms, no speed keys):
  - `c4a` raw 900: the light from its left front, the railgun coming out on its arm;
  - `c4a` raw 1800: the light from the front at the shot, the slug's trail leaving;
  - `c4b` raw 1300: the MERC's revolver shot, both suits in frame;
  - `c4b` raw 2800: the CORE's shotgun blast;
  - `c4c` raw 1300: the mortar leaving the first heavy;
  - `c4c` raw 2800: the boom blaster's shockwave;
  - `c5a`, `c5b`, `c5c` raw 1500: the suit from behind, its mounted weapons on its back and hips.

  In each still the orbited suit is whole in frame. In 4b and 4c the partner is in frame too.
- **Framing fallback** (no question needed; recorded in `SCENES.md`; no other number changes):
  - when a suit is cut by the frame edge in a still, raise that track's radius by 1000;
  - when the mounted weapons are hidden by the camera height in a point-5 still, set that track's height to 2000.
- No file outside `tools/capture/advent/10/` changes. `tools/run_tests.sh` and the three merge-gate scripts exit 0.

## Test contract

None: there is no public function and no target. The scene checks are the regression net; the stills are the review material.

## Playtest steps

P-REP-96 (video 10, points 4 and 5 footage):
1. With a display, run `tools/capture/advent/10/orbits.sh` from the repo root. It ends without an error line.
2. Open `generated/advent/10/c4a.mp4`, `c4b.mp4` and `c4c.mp4`.
   - Correct: the camera circles from behind-left round the front to behind-right. Then:
     - in `c4a` the railgun comes out on the arm and fires once;
     - in `c4b` the left suit fires the revolver, then the right suit the shotgun;
     - in `c4c` one heavy fires the mortar, then the other the boom blaster.
   - Wrong: a weapon that does not show in the hand before it fires; the camera passing through a suit.
3. Open `c5a.mp4`, `c5b.mp4` and `c5c.mp4`.
   - Correct: the camera circles round the back. The light carries two guns, the medium three and the heavy four, with the large mortar plainly the biggest.
   - Wrong: weapons missing from the back, or floating off the body.

No existing step is superseded.

## Sequencing

1. The four tracks.
2. `orbits.sh` with the six runs and 13 checks. Run it with `ORBITS_CHECKS_ONLY=1`: the checks pass.
3. The captures. Run it, view the stills, and apply a fallback if needed.
4. The `SCENES.md` sections.

The tree stays green after every step (no target).

## Out of scope / follow-ups

- The team-0 ego leaving the trace after 110 ms is a `scene_replay` quirk. If the developer wants it fixed, it is an issue of its own, not this plan's.
- 4c's mortar bursts out of the shot. The draft asks only that it be fired, and the burst would need a second camera.

## Open questions

None.

## Ready checklist (planner)

- [x] No public function; commands written out.
- [x] Every number has a source (probes `learn10-orbits-1`, `-2`), recomputed for every criterion: the θ at each shot time from phase + rate · t.
- [x] Every "Current state" claim is cited from code or probe output.
- [x] Orbit clearance is probed; the sanity deviation in orbits-2 is explained, and no number rests on it.
- [x] The playtest steps are absolute; P-REP-96 is free.
- [x] All times are multiples of 10 ms; no "with tests" in coder steps.
- [x] No dependency edge and no target; blast radius filled in; the plan fits the size limit.
- [x] Simulation invariants: not touched.
- [x] The acceptance criteria cover every "In" scope line.
- [x] Open questions empty.
