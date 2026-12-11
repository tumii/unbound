# Video 07, points 1–3: omni ski, carving, boosting (scenes 1–3)

`valley.sh` runs nine scene_replay scenes on `ubdev_ski_school`, checks them, writes eight captures and two path overlays to `generated/advent/07/` (helpers in `scene_lib.sh`). `VALLEY_CHECKS_ONLY=1 tools/capture/advent/07/valley.sh` runs the scenes and checks and stops before the captures.

## Time rule

`--do` times are scene ms. In `tdm` the trace starts after the pre-roll; trace block k (the k-th `tick` line, from 0) is the world after scene tick k, which is scene time 10·(k+1) ms and recording time 10·k ms. The `tick` value is never scene time. Captures (`--capture-from/to`), track keys and `path_overlay --from` take recording ms = scene ms − 10.

## Scenes

- **Every solo scene:** "core medium", medium suit, team 1 (core) in `tdm`, secondary colours 55CDEB / 35B6A4. Spawn (−220000, 0), `--until 14000`. It looks level along +x and holds ski from 0, slides down the valley head (x −185 m at scene 4430, 14.6 m/s), and at 4450 looks 35° left and holds forward for 400 ms: the kick, ending at K = 4850.
- **`v_omni`:** the kick, then ski alone; the slope swings the path into a weave across the valley axis.
- **`v_fwd`:** at 4850 looks back along the axis (+x) and holds forward to the end.
- **`v_left`**, **`v_right`:** at 4850 looks along the axis and holds left (right) to the end.
- **`v_curve`:** from 4850 every 50 ms to 13950 the view yaw is set to `v_omni`'s velocity yaw in that block (`scene07_looks`), forward held from 4850.
- **`v_boost0`**, **`v_boost1`**, **`v_boost`:** `v_curve` plus a 500 ms jet at 4850; `v_boost0` takes `v_omni`'s looks, `v_boost1` `v_boost0`'s, `v_boost` `v_boost1`'s. Only `v_boost` is captured.
- **`v_three`:** three riders at once: agent 0 core (team 1) at y +40 m runs `v_omni`; agent 1 "deep medium" (team 2, F0783C / F2C14E) at y 0 runs `v_curve`; agent 2 "merc medium" (team 0, F05252 / B82132) at y −40 m runs `v_boost` (with `v_boost1`'s looks). Each follows its solo path exactly, offset in y.

## Checks

Before any capture, each scene's trace must hold these lines, exactly as in `valley.sh`; a failure prints `valley: scene <name>: expected '<line>'`.

| scene | scene ms | line |
|---|---|---|
| `v_omni` | 10950 | `agent 0 1 -93959 30 -4458 14392 4229 -749 1500 500 2000 3 disc_launcher_m 4 grenade 1 0 0 0 0 0 0` |
| `v_omni` | 12450 | `agent 0 1 -72169 3889 -4640 14606 174 -662 1500 500 2000 3 disc_launcher_m 4 grenade 1 0 0 0 0 0 0` |
| `v_fwd` | 12450 | `agent 0 1 -67648 4758 -4442 15413 311 -646 1500 500 2000 3 disc_launcher_m 4 grenade 1 0 0 0 999 19 -40` |
| `v_left` | 5740 | `agent 0 1 -170156 5916 1303 5905 4659 2539 1500 500 2000 3 disc_launcher_m 4 grenade 1 0 0 0 116 857 501` |
| `v_right` | 6120 | `agent 0 1 -164795 -1061 -855 6325 -4853 260 1500 500 2000 3 disc_launcher_m 4 grenade 1 0 0 0 112 -987 115` |
| `v_curve` | 12450 | `agent 0 1 -70217 6474 -3329 14559 1303 121 1500 500 2000 3 disc_launcher_m 4 grenade 1 0 0 0 996 90 7` |
| `v_boost0` | 12450 | `agent 0 1 -29443 8104 -4283 19383 1699 207 1500 500 2000 3 disc_launcher_m 4 grenade 1 0 0 0 996 88 10` |
| `v_boost1` | 12450 | `agent 0 1 -33798 11206 -1942 18417 2220 516 1500 500 2000 3 disc_launcher_m 4 grenade 1 0 0 0 992 120 27` |
| `v_boost` | 12450 | `agent 0 1 -38474 13516 -386 17849 2462 267 1500 500 2000 3 disc_launcher_m 4 grenade 1 0 0 0 991 136 17` |
| `v_three` | 12450 | `agent 0 1 -72169 43889 -4640 14606 174 -662 1500 500 2000 3 disc_launcher_m 4 grenade 1 0 0 0 0 0 0` |
| `v_three` | 12450 | `agent 1 2 -70217 6474 -3329 14559 1303 121 1500 500 2000 3 disc_launcher_m 4 grenade 1 0 0 0 996 90 7` |
| `v_three` | 12450 | `agent 2 0 -38474 -26484 -386 17849 2462 267 1500 500 2000 3 disc_launcher_m 4 grenade 1 0 0 0 991 136 17` |

All nine scenes and twelve checks pass (`VALLEY_CHECKS_ONLY=1`).

## Captures and measured raw lengths (ffprobe)

All use config dir `generated/advent/07/config` (default, "advanced" bindings), 1536x1080. From–to are recording ms.

| name | scene | track | from–to | HUD | raw length |
|---|---|---|---|---|---|
| `s1_ride` | `v_omni` | `s1_ride` | 4450–11440 | `keys` | 5033 ms |
| `s1_top` | `v_omni` | `s1_top` | 4440–11440 | `no` | 7017 ms |
| `s2_fwd` | `v_fwd` | `s2_follow` | 4860–7860 | `keys` | 3017 ms |
| `s2_left` | `v_left` | `s2_follow` | 4860–6000 | `keys` | 1150 ms |
| `s2_right` | `v_right` | `s2_follow` | 4860–6250 | `keys` | 1400 ms |
| `s2_curve` | `v_curve` | `s2_side` | 4860–8860 | `keys` | 4017 ms |
| `s3_boost` | `v_boost` | `s2_side` | 4860–8860 | `keys` | 4017 ms |
| `s3_top` | `v_three` | `s3_top` | 4440–10440 | `no` | 6017 ms |

Path overlays: `s1_top_path.mp4` (agent 0 in #55cdeb) and `s3_top_path.mp4` (agents 0, 1, 2 in #55cdeb, #f0783c, #f05252, each faction's body colour), width 8, `--from 4440` (measured `s1_top_path` 7017 ms, `s3_top_path` 6017 ms), points from `path_project` on the scene's trace and the shot's track.

## Cameras

Every capture starts after the view snap it would otherwise show (the kick's at recording 4440, the carve's at 4840).

- **`s1_ride`:** first person through the kick and the climb; at recording 7440 a cut to a follow camera 7 m behind and 3 m above (the view yaw stays 35° for the whole omni run), the weave at double speed after a 200 ms ramp.
- **`s1_top`:** path shot, straight down from z 98 m over x −135.6 m, the eye 1 mm toward −y, so +y is the top of the frame and +x its right; the frame is 115 m wide (x −193 … −78 m) and 81 m tall; the run (x −184.6 m to −86.7 m) goes left to right and the weave shows as up and down.
- **`s2_follow`:** a follow camera 7 m behind and 3 m above; the view yaw is constant 0 after the snap.
- **`s2_side`:** a fixed eye at (−142000, −22000, 16000) over the ridge on the −y side, about 16 m above the valley floor, turning to the rider (22–45 m away); a `follow` camera would step at 20 Hz with the 50 ms looks.
- **`s3_top`:** path shot, straight down from z 152 m over x −130 m, yaw 0: +x is the top, +y the left, so omni is on the left, the carve in the middle and the boost on the right; the frame is 178 m wide (y ±89 m) and 125 m tall (x −192.5 … −67.5 m).

## Speed spans (raw ms, computed; ramps at their average speed)

| capture | raw span | recording span | speed |
|---|---|---|---|
| `s1_ride` | 0–2990 | 4450–7440 | 100 % |
| `s1_ride` | 2990–3123 | 7440–7640 | ramp 100 → 200 % |
| `s1_ride` | 3123–5023 | 7640–11440 | 200 % |

Measured: `s1_ride` is 5033 ms raw against the computed 5023, so its 200 % span runs from raw 3123 to the end at 5033 (one frame over). Every other capture runs at 100 %.

## Facts for the info texts

- Omni ski crosses the valley floor twice in 6.5 s after the kick (scene 4450 to 10950, crossings at 7810 and 10950) and stays within 4.2 m of the axis.
- Carving forward runs nearly straight: y drifts only from 0.9 to 4.8 m between the kick and scene 12450.
- The side carves hold 0.9 s (left) and 1.3 s (right) above 8 m/s, then the rider runs on its legs up the side.
- The curve-following carve ends only 2 m further than omni.
- The boost is 1.38 times as fast 2.4 s after the kick (18.5 against 13.4 m/s).

## Stills viewed

- `s1_ride`: raw 500 first person, the view turned up the valley side, SKI lit, the held Disc Launcher M filling the lower right quarter (the normal view model); raw 4000 the follow camera, the rider swung back toward the floor.
- `s1_top_path`: raw 6900 one blue line weaving left to right (about ±56 px), its end under the rider.
- `s2_fwd`: raw 2500 the rider straight ahead down the valley, SKI and FWD lit.
- `s2_left`: raw 800 the rider up the left side, LEFT and SKI lit.
- `s2_right`: raw 1350, not 1000: at 1000 the rider is still on the valley floor (y −1.06 m at scene 6120, since the kick first sent it toward +y) and reads as a sideways slide; by 1350 the right horizon rises and the climb reads.
- `s2_curve` raw 3000 against `s3_boost` raw 3000: the same eye, W lit in both; JET lit in `s3_boost` at raw 300 and off by 1000; the speed bar reads 52 against 66 km/h. The distance down the valley barely reads because the `look_at` keeps the rider centred; the speed bar and `s3_top` carry the claim.
- `s3_top_path`: raw 5900 three lines 55CDEB, F0783C and F05252 left to right, the red one longest, each ending on its rider's feet. The pale pink tube beside the red line is the merc rider's jet trail, laid during raw 500–1000.
- Armour (stop rule passed): at 152 m it is not legible, so three throwaway `look_at` captures of `v_three` at fov 30 checked it: core slate blue with teal, deep dark grey with orange-yellow, merc bone white with crimson.

Framing fallback: not applied; the lowest rider pixel in `s2_*` is y 833 against key caps from y 928, and `s2_curve` and `s3_boost` keep the rider near y 510–590.

# Video 07, point 4: wall skiing (scene 4)

`wall.sh` runs three scene_replay scenes on `ubdev_ski_school`, checks them, and writes three captures to `generated/advent/07/` (helpers in `scene_lib.sh`). `WALL_CHECKS_ONLY=1 tools/capture/advent/07/wall.sh` runs the scenes and checks and stops before the captures.

## Scenes

- **Stage:** the floating wall of `ubdev_ski_school`, a box centred (30000, −125000, 10750) with half extents (100000, 500, 6000); its north face is at y −124500, x −70000 … 130000, z 4750 … 16750. The valley head falls toward +x and feeds the wall's run-in.
- **Every scene:** "core medium", medium suit, team 1 (core) in `tdm` (`--ego-team 1`), so the armour draws in core colours; secondary colours 55CDEB / 35B6A4. The scenes are identical to the same runs in `roam` with team 0 apart from the team field of the agent lines.
- **`s4_fast`:** spawn (−232000, −100000), `--until 14500`. Looks level along +x and holds ski and forward from 0; a 500 ms jet at 3610; looks 20° right (toward the wall; yaw is positive toward +y) at 7220; at 8000 jumps and holds jet and up for 1500 ms, rising into the wall's run-in at a shallow angle; looks level again at 9840 as it locks. Attach is held until 12840, when it jumps off, looks 40° left, away from the face, and holds jet and up for 1500 ms.
- **`s4_steer`:** the same approach with attach held to the end and no jump; RIGHT for 300 ms at 10840 climbs the face, LEFT for 300 ms at 12040 brings it back down. `--until 13400`.
- **`s4_slow`:** spawn (−40000, −112000) at 40 % energy, `--until 15400`. Looks 30° right and runs forward to 830; jumps there and holds jet and up for 1200 ms, ski and attach from 830 on, forward again from 2030; looks level at 2910 as it locks.

## Checks

Before any capture, each scene's trace must hold these lines, exactly as in `wall.sh`; a failure prints `wall: scene <name>: expected '<line>'`.

| scene | tick | what | line |
|---|---|---|---|
| `s4_fast` | 9840 | lock | `agent 0 1 -18277 -123689 7434 35478 -12154 -706 1500 500 738 3 disc_launcher_m 4 grenade 1 1 0 0 1000 0 -20` |
| `s4_fast` | 14340 | after the jump | `agent 0 1 138282 -110837 6481 40975 12814 -790 1500 500 500 3 disc_launcher_m 4 grenade 0 0 0 0 0 0 0` |
| `s4_steer` | 12050 | peak | `agent 0 1 56331 -123905 10494 31981 26 139 1500 500 1847 3 disc_launcher_m 4 grenade 1 1 1 0 1000 0 4` |
| `s4_slow` | 2910 | lock | `agent 0 1 -19432 -123564 14089 7217 -4049 961 1500 500 797 3 disc_launcher_m 4 grenade 1 1 1 0 991 0 132` |
| `s4_slow` | 10680 | energy empty | `agent 0 1 31499 -123905 14378 6157 27 10 1500 500 0 3 disc_launcher_m 4 grenade 1 1 1 0 1000 0 2` |
| `s4_slow` | 14330 | last locked | `agent 0 1 53300 -123905 3238 5793 27 -5450 1500 500 0 3 disc_launcher_m 4 grenade 1 1 0 0 1000 0 2` |

All three scenes and six checks passed with the names and colours set.

## Captures and measured raw lengths (ffprobe)

All use config dir `generated/advent/07/config` (default, "advanced" bindings).

| name | scene | track | from–to | HUD | size | raw length |
|---|---|---|---|---|---|---|
| `s4_fast` | `s4_fast` | `s4_fast` | 7990–14240 | `keys` | 1536x1080 | 5233 ms |
| `s4_steer` | `s4_steer` | `s4_steer` | 10700–13300 | `keys` | 1536x1080 | 2617 ms |
| `s4_slow` | `s4_slow` | `s4_slow` | 2000–15300 | `keys` | 1536x1080 | 6717 ms |

## Cameras

- **`s4_fast`:** first person through the lift and the first second of the lock; at 11000 a cut to a follow camera 5 m on the open side (+y; the follow frame is the view yaw, held at 0 (+x) through the lock, so its "right" is −y), 7 m behind and 2.5 m above; the level ride at double speed; at 12850 a 500 ms blend to a fixed eye at (75000, −117000, 10000) looking down +x, and the rider jets away from it. At 12830, 10 ms before the jump's look turn snaps the view yaw (which would throw the follow eye 5.8 m into the face), a `pose` key freezes the follow camera where it is: eye (76012, −118905, 9513), target (89012, −123905, 7013), from the rider's feet (83012, −123905, 7013) at trace tick 12840 plus the follow offsets at yaw 0; the 500 ms blend runs from that frozen pose.
- **`s4_steer`:** a fixed `pose` eye at (54000, −75905, 10750), 48 m out from the face on the open side at the wall's mid height (z 10.75 m), looking at (54000, −123905, 9000), horizontal fov 90. Over the clip (rec 10700–13300) the rider runs x 12151 … 96326 at feet z 7205 … 10494 (trace); at 1536x1080 the view is 96 m wide and 68 m high at the face, so the run stays in frame. The 3.3 m climb at the peak (x 56.3 m, 48 m from the eye) is expected to rise about 53 px (16 px per metre).
- **`s4_slow`:** a fixed eye at (15000, −100000, 13000), 24 m out from the face, turning to follow the rider, 42–48 m away from it between the lock and the drop.

## Speed spans (raw ms, computed; ramps at their average speed)

| capture | raw span | recording span | speed |
|---|---|---|---|
| `s4_fast` | 0–2510 | 7990–10500 | 100 % |
| `s4_fast` | 2510–2643 | 10500–10700 | ramp 100 → 200 % |
| `s4_fast` | 2643–3543 | 10700–12500 | 200 % |
| `s4_fast` | 3543–3677 | 12500–12700 | ramp 200 → 100 % |
| `s4_fast` | 3677–5217 | 12700–14240 | 100 % |
| `s4_steer` | 0–2600 | 10700–13300 | 100 % (RIGHT raw 140–440, LEFT raw 1340–1640) |
| `s4_slow` | 0–1900 | 2000–3900 | 100 % |
| `s4_slow` | 1900–2100 | 3900–4400 | ramp 100 → 400 % |
| `s4_slow` | 2100–3500 | 4400–10000 | 400 % |
| `s4_slow` | 3500–3600 | 10000–10300 | ramp 400 → 200 % |
| `s4_slow` | 3600–5450 | 10300–14000 | 200 % |
| `s4_slow` | 5450–5650 | 14000–14300 | ramp 200 → 100 % |
| `s4_slow` | 5650–6650 | 14300–15300 | 100 % |

The measured lengths run about 17 ms over these computed sums (capture overhead), `s4_slow` about 67 ms over, unexplained; L-07-asm treats every span edge as ±70 ms.

## Facts for the info texts

- The fast rider locks at 37.5 m/s, 7.4 m up, and rides 3 s with its feet dropping 0.4 m.
- The steer run climbs 3.3 m on RIGHT and comes back down on LEFT.
- The slow rider locks at 8.3 m/s, hangs level 7.8 s while the lock's jets drain 797 energy, then slides 11 m down the face in 3.65 s and drops off.

## Stills viewed

- `s4_slow`: raw 1500 locked high near the wall's top edge; raw 3600 energy 69 and draining; raw 5000 energy 0; raw 5600–6600 it slides down and falls below the bottom edge (raw 6300 under the edge, its shadow on the ground).

- `s4_fast`: raw 1000 first person, the lift toward the wall, JET and UP lit; raw 2000 first person, locked, the face close on the right; raw 3200 the follow camera on the open side, the rider in core colours (dark blue suit, teal disc) beside the face, SKI and FWD lit; raw 3850 the frozen pose, the rider still at the face; raw 4000 the smooth blend starts, the rider jets left away from the wall with JUMP and JET lit; raw 4300 the rider small, leaving the face, and no camera jump into the wall at the look turn; raw 5000 the rider small and away.
- `s4_steer`: the fixed side eye holds the whole wall, and the rider travels right to left along the face; raw 0 near the top right; raw 1350 (A/LEFT lit) higher on the face than at raw 0; raw 2400 lower again. The measured rise is about 40 px at 1080 (53 px expected).

Framing fallback: not needed; no rider is under the key caps in any clip. The rule: a rider under the key caps in an `s4_fast` still raises its follow `up` from 2500 to 4000; under the caps in `s4_slow` at raw 6300 raises the `look_at` eye z from 13000 to 18000.

# Video 07: the finale

`finale.sh` writes two captures of the developer's leaky-tube run on `ubdev_rolling_hills` to `generated/advent/07/`, from `replays/20261211-120631-ubdev_rolling_hills-server-low.replay.ubd` in the main checkout (git-ignored; server, low fidelity, 39.9 s, one medium agent id 0, viewer 0). A missing replay stops it with `finale: missing <path>` and exit 1.

## Captures and measured raw lengths (ffprobe)

| name | track | from–to | HUD | size | raw length |
|---|---|---|---|---|---|
| `finale_pov` | `finale_pov` | 12000–15000 | `ego` | 1920x1080 | 3017 ms |
| `finale_stay` | `finale_stay` | 15000–18000 | `no` | 1920x1080 | 3017 ms |

## Cameras

- **`finale_pov`:** the developer's first person through the closed tube into the open spiral.
- **`finale_stay`:** a fixed eye on the tube's axis at x 80 m, (80000, 601000, 153000), looking down the tube (+x); the rider loops away from it.

## Stills viewed

- `finale_pov` raw 2850: the open tube's gap wraps around the view (raw 2800–2950, not 2300).
- `finale_stay` raw 0: the rider clear inside the tube; raw 1000: small; raw 1500: about 20 px. It is a speck by raw 1500 and gone from raw 2000.

Usable span of `finale_stay`: raw 0–1200; L-07-asm cuts there.

# Video 07: the lesson

`lesson.json` holds the header (logo from `merc.player`, title "skiing", four points), eleven split segments, an 8200 ms summary and the outro "... and shenanigans" (`finale_pov` 100–3000, `finale_stay` 100–1200).

## Segments

| # | file | in–out ms | point | marks |
|---|---|---|---|---|
| 1 | `s1_ride` | 100–5016 | 1 | fast `x2` 2990–5016 |
| 2 | `s1_top_path` | 100–6600 | 1 | none |
| 3 | `s2_fwd` | 100–3000 | 2 | none |
| 4 | `s2_left` | 100–1133 | 2 | none |
| 5 | `s2_right` | 100–1383 | 2 | none |
| 6 | `s2_curve` | 100–4000 | 2 | none |
| 7 | `s3_boost` | 100–4000 | 3 | none |
| 8 | `s3_top_path` | 100–6000 | 3 | none |
| 9 | `s4_fast` | 100–5216 | 4 | fast `x2` 2510–3610 |
| 10 | `s4_steer` | 100–2600 | 4 | none |
| 11 | `s4_slow` | 100–6700 | 4 | fast `x4` 1900–3550, fast `x2` 3550–5550 |

## Render

```sh
python3 tools/capture/advent/lesson.py 07
```

`lesson.py 07 --dry-run` exited 0. The render (`--out generated/advent/final/07.mp4`) exited 0 and printed `wrote generated/advent/final/07.mp4 (63048 ms)`, the expected length; ffprobe reports 63.050 s.

## Stills viewed

Extracted with `ffmpeg -ss` from the render into `generated/advent/07/stills/`.

| still | render ms | what it showed |
|---|---|---|
| `render_title.png` | 2500 | the title card: "today we learn about / skiing / in Unbound" in green |
| `render_seg1_x2.png` | 7500 | segment 1 during its mark: `x2` at the top right, "1 / 4", "omni ski", the three body and two note lines, the rider standing on its ski disc |
| `render_seg8.png` | 30000 | segment 8: the overhead view with a cyan, an orange and a red line; "3 / 4", "boosting", three body lines and the note's three lines |
| `render_seg11_x4.png` | 42750 | segment 11 during the `x4` mark: `x4` at the top right, "4 / 4", "wall skiing", the rider on the wall with its jet glow |
| `render_summary.png` | 50000 | the summary card: heading "skiing in Unbound", four rows inside the margins |
| `render_outro_title.png` | 55000 | the outro title card: "... and shenanigans / in Unbound" |
| `render_finale_stay.png` | 58700 | `finale_stay`: the tube seen down its axis, the rider visible small near the centre |
