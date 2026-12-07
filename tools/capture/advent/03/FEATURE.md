# Advent 03 feature: "Stop a capper"

`feature.sh` builds `generated/advent/03/feature.mp4`: 7.90 s (`ffprobe`), 1920x1080, 60 fps, three hard-cut clips.
The three route bots of video 2 run at the enemy flag; each time a team-2 defender stops them.
Agent 0 is always the route bot (`bot_light`, team 1, `routes/<map>.json`).
Defenders use `HW=sword;shotgun;chaingun_s;disc_launcher_m` plus slot 4 as listed.
All numbers come from the probes `generated/probe/advent03-feature-1` to `-5`; `feature.sh` stops before a capture when a digest line below is missing or a forbidden grab is present.
Times are digest ms, which equal the recording ms of the captures.

## 1. dangerous_crossing_t2 (probe `-3`, run `dl_plus_100_39780`)

- Heavy: `suit=heavy,team=2,x=133467,y=224522,z=110800,yaw=-120,slot=4,weapons=$HW;boom_blaster;none`, in the side niche of the flag house.
- Actions: `1:aim_lead:0@0`, `1:fire@39780`. Capper armour default. Run `--until 42000`.
- Digest checked:
  - `flag t_ms=39780 kind=grabbed agent="bot_light"`
  - `kill t_ms=39950 killer="bot_light" victim="bot_light" weapon=none cause=environment`
- Capture 39000–40500, slowed to 40 % from 39750 to 40050: 115 frames (1916 ms).
- Eyes: `pose @39000 eye 143077,209161,113772 at 129217,217161,111772 fov 80` (flag house axis), `pose @39600 eye 132047,212063,112972 at 133034,224772,111772 fov 90` (stand and the heavy in its right bay), `pose @39840 eye 132766,220308,113272 at 124717,209367,111772 fov 80` (into the left bay). The axis eye alone hid both side bays behind the near walls, so the heavy and the death were never on screen.
- Stills (frame numbers in `dangerous_crossing_t2.mp4`): 49 (grab: capper at the flag left of centre, heavy firing in its bay), 60 (wave on the capper), 75 (capper against the back wall of the left bay, feed "cratered" and "dropped").
- Clip: `in_ms` 100 to `out_ms` 1900.

## 2. raindance_t1 (probe `-3`, run `rfull_22670`)

- Heavy: `suit=heavy,team=2,x=-153152,y=223590,yaw=54.5,slot=4,weapons=$HW;mortar;none`, on the south-west hill.
- Actions: `1:look:54.5,-12@0`, `1:fire@22670`. Run `--until 26000`.
- Digest checked: `kill t_ms=23740 killer="bot_heavy" victim="bot_light" weapon=mortar cause=explosion`, and no `kind=grabbed` line.
- Capture 22200–24600: 145 frames (2416 ms).
- Eyes: `follow @22200 1 eye 1500,-4000,3000 at 0,20000,0 fov 70`, then `pose @22900 eye -97152,279590,56769 at -107152,293590,54269 fov 75`.
- Stills: 28 (fire, heavy from behind, the flag tower ahead), 78 (capper coming in from the left, flag on the stand), 92 (blast lighting the stand, feed "bot_heavy mortar bot_light").
- Clip: `in_ms` 100 to `out_ms` 2400.

## 3. katabatic_ta (probes `-4`, `-5`, run `arm_25`)

- Capper `--armor 25`. Run `--until 74000`.
- Heavy (agent 1): `suit=heavy,team=2,x=179083,y=208751,yaw=248.2,slot=4,weapons=$HW;chaingun_l;none,grenade=ground_mine:explosive`.
  Actions: `1:look:248.2,0@0`, `1:throw@1000`, `1:look:68.2,0@1600`, `1:move:f:2050@1700`, `1:look:90,0@3750`, `1:move:f:2810@3850`, `1:look:-90,0@6860`; then the aim keys below, `1:fire_hold:2400@67500`, `1:switch:3@70000`, `1:fire@70400`.
- Medium (agent 2): `suit=medium,team=2,x=187311,y=212061,yaw=90,grenade=mine:shock`.
  Actions: `2:look:90,0@0`, `2:throw@10000`, `2:look:0,0@10700`, `2:move:f:6000@10800`.
- Aim keys, computed on every run: a base run of the route bot alone (`--until 72000 --trace`) gives the trace-to-digest offset (trace ms of `event flag grabbed` minus 71400); a reference run with the medium alone as agent 1 (`--until 71000 --trace`) gives the capper's positions.
  For t = 67500, 67600, …, 69900 the heavy looks from (185606, 247472, 39600) toward the capper's position at t − 500 plus 900 mm up; at 70300 it looks toward the capper's position at 70400 plus 3900 mm up, for the disc.
- Digest checked: `kill t_ms=71970 killer="bot_heavy" victim="bot_light" weapon=mine_explosive cause=explosion`, and no `kind=grabbed` line.
  The run's digest also shows one heavy hit (the mine, 274) and one medium hit (the shock mine, 281): every chaingun round and the disc miss.
- Capture 68800–72700: 235 frames (3916 ms).
- Eyes: `follow @68800 1 eye 1200,-3500,3000 at 0,25000,-6000 fov 70` over the heavy's shoulder until the disc reaches the capper, then `pose @70850 eye 198221,203876,37000 at 183221,210876,33000 fov 75`.
- Stills: 42 (over the heavy's shoulder, capper and flag in frame), 96 (disc fired), 120 (disc in flight toward the capper), 126 (shock mine trips on the capper), 156 (capper shocked beside the flag, ground mine visible to its left), 190 (ground mine blast, feed "bot_heavy mine (explosive) bot_light").
- Clip: `in_ms` 100 to `out_ms` 3900.

## Capture lines

```
./play --config-dir generated/advent/03/config --replay generated/advent/03/dangerous_crossing_t2.ubreplay --capture generated/advent/03/cap_dangerous_crossing_t2 --capture-view third --capture-hud video --capture-track tools/capture/advent/03/feature_dangerous_crossing_t2.track --capture-from 39000 --capture-to 40500
./play --config-dir generated/advent/03/config --replay generated/advent/03/raindance_t1.ubreplay --capture generated/advent/03/cap_raindance_t1 --capture-view third --capture-hud video --capture-track tools/capture/advent/03/feature_raindance_t1.track --capture-from 22200 --capture-to 24600
./play --config-dir generated/advent/03/config --replay generated/advent/03/katabatic_ta.ubreplay --capture generated/advent/03/cap_katabatic_ta --capture-view third --capture-hud video --capture-track tools/capture/advent/03/feature_katabatic_ta.track --capture-from 68800 --capture-to 72700
```

Each is followed by `python3 tools/capture/mux.py generated/advent/03/cap_<map> generated/advent/03/<map>.mp4`, and the three by `python3 tools/clip_edit/edit.py tools/capture/advent/03/feature_edit.json generated/advent/03/feature.mp4`.
