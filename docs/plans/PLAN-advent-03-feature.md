# PLAN-advent-03-feature: advent video 3 feature "stop a capper", three scripted defences

Status: ready
Pair: normal
Backlog source: `docs/backlog/short-videos.md` ("3rd video: Feature: "Stop a capper" …"); runway `docs/plans/PLAN-RUNWAY-advent-videos.md` piece V3-feat.
Concept sources: `guidance/unbound - numbers - weapons.csv` rows `mortar,l,high-arced non-aerodynamic,…,"heavy armor only, explodes on impact after min 2[s]"` and `boom blaster,l,expanding fast shockwave,…,"heavy armor only, fades and grows with distance, exceptional knockback"`. The mortar row is overridden by `guidance/deviation-mortar-fuse.md` (the shell arms after 0.5 s and bounces 1 s before it explodes). The scenes use the game as it is; no rule changes.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

Advent video 3 opens with "stop a capper": the three route bots of video 2 run at the enemy flag again, and each time a defender stops them. Every defence is a real simulation through `scene_replay`, with its choreography fixed by probes:
- dangerous crossing: a heavy in a side niche of the flag house blasts the capper into the far wall with the boom blaster as it grabs;
- raindance: a heavy on the south-west hill drops a mortar shell on the stand exactly as the capper arrives;
- katabatic: a heavy in the side tower fires at the capper and misses. It hits a floating shock mine and cannot grab, then dies on the heavy's ground mine on its way out.

## Scope

- In:
  - `tools/capture/advent/03/feature.sh` builds `generated/advent/03/feature.mp4`, about 8 s at 1920×1080 and 60 fps. It runs the three scenes with `scene_replay`, checks each digest, captures each with its camera track, muxes and cuts.
  - `03/feature_dangerous_crossing_t2.track`, `03/feature_raindance_t1.track`, `03/feature_katabatic_ta.track`, `03/feature_edit.json`.
  - `03/FEATURE.md`: the three scenes, their agents and times, every capture line, and the probe the numbers come from.
- Out:
  - The gameplay section (`PLAN-advent-03-gameplay-lance`) and the assembly run (`assemble.py 03`, run by the orchestrator once both sections exist).
  - Any change to `scene_replay`, the routes, the maps or the sim.
  - Agent names other than the scene defaults (`bot_light`, `bot_heavy`, `bot_medium`).
  - A slow-motion replay of the katabatic mines.

## Current state

- Route bots: `routes/{dangerous_crossing_t2,raindance_t1,katabatic_ta}.json` (light, team 1, disc launcher S). Video 2's `tools/capture/advent/02/feature.sh` runs each as `scene_replay --map <m> --mode ctf --route-agent "0=routes/<m>.json" --viewer 0 --until 100000 --digest …`. Its grab times are 39780, 23740 and 71400, measured again in probes `advent03-feature-1` to `-5`.
- `scene_replay` (`tools/scene_replay/scene_replay.cpp`, args in `scene_replay_args.cpp`) takes the scene grammar of `tools/scene_viewer/scene_script.hpp`:
  - `--agent suit=…,team=…,x=…,y=…[,z=…],yaw=…,slot=…,weapons=a;b;…,grenade=<chassis>:<payload>`;
  - `--armor <pct>` for agent 0, the route bot;
  - `--do "<i>:<action>@<ms>"` with `look:<yaw>,<pitch>`, `throw`, `fire`, `fire_hold:<ms>`, `switch:<slot>`, `move:f:<ms>`, `aim_lead:<i>`.
  - Yaw 0 faces +x and 90 faces +y (`unbound/kinematics/steer.hpp`).
  - `--deployables` is refused, so mines come from an agent's throw.
- The digest (`tools/scene_viewer/scene_digest.hpp` `addDigestTick`) writes:
  - `kill t_ms=<int> killer="<name>" victim="<name>" weapon=<token> cause=<…> distance_m=<%.1f> midair=<0|1>`;
  - `flag t_ms=<int> kind=<…> agent="<name>" flag_team=<int> agent_team=<int>`.
  - Both are in the `--do` time base.
- A thrown `ground_mine:explosive` is placed 2 m in front of the thrower along its view yaw at the throw's release, 550 ms after the `throw` key. Pitch has no effect. It is armed about 5 s later (probes `-2`, `-4`).
- A thrown `mine:shock` (hover) settles 3.4 m ahead of the thrower and 1.9 m up at pitch 0, within 2 s. It stays put and armed until a target trips it (probes `-2`, `-3`). Shock costs energy-proportional damage (`payload_type.hpp` `k_shock`). Taken at full energy it removes 281 shield, and the capper does not grab while passing the flag (probe `-3`).
- Capture: `./play --config-dir C --replay R --capture DIR --capture-view third --capture-hud video --capture-track T --capture-from A --capture-to B`, then `tools/capture/mux.py DIR OUT.mp4`, then `tools/clip_edit/edit.py LIST OUT.mp4`, as in `02/feature.sh`. Track grammar: `src/unbound/shell/camera_track.hpp`.
- Time bases:
  - Capture times are recording ms of the server replay. `02/feature.sh` captures from grab − 1400 with grab taken from the digest, and its edit list cuts round the grab about 1.4 s in, so recording ms equal digest ms.
  - The scene trace (`--trace`) prints the world clock 3020 ms ahead of the digest (probes `-2` to `-5`). Only `feature.sh`'s katabatic aim step reads the trace, and it measures that offset.
- Issues near this work: 26-12-06-01 (the first capture frame misses the match strip; start each edit clip at least 100 ms into its capture, as `02/gameplay_edit.json` does) and 26-12-06-06 (a follow camera can sit inside walls; this plan's fixed eyes avoid it).
- Budget: fixed material 6900 ms (`ASSEMBLY.md`), shenanigans 5400 ms, gameplay ≈ 6.3–6.5 s (`PLAN-advent-03-gameplay-lance`). That leaves at most about 11.4 s for this section of the about-30 s video.

## Design

All files in `tools/capture/advent/03/`: one subtree, bash, track and JSON data, no C++.

### The three scenes (probe results; BASE `31ab1fc` for all five rounds)

Agent 0 is always the route bot (`bot_light`, team 1). Defenders are team 2 and use the weapons string `HW=sword;shotgun;chaingun_s;disc_launcher_m` plus slot 4 as listed.

**1. dangerous_crossing_t2** (probe `generated/probe/advent03-feature-3/`, run `dl_plus_100_39780`)
- Stand-local frame: flag at (129217, 217161, 110772) mm, axes rotated 60° (lx = 0.5·dx + 0.866·dy, ly = −0.866·dx + 0.5·dy). The capper runs through the flag house along −ly.
- Heavy: `--agent "suit=heavy,team=2,x=133467,y=224522,z=110800,yaw=-120,slot=4,weapons=$HW;boom_blaster;none"`. That puts it in the side niche at lx +8.5, ly 0, under slab i=30.
- Actions: `--do "1:aim_lead:0@0" --do "1:fire@39780"`. Capper armour: default (no `--armor`).
- Outcome:
  - the capper grabs at 39780;
  - the wave hits at about 39850 and flings it toward −lx at about 100 m/s;
  - it dies against the far wall at 39950 (93 environment damage) and drops the flag.
- Digest must contain exactly these lines (any `distance_m`):
  - `flag t_ms=39780 kind=grabbed agent="bot_light"`
  - `kill t_ms=39950 killer="bot_light" victim="bot_light" weapon=none cause=environment`
- Run `--until 42000`.

**2. raindance_t1** (probe `-3`, run `rfull_22670`)
- Heavy on the south-west hill, 50 m west and 70 m south of the flag (−103152, 293590, 52769), 13 m above it: `--agent "suit=heavy,team=2,x=-153152,y=223590,yaw=54.5,slot=4,weapons=$HW;mortar;none"`.
- Actions: `--do "1:look:54.5,-12@0" --do "1:fire@22670"`.
- At pitch −12 the shell explodes 1070 ms after the fire, 1.3 m from the flag horizontally. The pitch scan from −12 to 2 lands within 3.4 m except at −10 (20.9 m). From 4 up it lands 89 m or more past.
- Outcome: the explosion at 23740 kills the capper in its grab tick, so no grab is recorded.
- Digest must contain `kill t_ms=23740 killer="bot_heavy" victim="bot_light" weapon=mortar cause=explosion` and no `kind=grabbed` line.
- Fired 200 ms earlier the capper survives untouched; fired 200 ms later it grabs first and survives the blast.
- Run `--until 26000`.

**3. katabatic_ta** (probes `-4`, `-5`, run `arm_25`)
- Stand: flag at (184221, 209876, 32000), a 32 × 32 m platform with its top at the flag's z. The side tower is a room 6 m up between four pillars, 34–51 m to +y, reached by a 20° ramp.
- Capper armour: `--armor 25`. The shock mine takes 281 shield and the ground mine deals 274–299, so a full-armour capper survives (350 left) and grabs on a second pass at 73660. The developer allowed lowering armour where needed. At 30 % the kill has no margin; at 25 % the capper keeps 55 armour until the mine.
- Heavy (agent 1): `--agent "suit=heavy,team=2,x=179083,y=208751,yaw=248.2,slot=4,weapons=$HW;chaingun_l;none,grenade=ground_mine:explosive"`.
- Medium (agent 2): `--agent "suit=medium,team=2,x=187311,y=212061,yaw=90,grenade=mine:shock"`.
- Heavy places its mine facing away from its walk, then walks up the ramp into the tower:
  ```
  --do "1:look:248.2,0@0" --do "1:throw@1000" --do "1:look:68.2,0@1600"
  --do "1:move:f:2050@1700" --do "1:look:90,0@3750" --do "1:move:f:2810@3850" --do "1:look:-90,0@6860"
  ```
  - The mine lands at (178340, 206894, 32050), on the line the shocked capper takes off the stand.
  - The heavy ends at (185606, 247472, 38000), 6 m up in the tower room.
- Medium throws the shock mine onto the approach at 10 s and walks off the stand to +x:
  ```
  --do "2:look:90,0@0" --do "2:throw@10000" --do "2:look:0,0@10700" --do "2:move:f:6000@10800"
  ```
  The mine settles at (187460, 215469, 33875).
- Heavy fire, all misses:
  - large chaingun `--do "1:fire_hold:2400@67500"`, aimed by 25 look keys at where the capper was 500 ms earlier ("Katabatic aim" below);
  - then `--do "1:switch:3@70000"`, a look at a point 3 m above the capper's position at 70400, and `--do "1:fire@70400"`. The medium disc passes over the capper and explodes far behind at 71810.
- Outcome:
  - no damage to the capper from agents 1 or 2 before 70900;
  - the shock mine hits at 70900 (shield 500 → 219), and the capper passes the flag without grabbing;
  - the heavy's mine kills it at 71970.
- Digest must contain `kill t_ms=71970 killer="bot_heavy" victim="bot_light" weapon=mine_explosive cause=explosion` and no `kind=grabbed` line.
- Run `--until 74000`.

### Katabatic aim (the function the probe used; implement it in feature.sh)

1. Run the reference scene: route bot plus the medium alone as agent 1, with the medium actions above using `1:` instead of `2:`. Use `--until 71000 --trace "$out/katabatic_ref.trace"`, and a base run without agents to measure the offset: offset = trace ms of the base run's `event flag grabbed` minus 71400.
2. For each t in 67500, 67600, …, 69900: (cx, cy, cz) = agent 0's position in the reference trace at digest ms t − 500. That is trace tick ns / 10⁶ − offset, from the `agent 0 …` line fields 4–6.
3. Eye E = (185606, 247472, 39600). Look = (atan2(dy, dx), atan2(dz, √(dx² + dy²))) in degrees, printed with one decimal, toward (cx, cy, cz + 900). Emit `--do "1:look:<yaw>,<pitch>@<t>"`.
4. Disc: (dx, dy, dz) = agent 0 at digest 70400 in the reference trace. Emit `--do "1:look:<look toward (dx, dy, dz + 3900)>@70300"`. The probe printed `-84.6,2.7`.

### feature.sh

Same frame as `02/feature.sh`:
- header comment;
- `cd "$(git rev-parse --show-toplevel)"`;
- `bazel build //tools/scene_replay:scene_replay //src/unbound/app:main`;
- `out=generated/advent/03`;
- the config directory `$out/config` filled as in `02/feature.sh` (defaults with `self_view = high`).

Per scene, in the order dangerous crossing, raindance, katabatic:
1. `scene_replay --out "$out/<map>.ubreplay" --map <map> --mode ctf --route-agent "0=routes/<map>.json" --viewer 0 --until <U> --digest "$out/<map>.digest" <scene args>`.
2. Check the digest: each required line present (match the prefix up to `cause=…`), and no `kind=grabbed` line where the scene forbids one. On a mismatch, print `feature: <map>: expected '<line>'` to stderr and exit 1. This is the guard against a kernel change moving the choreography.
3. `./play --config-dir "$config" --replay "$out/<map>.ubreplay" --capture "$out/cap_<map>" --capture-view third --capture-hud video --capture-track tools/capture/advent/03/feature_<map>.track --capture-from <A> --capture-to <B>` after `rm -rf` of the capture directory.
4. `python3 tools/capture/mux.py "$out/cap_<map>" "$out/<map>.mp4"`.

Then `python3 tools/clip_edit/edit.py tools/capture/advent/03/feature_edit.json "$out/feature.mp4"`. Run from the main checkout, so `assemble.py` finds the section (as `shenanigans.sh`).

### Camera tracks (starting shots; frame-check and adjust)

Times are recording ms and multiples of 10. Positions are world mm. These are the planner's starting eyes, placed on the probes' geometry. The coder renders, extracts stills at the listed moments and moves an eye where a subject is out of frame or the eye is inside geometry, keeping the shot's intent. `FEATURE.md` records the final eyes.

`feature_dangerous_crossing_t2.track`, capture 39000–40500. Eye 16 m beyond the exit end of the flag house on its axis (lx 0, ly −16), 3 m up, looking along +ly at the flag. The capper comes head-on, the heavy's niche is on the right, the far wall on the left.
```
pose    @39000 eye 143077,209161,113772 at 129217,217161,111772 fov 80
speed   @39750 40 ramp 100
speed   @40050 100 ramp 100
```
Stills: 39780 (grab, heavy and capper in frame), 39850 (wave on the capper), 39950 (capper at the wall).

`feature_raindance_t1.track`, capture 22200–24600. Behind the heavy on the hill as it fires, then a fixed eye 14 m south and 6 m east of the flag, 4 m up, looking past the flag to the west the capper comes from.
```
follow  @22200 1 eye 1500,-4000,3000 at 0,20000,0 fov 70
pose    @22900 eye -97152,279590,56769 at -107152,293590,54269 fov 75
```
Stills: 22670 (fire), 23500 (capper in frame, flag in frame), 23740 (blast on the stand).

`feature_katabatic_ta.track`, capture 68800–72700. Over the heavy's shoulder in the tower while it fires and turns, then a fixed eye on the east part of the stand, 14 m east and 6 m south of the flag and 5 m up, covering the shock mine, the flag and the ground mine.
```
follow  @68800 1 eye 1200,-3500,3000 at 0,25000,-6000 fov 70
pose    @70500 eye 198221,203876,37000 at 183221,210876,33000 fov 75
```
Stills: 69500 (tracers trailing the capper), 70400 (disc fired), 70900 (shock mine trips), 71400 (capper passes the flag), 71970 (ground mine).

Lengths: 1.5 s plus the slow part (≈ 0.4 s extra) ≈ 1.9 s; 2.4 s; 3.9 s. Total ≈ 8.2 s.

### feature_edit.json

- `"output": {"width": 1920, "height": 1080, "fps": 60, "crf": 18}`.
- Three clips with `"audio": true`, files `../../../../generated/advent/03/<map>.mp4`, in the order dangerous crossing, raindance, katabatic, joined by hard cuts as in video 2.
- Each clip starts at `in_ms` ≥ 100 (ISSUE 26-12-06-01) and runs to the end of its capture unless a still shows a bad tail.

### Public API sketch

None. The plan adds a script, tracks and an edit list. There is no library function for the tester.

### Blast radius

- No Bazel target changes. `tools/capture/advent/03/` holds no BUILD file.
- Size: 6 files (`feature.sh`, three tracks, `feature_edit.json`, `FEATURE.md`), one subtree. About 60–90 coder turns, most of them renders and still checks.

### Derived data

- The choreography is tied to the working kernel (`k_kernel_identity_hash` `0xee984015f120775c`, snapshot 84; runway "Branch state"). The digest check in `feature.sh` fails loudly when it moves. A kernel change after the fork reruns the probes; that is out of scope here.
- No maps, hold tables, versions or layouts change.

## Acceptance criteria

- `tools/capture/advent/03/feature.sh` runs the three scenes with exactly the agents, `--armor` and `--do` actions of "The three scenes", in that order. The katabatic look keys come from the "Katabatic aim" procedure, not a pasted list.
- `feature.sh` exits 1 with `feature: <map>: expected '<line>'` when a required digest line is missing or a forbidden `kind=grabbed` line is present, and does not capture that scene.
- The three track files start from the shots in "Camera tracks". Every key time is a multiple of 10. Where `FEATURE.md` records a moved eye, it gives the still that showed the problem.
- `feature_edit.json` has three clips in the order dangerous crossing, raindance, katabatic, each with `in_ms` ≥ 100.
- `generated/advent/03/feature.mp4` exists after a run and is between 6 and 11.4 s long (`ffprobe`). Checked by the reviewer from `FEATURE.md`'s recorded length.
- `FEATURE.md` lists, per scene: agents, actions, the digest lines checked, the capture window, the final eyes, and the stills used, with their frame numbers. It also lists every capture line.
- `python3 scripts/check_docs_refs.py --check` passes.

## Test contract

No public function changes, so the tester adds no unit tests. The guard is `feature.sh`'s digest check, which runs on every build of the section.
- Do not test the eye coordinates, capture windows or section length (data, checked by the playtest step and the art critic).
- Do not test the probe numbers (tuning of a kernel).

## Playtest steps

- P-REP-42 Advent 03 feature. Watch `generated/advent/03/feature.mp4`. Rebuild with `tools/capture/advent/03/feature.sh` from the main checkout (needs a display).
  - Correct:
    - dangerous crossing: the light flies into the flag house toward the camera, grabs, a wave from the heavy in the right-hand niche throws it into the left wall, it dies and drops the flag;
    - raindance: the heavy on the hill fires, the light streaks in from the left, the shell bursts on the stand as it arrives;
    - katabatic: tracers trail behind the light, a disc sails over it, it flashes on the floating mine, passes the flag without taking it, and the floor mine kills it.
  - Wrong: a defender or the light out of frame at its moment, the camera inside a wall, the light grabbing on raindance or katabatic, the kill feed naming the medium on katabatic.
  - Over-corrected: the slow part on dangerous crossing so long the wave seems to hang.

## Sequencing

1. `03/feature_dangerous_crossing_t2.track`, `03/feature_raindance_t1.track`, `03/feature_katabatic_ta.track` as in "Camera tracks".
2. `03/feature.sh` (executable): the scenes, digest checks, katabatic aim procedure, captures and mux. Add `03/feature_edit.json` with three whole-capture clips from `in_ms` 100.
3. Run `feature.sh` (needs a display). Extract the listed stills from each `<map>.mp4`, adjust eyes or clip ends where a still fails, and re-run only the affected capture and the edit.
4. `03/FEATURE.md`.

Disjoint from `PLAN-advent-03-gameplay-lance` (`03/gameplay*`, `03/GAMEPLAY.md`, `assemble.py`, `series.json`): either can run first.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real. (No functions.)
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric and timing premises carry probe results (`generated/probe/advent03-feature-1` … `-5`, BASE `31ab1fc`) with passed sanity lines; derived data is listed.
- [x] Playtest and issue IDs are free or exist; track times are 10 ms multiples; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; no shared-header edits; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (no sim change).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
