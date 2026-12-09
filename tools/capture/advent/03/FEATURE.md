# Advent 03 feature: "Stop a capper"

`feature.sh` builds `generated/advent/03/feature.mp4`: 9.04 s by its edit list, 1920x1080, 60 fps, four hard-cut clips.
The three route bots of video 2 run at the enemy flag; each time a team-2 defender stops them.
Agent 0 is always the route bot (`bot_light`, team 1, `routes/<map>.json`).
Defenders use `HW=sword;shotgun;chaingun_s;disc_launcher_m` plus slot 4 as listed.
The scene numbers come from the probes `generated/probe/advent03-feature-1` to `-5` and `advent-redo-2` to `-4`; `feature.sh` stops before a capture when a digest line below is missing or a forbidden grab is present.
Times are digest ms, which equal the recording ms of the captures.
The captures use the config directory `generated/advent/03/config` written by `advent_config` (`tools/capture/advent/config.sh`).

## 1. dangerous_crossing_t2 (probes `advent03-feature-3`, run `dl_plus_100_39780`, and `advent-redo-2`)

- Heavy: `suit=heavy,team=2,x=133467,y=224522,z=110800,yaw=-120,slot=4,weapons=$HW;boom_blaster;none`, in the side niche of the flag house.
- Actions: `1:laser:20@500` (flips the gun to dumb fire: no targeting laser), `1:aim_lead:0@0`, `1:fire@39780`. Capper armour default. Run `--until 42000`.
  The laser tap leaves the digest unchanged (`advent-redo-2`).
- Digest checked:
  - `flag t_ms=39780 kind=grabbed agent="bot_light"`
  - `kill t_ms=39950 killer="bot_light" victim="bot_light" weapon=none cause=environment`
- Capture `dangerous_crossing_t2`: 39000–39840, HUD `video`, third person, track `feature_dangerous_crossing_t2.track.ubd`:
  `pose @39000 eye 143077,209161,113772 at 129217,217161,111772 fov 80` (flag house axis), `pose @39600 eye 132047,212063,112972 at 133034,224772,111772 fov 90` (stand and the heavy in its right bay).
- Capture `dangerous_crossing_t2_pov`: 38840–40840, HUD `ego`, track `feature_dangerous_crossing_t2_pov.track.ubd` (`pov @38840 1`): the heavy's first person at full speed from 1 s before the second angle ends (39840 − 1000), through the shot and the light's death, running 890 ms past the kill with no cut at it.
- Clips: `dangerous_crossing_t2.mp4` 100–840 (740 ms), then `dangerous_crossing_t2_pov.mp4` 0–2000 (2000 ms).

## 2. raindance_t1 (probe `advent-redo-3`)

- Heavy: `suit=heavy,team=2,x=-153152,y=223590,yaw=54.5,slot=4,weapons=$HW;mortar;none`, on the south-west hill.
- Actions: `1:look:53.5,-9.0@0`, `1:fire@22620`. Run `--until 26000`.
- The shell bursts at 23710 at (−100339, 294899, 53842): on the inner ring's south face, 764 mm east of the door edge x = −101103, above the slab (z 52769), so no blast shows through the floor.
  The look was picked as the no-grab kill closest to a door edge.
- Digest checked: `kill t_ms=23710 killer="bot_heavy" victim="bot_light" weapon=mortar cause=explosion`, and no `kind=grabbed` line.
- Capture `raindance_t1`: 22200–24600, HUD `video`, third person.
- Eyes (`feature_raindance_t1.track.ubd`): `follow @22200 1 eye 1500,-4000,3000 at 0,20000,0 fov 70`, then `pose @22900 eye -97152,279590,56769 at -107152,293590,54269 fov 75`.
  The burst lies 23.7° left of the fixed eye's axis, inside its 75° view (computed from the eye, the look target and the burst point).
- Clip: `in_ms` 100 to `out_ms` 2400 (2300 ms).

## 3. katabatic_ta (probes `advent03-feature-4`, `-5`, run `arm_25`, and `advent-redo-4`, run `kd4_68800_0_72000`)

- Capper `--armor 25`. Run `--until 74000`.
- Heavy (agent 1): `suit=heavy,team=2,x=179083,y=208751,yaw=248.2,slot=4,weapons=$HW;chaingun_l;none,grenade=ground_mine:explosive`.
  Actions: `1:look:248.2,0@0`, `1:throw@1000`, `1:look:68.2,0@1600`, `1:move:f:2050@1700`, `1:look:90,0@3750`, `1:move:f:2810@3850`, `1:look:-90,0@6860`; then `1:switch:3@66800` (disc launcher), the disc key, `1:fire@68800`, `1:switch:4@69200` (chaingun), the chaingun keys, `1:fire_hold:2600@69400`.
- Medium (agent 2): `suit=medium,team=2,x=187311,y=212061,yaw=90,grenade=mine:shock`.
  Actions: `2:look:90,0@0`, `2:throw@10000`, `2:look:0,0@10700`, `2:move:f:6000@10800`.
- Aim keys, computed on every run: a base run of the route bot alone (`--until 72000 --trace`) gives the trace-to-digest offset (trace ms of `event flag grabbed` minus 71400); a reference run with the medium alone as agent 1 (`--until 72000 --trace`) gives the capper's positions.
  The heavy looks from (185606, 247472, 39600): at 68600 toward the capper's position at 69100 (the disc key), and for t = 69400, 69500, …, 72000 toward the capper's position at t − 500 plus 900 mm up (the chaingun keys).
- In the probe the disc bursts at 69000 at (193579, 220227, 32160), 7.1 m from the capper and 29.3 m from the heavy, without damaging it; the heavy then fires 47 chaingun rounds.
  No digest line pins the miss.
- Digest checked: `kill t_ms=71970 killer="bot_heavy" victim="bot_light" weapon=mine_explosive cause=explosion`, and no `kind=grabbed` line.
- Capture `katabatic_ta`: 68300–72700, HUD `video`, third person.
- Eyes (`feature_katabatic_ta.track.ubd`): `follow @68300 1 eye 1200,-3500,3000 at 0,25000,-6000 fov 70` over the heavy's shoulder, then `pose @70850 eye 198221,203876,37000 at 183221,210876,33000 fov 75`.
- Clip: `in_ms` 400 to `out_ms` 4400 (4000 ms), starting at 68700, 100 ms before the disc fires.

## Lengths

740 + 2000 + 2300 + 4000 ms = 9.04 s.

## Capture lines

As `feature.sh` runs them (`$config` is `generated/advent/03/config`):

```
./play --config-dir "$config" --replay generated/advent/03/dangerous_crossing_t2.replay.ubd --capture generated/advent/03/cap_dangerous_crossing_t2 --capture-hud video --capture-track tools/capture/advent/03/feature_dangerous_crossing_t2.track.ubd --capture-from 39000 --capture-to 39840 --capture-view third
./play --config-dir "$config" --replay generated/advent/03/dangerous_crossing_t2.replay.ubd --capture generated/advent/03/cap_dangerous_crossing_t2_pov --capture-hud ego --capture-track tools/capture/advent/03/feature_dangerous_crossing_t2_pov.track.ubd --capture-from 38840 --capture-to 40840
./play --config-dir "$config" --replay generated/advent/03/raindance_t1.replay.ubd --capture generated/advent/03/cap_raindance_t1 --capture-hud video --capture-track tools/capture/advent/03/feature_raindance_t1.track.ubd --capture-from 22200 --capture-to 24600 --capture-view third
./play --config-dir "$config" --replay generated/advent/03/katabatic_ta.replay.ubd --capture generated/advent/03/cap_katabatic_ta --capture-hud video --capture-track tools/capture/advent/03/feature_katabatic_ta.track.ubd --capture-from 68300 --capture-to 72700 --capture-view third
```

Each is followed by `python3 tools/capture/mux.py generated/advent/03/cap_<name> generated/advent/03/<name>.mp4`, and the four by `python3 tools/clip_edit/edit.py tools/capture/advent/03/feature_edit.json generated/advent/03/feature.mp4`.
