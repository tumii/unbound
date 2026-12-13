# PLAN-advent-08-flag: video 08 point 2 (grab and return, scenes 2a–2c), scene 3c, and the scene shield key

Status: ready
Pair: normal
Backlog source: `docs/backlog/advent-learning-arm-slot.md` (point 2 "grab & return" a–c, point 3 c "unique weapon: rail"), refined in `docs/plans/PLAN-RUNWAY-advent-learn.md` ("Video 08: arm slot", point 2 rows and the 3c row; piece L-08-flag)
Concept sources:
- `guidance/unbound - loadout.csv` row "very special: the arm slot" / "general": "... can not only toss grenades/deploy deployables but also carry the flag or return it";
- `guidance/unbound - gunplay.csv` row "the arm slot": "your armor is equipped with a multi-function arm, usually used to toss grenades".

No deviation or under-playtest file touches these rows.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

Footage for point 2 of the arm-slot lesson, plus scene 3c:
- **2a:** a medium with low health walks onto the flag that 1d threw and picks it up with the arm. Shown in first and third person, slowed at the grab.
- **2b:** a home-team light kills the medium with one disc and walks onto the dropped flag, which returns it.
- **2c:** the home team's own flag runner kills the medium with five revolver rounds and lands on the dropped flag, which it cannot return while it carries a flag. It throws the enemy flag aside, which returns its own flag, then picks the enemy flag up again.
- **3c:** a light with the railgun on its arm kills the medium with its second slug, then walks over the dropped flag without picking it up.

To give the medium low health, `scene_replay` and `scene_viewer` get a starting-shield key: `--shield <pct>` and `shield=<pct>`.

## Scope

- In:
  - the scene key `--shield <pct>` (ego) and `shield=<pct>` (`--agent`): parsed in `tools/scene_viewer/scene_script.{hpp,cpp}`, applied in `tools/scene_viewer/scene_runner.{hpp,cpp}` (`buildSceneSetup`), and re-armed at placement in `tools/scene_replay/scene_replay_run.{hpp,cpp}`;
  - `tools/capture/advent/08/flag.sh`: four scenes, their checks and seven captures;
  - six new tracks in `tools/capture/advent/08/`;
  - the point-2 and 3c sections of `tools/capture/advent/08/SCENES.md`, with the two pointer anchors for L-08-asm.
- Out:
  - points 3a and 3b (L-08-weapon), point 4, the design notes and the coda (L-08-grapple);
  - `lesson.json`, marks, pointers and info text (L-08-asm);
  - the probe-only grapple trace line, which L-08-grapple brings in;
  - any game, map or simulation change.

## Current state

- **Map, frame, time rule, helpers:**
  - World (x, y) = manifest (−x, −y). The team-1 stand is at (−168800, −163656), z 119486.
  - `tools/capture/advent/08/SCENES.md` "Time rule": `--do` times are scene ms. In `ctf` the first trace `tick` line reads 3020000000. Captures and track keys take recording ms = scene ms − 10.
  - `tools/capture/advent/08/scene_lib.sh` defines `scene08_setup`, `scene08_run` (`--map ${scene08_map:-dangerous_crossing_t1} --viewer 0`), `scene08_expect_trace` (`grep -qxF`) and `scene08_capture`.
  - `throw.sh` is the model: checks before captures, and `THROW_CHECKS_ONLY=1`.
- **Starting vitals in a scene:**
  - `SceneAgentSpec` has `armor_pct` (1..100) and `energy_pct` (0..100) (`scene_script.hpp`, around line 323). `buildSceneSetup` scales the spawned value right after `makeSpawnState` (`scene_runner.cpp`, around line 237).
  - Nothing sets the shield. A spawned agent has full shield and `vitals.last_damage == nullopt`.
- **Why `armor=` alone does not make low health:** `stepShield` (`src/unbound/physics/vitals_step.hpp`) holds a never-damaged agent's regen gate open from tick 0. A shield lowered without a damage time therefore refills within about 3.5 s.
  - With a recorded `last_damage`, regen starts `k_shield_regen_delay` after it (`unbound/game/shield.hpp`, 3 s) and ramps up.
  - `vitals.last_damage` is `std::optional<TickPoint>`. The hurt ring (`render/hurt_ring.hpp`) reads it and fades within `k_hurt_ring_duration_ns`.
- **`runSceneReplay`** (`tools/scene_replay/scene_replay_run.hpp`, around line 80):
  - it builds the setup, pre-rolls the host until live (about 3 s of host ticks), then calls `placeAgent` for every body of `setup.world.agents`, and then records;
  - a `last_damage` set in `buildSceneSetup` (setup tick 0) is therefore more than `k_shield_regen_delay` old at placement.
- **First-person HUD of another agent:** a track's `pov @<ms> <id>` puts the spectator camera in agent `id`'s first person (`shell.hpp` step 5, `trackPovAgent`). A first-person follow draws the player layout for the followed agent (`frame_assembly.hpp`, `follow_hud_active`), so `pov @0 2` with the `keys` HUD shows agent 2's weapons element.
- **Measurements:** probes `learn08-flag-1` and `learn08-flag-2`, BASE `dbeb6e7` (`probes/learn08-flag-{1,2}/output.txt`).
  - They ran the exact `scene_replay --mode ctf --viewer 0` commands below, with the probe-only shield key applied at placement. That is the rule this plan puts in the tree.
  - Sanity rows passed: the stand z 119486; round 17's two-disc kill at 6430 with the return at 9920; round 27's 2c kill at 6660 with the regrab at 9680; round 26's 3c kill at 7060.

## Design

### The shield key

The parse follows `--armor` and `armor=` token for token.
- `--shield <pct>`: an integer in 0..100, else `"invalid --shield '<v>'"`. The last occurrence wins. It is copied into `agents[0].shield_pct`.
- `--agent ...,shield=<pct>,...`: 0..100, else `"--agent: invalid shield '<v>'"`.

Application:
- `buildSceneSetup`, right after the armor and energy scaling, for an agent with `shield_pct`:
  - `live.vitals.shield = llround(full × shield_pct / 100)`, where `full` is its spawned shield;
  - `live.vitals.last_damage = world.tick` (the setup's tick 0).
  - In `scene_viewer` the regen gate therefore stays closed for the scene's first `k_shield_regen_delay`.
- `runSceneReplay`, at placement: each placed body whose spec has `shield_pct` gets `live.vitals.last_damage = host.state().tick` before `placeAgent`, so the gate closes from the recording's start. The shield value comes from the setup unchanged.
- Side effect: the hurt ring of such an agent shows as on a hit at that tick. Every capture below starts more than 4 s later.
- Without `shield_pct` nothing changes, byte for byte.

### Public API sketch

`tools/scene_viewer/scene_script.hpp`, in `SceneAgentSpec` after `energy_pct`:

```cpp
    /// `shield=<pct>` (and `--shield` for agents[0]): 0..100, the agent's starting shield as a
    ///   percent of its spawned shield, else `"--agent: invalid shield '<v>'"` / `"invalid
    ///   --shield '<v>'"` (the last `--shield` wins). nullopt: full shield, no damage time.
    ///   buildSceneSetup applies it with the regen gate closed as after a hit at the setup's tick;
    ///   runSceneReplay closes it again at placement.
    std::optional<int> shield_pct;
```

`parseSceneArgs`'s `\detail` list gains, next to `--armor`/`--energy`: "the ego's `--shield <pct>` (an integer in 0..100, else `"invalid --shield '<v>'"`), copied into `agents[0].shield_pct`". The `--agent` key list gains `shield=`.

`tools/scene_viewer/scene_runner.hpp`, `buildSceneSetup` `\detail`, the sentence on `armor_pct`/`energy_pct` becomes:

> Right after its spawn state is made (before the surface clamp), an agent with `armor_pct` gets `live.vitals.armor = llround(full × armor_pct / 100)`, with `energy_pct` `live.vitals.energy = llround(full × energy_pct / 100)`, and with `shield_pct` `live.vitals.shield = llround(full × shield_pct / 100)` and `live.vitals.last_damage = world.tick`, `full` being its spawned value; without them the three stay full and `last_damage` stays nullopt.

`tools/scene_replay/scene_replay_run.hpp`, `runSceneReplay` `\detail`:
- the bullet "`placeAgent` of every scene body" becomes "`placeAgent` of every scene body; a body whose spec has `shield_pct` is placed with `live.vitals.last_damage` = the host's tick at placement";
- the file bullet "The first recorded world shows each agent's staged armor exactly, ..." gains: "and each agent with `shield_pct` its staged shield exactly; that shield holds while no damage reaches the agent for the recording's first `k_shield_regen_delay` − 10 ms".

### Measured scene results

The medium is agent 0: a team-2 medium on its default loadout (`disc_launcher_m` in hand), at (−195620, −128470), `look:21.74,0@0`, `move:f:2500@4300`. Agent 1, "thr", is 1d's flag thrower; it throws the team-1 flag at 860, and the flag rests on the slope at (−188190, −125507, 106810).

| scene | medium | chaser (agent 2) | result |
|---|---|---|---|
| `s2a` | `--armor 20 --shield 0`: armour 300, shield 0 | none | grabs at 5250 at 1.47 m reach; shield 0 until regen starts (72 at 6000) |
| `s2b` | same | "def", `loadout=1,team=1,slot=2` at (−190967, −145313): `aim_lead:0@5250`, one disc `fire@5450`, `look:85.77,0@5800`, `move:f:3000@5800` | disc kills at 5600 (27 projectile + 292 explosion); flag rests at (−187109, −123944, 107131) from 5620; returned at 8430 |
| `s2c` | same | "run", team-1 light carrying the team-2 flag, from (−185412, −105700): five revolver rounds from 5450, 300 ms apart; step, throw, regrab | four hits of 64 and one of 49 kill at 6660; flag rests at (−178581, −122199, 107606); the step settles 0.43 m from it, and it stays `dropped`; thrown flag leaves at 8220, and the team-1 flag goes `home` on the same tick; regrab at 9680 |
| `s3c` | `--armor 30 --shield 0`: armour 450 | "rail", team-1 light, railgun on the arm, at (−190967, −145313): slugs `fire@5450`, `fire@7050`; walk `look:58.29,0@7260`, `move:f:5000@7260` | slug 1 279 (armour 176), slug 2 kills at 7060; flag rests at (−176333, −121631, 107982) from 7080; the light passes within 0.06 m at 11150, and the flag stays `dropped` |

Margins (runway rounds 26, 27 and `learn08-flag-2`):
- **2c:** armour 15 dies on the 4th round, and 20 on the 5th: one round of the magazine is left.
- **2c step:** a yaw offset of +12° also lands on the flag.
- **3c:** armour 20 and 30 die on slug 2; 10 and below on slug 1; 40 and above survive.
- **2b return:** of 27 walks (yaw offset −30..+30° × 2–4 s), only +6° at 3 and 4 s returns. The defender's look is literal (85.77) and must not be re-derived.

### Scenes (`flag.sh`)

Common prefix, `MED`:

```sh
med=(--mode ctf --suit medium --ego-team 2 --spawn-xy -195620,-128470
    --do look:21.74,0@0 --do move:f:2500@4300
    --agent suit=light,team=2,x=-174488,y=-159866,z=140486,flag=1,name=thr
    --do 1:look:110.84,20@0 --do 1:throw_hold:150@300)
```

```sh
scene08_run s2a "${med[@]}" --armor 20 --shield 0 --until 8000

scene08_run s2b "${med[@]}" --armor 20 --shield 0 --until 9500 \
    --agent loadout=1,team=1,slot=2,x=-190967,y=-145313,name=def \
    --do 2:aim_lead:0@5250 --do 2:fire@5450 --do 2:look:85.77,0@5800 --do 2:move:f:3000@5800

scene08_run s2c "${med[@]}" --armor 20 --shield 0 --until 10500 \
    --agent suit=light,team=1,x=-185412,y=-105700,yaw=-97.98,weapons=speed_lance\;revolver\;disc_launcher_s\;none\;none\;none,slot=1,arm=grenade,flag=2,name=run \
    --do 2:look:-97.98,0@0 --do 2:move:f:3110@3750 --do 2:aim_lead:0@5250 \
    --do 2:fire@5450 --do 2:fire@5750 --do 2:fire@6050 --do 2:fire@6350 --do 2:fire@6650 \
    --do 2:look:58.99,0@6860 --do 2:move:f:500@6860 \
    --do 2:look:-31.01,-30@7660 --do 2:throw_hold:150@7660 \
    --do 2:look:-33.14,0@9320 --do 2:move:f:4000@9320

scene08_run s3c "${med[@]}" --armor 30 --shield 0 --until 12000 \
    --agent suit=light,team=1,x=-190967,y=-145313,yaw=82.02,weapons=speed_lance\;pistol\;disc_launcher_s\;none\;none\;railgun,arm=weapon,slot=5,name=rail \
    --do 2:look:82.02,0@0 --do 2:aim_lead:0@5250 --do 2:fire@5450 --do 2:fire@7050 \
    --do 2:look:58.29,0@7260 --do 2:move:f:5000@7260
```

Changes from the probe commands:
- The `--until` values are shorter: 8000, 9500, 10500 and 12000, against the probes' 8000, 14000, 12000 and 12500. The world before `--until` does not depend on it.
- `--shield 0` and `--armor` move into the same group.

Option order does not matter to the parse: the shield key's position in the argv has no effect, because agent options bind by agent index.

### Checks (exact trace lines, `scene08_expect_trace`)

| scene | line |
|---|---|
| `s2a` | `agent 0 2 -195620 -128470 110455 38 -31 -46 300 0 2000 3 disc_launcher_m 4 grenade 0 0 0 0 0 0 0` |
| `s2a` | `event flag grabbed 0 1 2` |
| `s2b` | `event damage 2 0 292 explosion` |
| `s2b` | `event death 2 0` |
| `s2b` | `flag 0 1 dropped 0 -187109 -123944 107131` |
| `s2b` | `event flag returned 2 1 1` |
| `s2c` | `agent 0 2 -179877 -122395 107420 8104 1121 1138 49 0 2000 3 disc_launcher_m 1 flag 0 0 0 0 0 0 0` |
| `s2c` | `event damage 2 0 49 projectile` |
| `s2c` | `flag 0 1 dropped 0 -178581 -122199 107606` |
| `s2c` | `event flag thrown 2 2 1` |
| `s2c` | `flag 1 2 dropped 0 -175283 -124536 106775` |
| `s2c` | `event flag grabbed 2 2 1` |
| `s3c` | `agent 0 2 -187842 -124238 107361 7394 4100 -1915 176 0 2000 3 disc_launcher_m 1 flag 0 0 0 0 0 0 0` |
| `s3c` | `event damage 2 0 176 projectile` |
| `s3c` | `flag 0 1 dropped 0 -176333 -121631 107982` |

- 2a's agent line is the medium at 4000, with shield 0 after 4 s: it proves the gate closed at placement.
- The first `s2c` and `s3c` agent lines are at 6500 and 5500.
- `s2b` has no `event flag grabbed 2 ...` line, and `s3c` stays without one too. `flag.sh` also checks the negative: `! grep -q '^event flag grabbed 2 ' generated/advent/08/s3c.trace`. On failure it prints `flag: scene s3c: unexpected grab` and exits 1.
- The `s2c` runner's regrab is `event flag grabbed 2 2 1`: agent 2 takes the team-2 flag.

### Tracks (`tools/capture/advent/08/`)

Each file starts with a `#` comment line in the style of `s1b_tp.track.ubd`. Key lines:

- `s2a_pov.track.ubd`: `pov @0 0`, `speed @4940 50 ramp 200`, `speed @5440 100 ramp 200`.
- `s2a_tp.track.ubd`: `follow @0 0 eye 3500,1000,1500 at 0,1500,900 fov 70`, plus the same two speed lines. The eye is 3.5 m to the medium's right, 1 m ahead and 1.5 m up, and looks at a point 1.5 m ahead and 0.9 m up. It watches the arm reach forward to the flag from the side.
- `s2b.track.ubd`: `pose @0 eye -173000,-134600,115000 at -189000,-134600,108000 fov 70`.
  - The eye is 16 m east of the line from the defender to the drop, about 10 m over the ground; the grid reads 101–109 m around it.
  - The defender, 10.7 m south of centre, and the drop, 10.7 m north, sit 33.8° off centre (the half-angle is 35°, not the 44.9° first assumed; the review applied the 6 m fallback).
- `s2c.track.ubd`: `pose @0 eye -179500,-140000,115000 at -179500,-118000,107500 fov 70`.
  - The eye is south of the action, about 14 m over the ground (the grid reads 101 m at (−180, −140)).
  - Bearings from centre: the runner at 6500, 12° left; the thrown flag's rest, 15° right; the runner's start at (−185412, −105700), 10° left, far.
- `s3c_pov.track.ubd`: `pov @0 2`. The rail light in first person, with its weapons element.
- `s3c.track.ubd`: `pose @0 eye -205768,-119804,132000 at -183650,-133472,108000 fov 70`, `speed @7400 200 ramp 200`, `speed @10600 100 ramp 200`.
  - **fov is horizontal** (`src/unbound/render/fov.hpp`). At 1536x1080 the horizontal half-angle is 35° and the vertical one 26.2°.
  - The eye sits 26 m north-west of the midpoint M of the shooter–drop line, along its perpendicular (−0.8507, 0.5257). That is the side away from the team-1 building, so the building lies behind the shooter as background: its nearest door is 44 m from the eye, and the shooter is 29.5 m away.
  - Bearings from the view centre (bearing −31.7°):
    - the shooter (−190967, −145313): 28.2° right, about x 1356;
    - the drop (−176333, −121631): 28.2° left, about x 180.
  - The light walks from right to left across the frame, and the medium dies at the drop.
  - Ground under the eye: about 122 m on the round-1 grid (116.4 at (−200, −120), 136.0 at (−220, −120)), so the eye is about 10 m up.
  - Both sight lines stay at least 4 m above the grid: about 119 m over ground of 115 m toward the shooter, and 119 m over 112.5 m toward the drop.
  - Pitch to M: −42.7°.

Bearings and clearances come from the runway's round-1 terrain grid (20 m) and the building frame (round 9), not from a render. The stills below are the check.

### Captures (`scene08_capture`, 1536x1080, config `config`)

| name | scene | track | from–to (rec ms) | HUD | expected raw |
|---|---|---|---|---|---|
| `c2a_pov` | `s2a` | `s2a_pov` | 4000–6200 | `keys` | 2634 ms |
| `c2a_tp` | `s2a` | `s2a_tp` | 4000–6200 | `keys` | 2634 ms |
| `c2b` | `s2b` | `s2b` | 5300–8700 | `no` | 3400 ms |
| `c2c` | `s2c` | `s2c` | 5300–9900 | `no` | 4600 ms |
| `c3c_pov` | `s3c` | `s3c_pov` | 5300–7400 | `keys` | 2100 ms |
| `c3c` | `s3c` | `s3c` | 5300–11400 | `no` | 4466 ms |

The expected raw lengths count each ramp at its average speed, as `SCENES.md` does for `c1b_tp`:
- `c2a_*`: 940 + 267 + 600 + 267 + 560;
- `c3c`: 2100 + 133 + 1500 + 133 + 600.

Measured lengths go into `SCENES.md`, and a difference of up to 20 ms is fine. Key moments in raw ms:
- `c2a_*`: the grab at 1407;
- `c2b`: the kill at 290 and the return at 3120;
- `c2c`: the kill at 1350, the throw at 2910 and the regrab at 4370;
- `c3c_pov`: slug 1 at 150 and slug 2 at 1750;
- `c3c`: the kill at 1750 and the walk-over at 4206.

### Pointer anchors (for L-08-asm)

`SCENES.md` records, as pixel rectangles `x,y,w,h` in the 1536x1080 frame, two rows of the weapons element:
- **flag row:** in `c2a_pov` at raw 1800, after the grab, the weapons element's row that shows the flag;
- **rail row:** in `c3c_pov` at raw 400, the rail light's railgun row.

They are measured the way the F badge was in `throw.sh`'s review: the row's lit label box, including the anti-aliased rim.

### `flag.sh`

- `set -euo pipefail`. A header comment like `throw.sh`'s names the four scenes, the checks, the captures and `FLAG_CHECKS_ONLY=1`.
- `source tools/capture/advent/08/scene_lib.sh`, then `scene08_setup flag`.
- The four runs, then the fifteen checks and the negative check, then the captures in table order.
- With `FLAG_CHECKS_ONLY=1` it stops after the checks with exit 0.

### Blast radius

- `//tools/scene_viewer:scene_script`: 54 reverse dependencies (`bazel query 'rdeps(//..., //tools/scene_viewer:scene_script)'`).
- `//tools/scene_viewer:scene_runner`: 40.
- `//tools/scene_replay:scene_replay_run`: 8.
- All of them are under `tools/`; no `src/` target is rebuilt.
- Files:
  - six C++ files;
  - `flag.sh`, six tracks and `SCENES.md`, all in `tools/capture/advent/08/`.
- That makes 14 files, two over the size rule. Eight of them are three-line tracks or one script, so this is still one plan: the C++ part is step 1 and stands alone. About 70–90 coder turns.

### Derived data

- No kernel, snapshot, map or baked data changes; replay files are unaffected (the key only stages vitals).
- `throw.sh`'s checks still hold, because no scene there uses the key. The coder runs `THROW_CHECKS_ONLY=1 tools/capture/advent/08/throw.sh` as proof.
- `docs/status/` (the scene-tool area) gains the key: the orchestrator writes that at merge.

## Acceptance criteria

- `--shield` and `shield=` parse and apply as the API sketch says. The tester's tests in `tools/scene_viewer/scene_script_test.cc`, `scene_runner_test.cc` and `tools/scene_replay/scene_replay_run_test.cc` pass.
- `THROW_CHECKS_ONLY=1 tools/capture/advent/08/throw.sh` still exits 0.
- `FLAG_CHECKS_ONLY=1 tools/capture/advent/08/flag.sh` exits 0: all fifteen lines and the negative check hold.
- `flag.sh` without the variable makes the six captures.
- `SCENES.md` gains the sections "Point 2 and 3c":
  - the scenes in words, as in the measured table;
  - the checks;
  - the captures with their measured raw lengths and the speed spans of `c2a_*` and `c3c`;
  - the two pointer rectangles;
  - the stills below with what each shows;
  - any fallback applied.
- Stills (`ffmpeg -ss` on the coder's captures):
  - `c2a_pov` at raw 700: the flag lying ahead on the slope;
  - `c2a_pov` at raw 1800: the weapons element showing the flag row;
  - `c2a_tp` at raw 1407: the medium in profile with the arm reaching the flag, and the suit not hidden by the key caps;
  - `c2b` at raw 290: the disc burst on the medium, with the defender in frame;
  - `c2b` at raw 3000: the defender beside the flag on the ground;
  - `c2c` at raw 1350: the medium falling and the runner in frame;
  - `c2c` at raw 3200: the thrown flag in flight or on the ground beside the runner;
  - `c3c_pov` at raw 400: the railgun row in the weapons element and the medium ahead;
  - `c3c` at raw 1600: the rail light in the right part of the frame and the medium in the left part, both in the open and clear of the building;
  - `c3c` at raw 4206: the light standing over the flag on the ground.
- **Framing fallbacks** (no question needed; each one applied goes into `SCENES.md`, and no other number changes):
  - `c2a_tp` shows the arm hidden behind the body: mirror the eye to `-3500,1000,1500`.
  - `c2b`, `c2c` or `c3c` cuts a named subject at the frame edge: move the eye 6 m back along the line from the look point, keeping its z.
  - The eye is inside terrain: raise the eye z by 8000.
  - For `c3c` (new eye), the shooter or the drop is cut at an edge: move the eye 6 m further out along (−0.8507, 0.5257) to (−210872, −116650), keeping z 132000. The hill there rises toward 136 m: if that puts the eye in terrain, use z 140000.
  - `c3c_pov` shows agent 0's weapons element instead of the rail light's: keep the capture, write "rail row: not available" in place of the rectangle, and file a low issue on `pov <id>` HUD following.
- No file outside the six C++ files and `tools/capture/advent/08/` changes. `tools/run_tests.sh` and the three merge-gate scripts exit 0.

## Test contract

`parseSceneArgs` (`scene_script.hpp`):
- `--shield 0` and `--shield 100` give `agents[0].shield_pct` 0 and 100. Without `--shield` it is nullopt.
- `--shield -1`, `--shield 101` and `--shield x` give `"invalid --shield '-1'"` etc.
- Two `--shield` flags: the last wins.
- `--agent ...,shield=0` and `shield=100` are accepted. `shield=-1`, `shield=101` and `shield=x` give `"--agent: invalid shield '<v>'"`. Without the key it is nullopt.
- `--shield` sets only `agents[0]`. `shield=` on an `--agent` sets only that agent.

`buildSceneSetup` (`scene_runner.hpp`):
- For each suit (light, medium, heavy) and pct in {0, 37, 100}: the agent's shield equals `llround(spawned × pct / 100)`, where spawned is the same script's shield without the key. Its `last_damage` equals `world.tick`.
- Its armor and energy equal those of the same script without the key.
- An agent without the key keeps the spawned shield and a `last_damage` of nullopt, also when another agent has the key.

`runSceneReplay` (`scene_replay_run.hpp`), any mode, a short scene with no damage:
- With `--shield 0` (and with `shield=40` on a second agent), the first recorded world shows each staged shield exactly.
- Both shields are unchanged at the recorded world 2 s in (gate closed: placement's tick plus `k_shield_regen_delay` lies later).
- Without the key nothing changes: the existing `runSceneReplay` tests pass unmodified.
- Smoke: a ctf scene of a medium with `--armor 20 --shield 0` that stands still records shield 0 in every world of the recording's first `k_shield_regen_delay` − 10 ms, and armour equal to `llround(full × 20 / 100)` throughout.

Do not test the hurt ring, the exact regen ramp, or the scene numbers of `flag.sh`; the script's checks pin those.

## Playtest steps

P-REP-78 (video 08 point 2 and 3c footage): with a display, from the repo root, run `tools/capture/advent/08/flag.sh`. It ends without an error line; the clips are in `generated/advent/08/`.
- Correct:
  - In `c2a_pov` and `c2a_tp`, the medium walks to the flag lying on the slope, and the arm reaches out and takes it, in slow motion.
  - In `c2b`, a light's disc kills the medium, and the light walks onto the flag, which vanishes from the slope (returned).
  - In `c2c`, a light coming from the north kills the medium with its revolver and stands on the flag without returning it. It throws the flag it carries, the dropped flag vanishes at that moment, and it picks its thrown flag up again.
  - In `c3c_pov` and `c3c`, two rail shots kill the medium, and the light walks over the flag, which stays on the ground.
- Wrong: a flag returns or is grabbed by a carrier; the medium survives a shot sequence.

No existing step is superseded.

## Sequencing

1. The shield key: `scene_script.{hpp,cpp}`, `scene_runner.{hpp,cpp}`, `scene_replay_run.{hpp,cpp}` and their `\detail` text. `bazel build //tools/...`. Green on its own.
2. `flag.sh` with the four runs and the checks. `FLAG_CHECKS_ONLY=1` passes, and `THROW_CHECKS_ONLY=1 throw.sh` still passes.
3. The six tracks and the captures. View the stills, apply fallbacks, measure the two pointer rows.
4. `SCENES.md`.

The tree is green after every step. L-08-weapon (3a, 3b) and L-08-grapple can start once step 1 has merged; they do not need the scene results.

## Open questions

None.

## Ready checklist (planner)

- [x] API sketch with `\pre`-free contracts (all inputs are validated by the parse); equivalence classes in the test contract.
- [x] Every number comes from probes `learn08-flag-1`/`-2` (BASE `dbeb6e7`, sanity passed) or the runway's rounds 1, 9, 26 and 27. The raw lengths were recomputed from the speed keys.
- [x] Every "Current state" claim is cited from code read for this plan.
- [x] Manoeuvre premises (kills, return, no-grab, regrab) carry probe results. The camera framing rests on the terrain grid and is checked by stills with written fallbacks.
- [x] Playtest step absolute; P-REP-78 is the next free id.
- [x] Times are multiples of 10 ms; no "with tests" in coder steps.
- [x] No new dependency edge; blast radius counted.
- [x] Simulation invariants: not touched (tool-side staging only).
- [x] Open questions empty.
