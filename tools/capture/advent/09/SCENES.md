# Video 09, point 1: choose your chassis (scenes 1a–1e)

`chassis.sh` runs five scene_replay scenes in `ctf` on `dangerous_crossing_t2`, checks them and writes five captures to `generated/advent/09/` (helpers in `scene_lib.sh`; `scene09_map` selects another map). `CHASSIS_CHECKS_ONLY=1 tools/capture/advent/09/chassis.sh` runs the scenes and checks and stops before the captures.

## Time rule

`--do` times are scene ms. In `ctf` the trace starts after the pre-roll: its first `tick` line reads 3020000000, and a world at scene time P carries `tick` (P + 3010) ms. Captures (`--capture-from/to`) and track keys take recording ms = scene ms − 10. "At P" below is scene time P.

## Scenes

The DEEP (team 2) flag sits at (129217, 217161), z 110772, on a stand whose doorways open on its v faces (local frame: origin (129175, 217192), u along (0.5, 0.8660), v along (−0.8660, 0.5)); each doorway is a corridor under a deck slab, |u| ≤ 4 m, z 110.8–118.8 m. The Clear is a team-1 medium with sword, pistol, `disc_launcher_s` and `grenade_launcher_m`, slot 3 in hand.

- **`s1a`, `s1b`, `s1c`:** the Clear spawns on the ground off the v+ face at (97060, 219476), looks yaw 11.2, pitch 26.0 and taps the arm key at 300 (150 ms). The heavy "HoF" (team 2) stands in the corridor at local (0, 6), world (123979, 220192), yaw −30. Grenade `impact:explosive`, `bouncy:explosive`, `sticky:explosive`; scene ends 4000, 4000, 5000. Every chassis launches at 860 on the same arc.
  - `s1a`: bursts at 1580 at (123384, 225074, 113290) on the corridor's +u side wall, 2.5 m up and 5 m inside the doorway; the HoF takes 47 (shield 500 → 453).
  - `s1b`: bounces off that wall through the stand's centre and bursts at 2230 at (134350, 209666, 117952), high in the opposite corridor; no damage (from the probe, not checked).
  - `s1c`: sticks at the impact point and bursts there at 3580; the HoF takes 47.
- **`s1d`, `s1e`:** the HoF (team 2 heavy) is the ego, spawned at local (0, 8) (122247, 221192, 110772), pitch −15, with `mine:explosive` (`s1d`), or at local (0, 10) (120515, 222192, 110772), pitch −30, with `ground_mine:explosive` (`s1e`); yaw 150. It taps the arm key at 300, looks level at 900, steps left 400 ms from 1000 to local u −3.1 m and backs off 2 s from 1400. The flag stands at the stand's origin with its banner on the +u side, so the retreat passes the pole 3 m off on the side away from the banner, and the line from the retreat point to the doorway stays clear of the flag. The Clear (team 1 medium) starts on the hill at local (0, 36), (97998, 235192), yaw −30, and at 3500 jumps, jets 900 ms, thrusts up 450 ms and moves forward 3 s. Scene ends 7500.
  - `s1d`: the mine settles at 1790 hovering at (119359, 223051, 111971), 1.2 m over the floor just inside the doorway, and arms at 4780; the HoF stands at (135308, 210084), local (−3.1, −8.9); the mine bursts at 5390, 1.07 m from the Clear: 300 damage, Clear alive, HoF untouched (from the probe, not checked).
  - `s1e`: the mine lands at 860 flat on the corridor floor at (118783, 223192, 110822) and arms at 3850; the HoF stands at (133566, 211083), local (−3.1, −6.9); the mine bursts at 5400, 1.1 m from the Clear (300 damage, Clear alive, HoF untouched; from the probe, not checked). At 6440 the Clear grabs the DEEP flag, after the capture's end.

## Checks

Before any capture each trace must hold these lines, exactly as in `chassis.sh`; a failure prints `chassis: scene <name>: expected '<line>'`.

| scene | line |
|---|---|
| `s1a` | `event fire 0 0 grenade` |
| `s1a` | `event explosion 0 0 grenade 123384 225074 113290` |
| `s1a` | `event damage 0 1 47 explosion` |
| `s1b` | `event explosion 0 0 grenade 134350 209666 117952` |
| `s1c` | `event explosion 0 0 grenade 123384 225074 113290` |
| `s1c` | `event damage 0 1 47 explosion` |
| `s1d` | `deployable 1 0 mine 119359 223051 111971 1 1` (armed) |
| `s1d` | `event explosion 0 9223372041149743104 mine 119359 223051 111971` |
| `s1d` | `event damage 0 1 300 explosion` |
| `s1d` | `agent 0 2 135308 210084 110772 0 0 0 3500 500 4000 4 mortar 4 grenade 0 0 0 0 0 0 0` (the HoF at its retreat point, unhurt) |
| `s1e` | `deployable 1 0 mine 118783 223192 110822 1 1` (armed) |
| `s1e` | `event explosion 0 9223372041149743104 mine 118783 223192 110822` |
| `s1e` | `event damage 0 1 300 explosion` |
| `s1e` | `agent 0 2 133566 211083 110772 0 0 0 3500 500 4000 4 mortar 4 grenade 0 0 0 0 0 0 0` |

## Captures

All 1536x1080, config dir `generated/advent/09/config`, HUD `keys`.

| name | scene | track | recording ms | raw length |
|---|---|---|---|---|
| `c1a` | `s1a` | `s1_tp` | 0–2300 | 2.317 s |
| `c1b` | `s1b` | `s1b` | 0–2900 | 2.917 s |
| `c1c` | `s1c` | `s1_tp` | 0–4300 | 4.317 s |
| `c1d` | `s1d` | `pov` | 0–6100 | 6.117 s |
| `c1e` | `s1e` | `pov` | 0–6100 | 6.117 s |

`s1_tp` follows the Clear from 5 m behind and 1.5 m right of it, 3 m over its feet (eye 1500,−5000,3000), looking at 1500,20000,5600, fov 70: the Clear's head and shoulders sit at the bottom of the frame and the doorway in the upper half. The ground at that eye offset is about 1.9 m over the Clear's feet, so the eye clears it by about 1.1 m. The same track serves 1a and 1c, so those clips differ only in the chassis.

`s1b` is `s1_tp` until rec 1700, then cuts to a fixed eye in the stand's open centre at local (−3, 3), z 113000 (125077, 216094), looking at the bouncy's burst point (134350, 209666, 117952) down the opposite corridor. From any eye behind the Clear the burst is hidden by the stand's corner block (the line from the Clear to it crosses the doorway plane at u about −7 m), so the clip cuts inside to show the grenade crossing the centre and the delayed burst; the throw up to the bounce is framed as in 1a and 1c.

## Stills

Taken from the capture frames (raw ms = recording ms, 60 frames per second):
- `c1a` 400 (frame 24): the F badge lit; the Clear's head, shoulders and raised orange arm at the bottom left of the frame; the doorway in the upper half, clear of the key caps.
- `c1a` 1580 (frame 95): the burst glow fills the doorway, inside its frame, the grenade's trail leading in.
- `c1b` 1580 (frame 95): the grenade glowing at the doorway's inner sill with its trail, no burst; the cut to the centre view follows at 1700.
- `c1c` 2500 (frame 150): the sticky grenade glowing on the corridor wall inside the doorway, no burst.
- `c1c` 3570 (frame 214): the burst glow fills the doorway, on that wall.
- `c1d` 1950 (frame 117): the mine hovering in the doorway ahead, right of centre, the Clear on the hill beyond; no banner in view.
- `c1d` 5380 (frame 323): the Clear in the doorway at the mine, the burst lighting the corridor; the flag stands beside the line of sight, clear of the Clear.
- `c1e` 850 (frame 51): the ground mine flat on the corridor floor, centred ahead, the Clear on the hill beyond.
- `c1e` 5390 (frame 323): the burst lighting the corridor round the Clear in the doorway; the flag beside the line of sight, clear of the Clear.

# Video 09, point 2: choose your payload (scenes 2a–2d)

`payload.sh` runs four scene_replay scenes in `ctf` on `dangerous_crossing_t2`, checks them and writes eight captures to `generated/advent/09/` (helpers in `scene_lib.sh`). `PAYLOAD_CHECKS_ONLY=1 tools/capture/advent/09/payload.sh` runs the scenes and checks and stops before the captures. The time rule and the local frame are those of point 1.

## Scenes

- **`s2a`, `s2b`, `s2c`:** the HoF (team 2 heavy) is the ego, standing at local (−3, −3), (130273, 213094, 110772), looking yaw 137.0, pitch −6 down the v+ corridor; it taps the arm key at 2880 (150 ms). Grenade `impact:explosive`, `impact:impulse`, `impact:shock`. The capper (team 1 light, shield 0) starts on the hill at local (0, 44), (91070, 239192), yaw −30, looking level, and at 1000 jumps, jets 700 ms, thrusts up 350 ms and moves forward 3 s; from 1700 it skis 4 s. Scene ends 7000. The capper's armour is 20 % in `s2a` and 40 % in `s2b` and `s2c`; the landing and the throw are identical in all three.
  - Shared part: the capper leaves the hill at 1000, flies in through the v+ doorway at about 3100 and lands in the corridor at 3280 (v 11.7); the grenade launches at 3440 and bursts on the corridor floor at 3750 at (120444, 222149, 110842), local (−0.1, 10.0), 4.2 m behind the capper, then at local (−1.6, 5.8).
  - `s2a` (explosive): 100 damage; the capper dies in the corridor at 3750.
  - `s2b` (impulse): 61 damage (armour left 139); the push takes the capper from 12.7 to 22 m/s along its run; it passes 1.6 m from the flag at about 4000 without grabbing it, leaves through the v− doorway at about 4500 and lands 50 m beyond at 6460, taking 15 fall damage and staying alive.
  - `s2c` (shock): 140 damage (armour left 60) and the capper is overcharged (no grab or return for 1 s); it skis on at 15 m/s, passes 1.27 m from the flag at about 4100 without grabbing it, leaves through the v− doorway and lands below at 6930, taking 21 fall damage and staying alive.
  - Not checked (a grep cannot pin an absence; from the probe): no flag grab in `s2b` and `s2c`, and the flag distances 1.6 m and 1.27 m.
- **Capper armour:** on a light the shock deals at least as much as the explosive (140 against 100), so no single armour lets the explosive kill and the shock spare; the developer chose 20 % for `s2a` and 40 % for `s2b` and `s2c`.
- **`s2d`:** the Clear (team 1 medium, sword, pistol, `disc_launcher_s`, `grenade_launcher_m`, slot 3) is the ego at local (2, 40), (95534, 238924), looking yaw −58, pitch −34, with `impact:rubber`. It taps the arm key at 300 (150 ms), looks yaw −30 level at 1100, and at 1300 jumps, jets 1100 ms and thrusts up 1100 ms. Scene ends 7500.
  - The grenade launches at 860; the rubber patch (2 m radius, 5 s life) bursts at 1020 at (98798, 233598, 111947), local (−1.0, 34.5).
  - The Clear rises to z 127.3 m at 3400, falls onto the patch at 5160 at 17.3 m/s and leaves at 17.4 m/s, 22° up; it crosses the doorway at 6460 at u −1.9, z 112224 (1.45 m over the floor), lands in the corridor at 6700 and stands at local (−2.3, 7.5).

## Checks

Before any capture each trace must hold these lines, exactly as in `payload.sh`; a failure prints `payload: scene <name>: expected '<line>'`.

| scene | line |
|---|---|
| `s2a` | `event fire 0 0 grenade` |
| `s2a` | `event explosion 0 0 grenade 120444 222149 110842` |
| `s2a` | `event damage 0 1 100 explosion` |
| `s2a` | `event death 0 1` |
| `s2b` | `event damage 0 1 61 explosion` |
| `s2b` | `event damage 1 1 15 environment` |
| `s2b` | `agent 1 1 173303 192238 95360 14512 -13370 295 124 0 1000 2 disc_launcher_s 3 grenade 0 0 0 0 0 0 0` (the capper alive below the stand, holding its grenade, not the flag) |
| `s2c` | `event damage 0 1 140 explosion` |
| `s2c` | `event damage 1 1 21 environment` |
| `s2c` | `agent 1 1 163848 197574 94645 7965 -10008 795 39 0 1000 2 disc_launcher_s 3 grenade 0 0 0 0 0 0 0` (the same) |
| `s2d` | `event explosion 0 0 grenade 98798 233598 111947` |
| `s2d` | `agent 0 1 121488 218940 110772 0 0 19 1500 500 2000 3 grenade_launcher_m 3 grenade 0 0 0 0 0 0 0` (the Clear standing in the corridor) |

## Captures

All 1536x1080, config dir `generated/advent/09/config`.

| name | scene | track | recording ms | HUD | raw length |
|---|---|---|---|---|---|
| `c2a_pov` | `s2a` | `pov` | 2300–4300 | `keys` | 2.017 s |
| `c2a_in` | `s2a` | `s2_in` | 2800–4500 | `no` | 1.717 s |
| `c2b_pov` | `s2b` | `pov` | 2300–4300 | `keys` | 2.017 s |
| `c2b_in` | `s2b` | `s2_in` | 2800–4500 | `no` | 1.717 s |
| `c2c_pov` | `s2c` | `pov` | 2300–4300 | `keys` | 2.017 s |
| `c2c_in` | `s2c` | `s2_in` | 2800–4500 | `no` | 1.717 s |
| `c2d_pov` | `s2d` | `s2d_pov` | 0–7000 | `keys` | 5.383 s |
| `c2d_tp` | `s2d` | `s2d_tp` | 0–7000 | `no` | 5.383 s |

`s2_in` is a fixed eye in the stand's open centre at local (3.5, −3.5), 6.2 m over the floor (eye 133956,218473,117000), looking at 124095,218393,111500, fov 70: the view points at local azimuth 120.5° and 29° down; the doorway is 19° right of centre, the burst 16° right, the flag 15° left, and the HoF outside the frame on the left. The capper comes down the corridor toward the camera and leaves on the left after the flag. It serves 2a, 2b and 2c, so those clips differ only in the payload. In the `pov` captures the burst (recording 3740) falls at raw 1440, in the `in` captures at raw 940.

`s2d_tp` is a fixed eye above the hill behind the Clear at local (12, 54), z 132 m (eye 88410,254584,132000), looking down the slope at local (−1, 26), z 117 m, fov 70. `s2d_pov` is the Clear's first person. Both play recording 1500–4900 (the rise and the fall) at double speed and are back at 100 % before the bounce (recording 5150): raw length 5.383 s (planned 1500 + 133 + 1500 + 133 + 2100 ≈ 5370 ms; each 200 ms ramp between 100 and 200 % takes about 141 raw ms). The bounce falls at about raw 3500–3530 and the doorway crossing at about raw 4820–4830; the Clear's shadow is on the corridor floor from about raw 4850.

No framing fallback was applied: the `s2_in` eye is clear of geometry with the doorway in frame, and `s2d_tp` sees into the doorway over the slope.

## Stills

Taken with `ffmpeg -ss` from the capture frames (raw ms). The green shape at the top left of the first-person frames is the HoF's mortar.
- `c2a_pov` 400: the capper in the air over the hill, framed by the v+ doorway down the corridor, with its name tag; the flag on its stand at the right; the F badge not lit.
- `c2a_pov` 640: the capper lower, about to come in through the doorway; the F badge lit.
- `c2a_pov` 1440: the burst lights the corridor red, its glow on the floor behind the capper, which stands in the corridor facing the camera; the kill feed reads bot_heavy, Impact Grenade (Explosive), capper.
- `c2a_in` 300: the capper jetting in at the top of the doorway, the flag on its stand in the foreground.
- `c2a_in` 1000: the burst dome on the corridor floor inside the doorway; the capper, hit and still whole, about 4 m short of the flag.
- `c2a_in` 1400: the aftermath: the corridor empty, the flag on its stand, a few of the capper's pieces near it. The body does not come down in the corridor: it breaks apart from about raw 1020, and its pieces carry past the flag (raw 1060–1300).
- `c2b_in` 1200: the impulse dome (orange) in the corridor; the capper skiing past the flag on its left at the frame's lower left, the flag still on its stand.
- `c2c_in` 1300: the capper, wrapped in the cyan overcharge glow, at the flag on its left side; the flag still on its stand; the shock's trail fading in the corridor.
- `c2d_tp` 1200: the Clear on the ground on the hill, low in the frame, with the magenta rubber patch just ahead of it at the foot of the stand's wall; the doorway in the centre with the flag visible inside.
- `c2d_tp` 3520: the Clear standing on the patch (magenta ring) at the foot of the wall, the jet trail's cyan column beside it.
- `c2d_tp` 4000: the Clear in the air against the stand's wall face, between the magenta patch below and the doorway above, the jet trail's cyan column beside the patch.
- `c2d_pov` 4100: the doorway's outer frame fills most of the view, the corridor, the flag on its stand and the far (v−) doorway beyond it.

# Video 09, point 3: or take a deployable (scenes 3a–3b)

`deploy.sh` runs two scene_replay scenes in `ctf` on `dangerous_crossing_t2`, checks them and writes three captures to `generated/advent/09/`. `DEPLOY_CHECKS_ONLY=1 tools/capture/advent/09/deploy.sh` runs the scenes and checks and stops before the captures. Time rule and local frame as in point 1.

## Scenes

The HoF (team 2 heavy) is the ego. It spawns in the v+ corridor at local (0, 12), (118783, 223192, 110772), with a deployable in place of its grenades (`--arm-item`), looks yaw 150, pitch −30, taps the arm key at 300 (150 ms) and looks level at 900. A deployable is placed 2 m ahead of the placer. The Clear (team 1 medium, sword, pistol, `disc_launcher_s`, `grenade_launcher_m`, slot 3) stands on the hill, yaw −30, and looks level at 0.

- **`s3a` (marker):** the HoF backs off 1500 ms from 1000, strafes right 800 ms from 2500 and turns to yaw 161 at 3300. The Clear starts at local (0, 44), (91070, 239192), and walks forward 3 s from 3500. Scene ends 8500.
  - The marker lands at 860 at (117051, 224192, 110872), local (0, 14), in the doorway.
  - The HoF ends in the side bay at (133418, 222627), local (6.83, −0.96), behind the corner block.
  - The Clear walks from v 44 to v 23.4 at 6500.
  - The mark (from the probe, not checked: today's trace has no mark field): marker 1 marks the Clear from 860 to the end. On every tick from 3300 on, the line from the HoF's eye to the Clear passes through the corner block, and the Clear stays within 3° of the view's centre.
- **`s3b` (protector):** the HoF backs off 1500 ms from 1000 to (129789, 216785), local (0, −0.7), beside the flag. The Clear starts at local (0, 40), (94534, 237192), aims at (129175, 217192, 112000), 1.2 m over the flag's floor, from 3000 and fires at 3500, 4200, 4900 and 5600. Scene ends 8000.
  - The protector lands at 860 at (117051, 224192, 111272), local (0, 14).
  - Each shell is destroyed 230 ms after launch (3740, 4440, 5140, 5840) by the protector's first round, at (109228, 228585, 113796), local (−0.25, 23.0), 9 m outside the doorway. The protector fires 4 rounds per shell, 16 in all (from the probe, not checked); the HoF is untouched.
  - Control run (from the probe, not in `deploy.sh`): the same commands without the tap; all four shells hit the HoF, for 155, 155, 155 and 151.

## Checks

Before any capture each trace must hold these lines, exactly as in `deploy.sh`; a failure prints `deploy: scene <name>: expected '<line>'`.

| scene | line |
|---|---|
| `s3a` | `deployable 1 0 marker 117051 224192 110872 100 0` |
| `s3a` | `agent 0 2 133418 222627 110772 0 0 0 3500 500 4000 4 mortar 1 marker 0 0 0 0 0 0 0` (the HoF at rest in the side bay) |
| `s3a` | `agent 1 1 108889 228821 99926 37 -31 -41 1500 500 2000 3 grenade_launcher_m 4 grenade 0 0 0 0 0 0 0` (the Clear at the end of its walk) |
| `s3b` | `deployable 1 0 protector 117051 224192 111272 1500 0` |
| `s3b` | `event explosion 1 4294967296 launcher_grenade 109228 228585 113796` |
| `s3b` | `event explosion 1 4294967297 launcher_grenade 109228 228585 113796` |
| `s3b` | `event explosion 1 4294967298 launcher_grenade 109228 228585 113796` |
| `s3b` | `event explosion 1 4294967299 launcher_grenade 109228 228585 113796` |
| `s3b` | `agent 0 2 129789 216785 110772 0 0 0 3500 500 4000 4 mortar 0 protector 0 0 0 0 0 0 0` (the HoF beside the flag, full armour and shield) |

## Captures

All 1536x1080, config dir `generated/advent/09/config`.

| name | scene | track | HUD | recording ms | speed spans | raw length |
|---|---|---|---|---|---|---|
| `c3a_pov` | `s3a` | `s3a_pov` | `keys` | 0–6000 | 200 % from rec 1000 (ramp 200), back to 100 % from rec 3300 (ramp 200) | 4.833 s |
| `c3b_pov` | `s3b` | `s3b_pov` | `keys` | 2500–6300 | 25 % from rec 3400 (ramp 100), back to 100 % from rec 3800 (ramp 100) | 4.900 s |
| `c3b_tp` | `s3b` | `s3b_tp` | `no` | 2500–6300 | as `c3b_pov` | 4.900 s |

`s3b_tp` is a fixed eye in the corridor behind the protector at local (2.5, 7), z 115.5 m (124363, 222857, 115500), looking out of the doorway at local (0, 22), z 112.5 m (110122, 228192, 112500), fov 70: the protector sits 10° left of and 18° below the centre, the burst point on the centre line 5° above it. The eye is inside the corridor, under the deck slab's underside at 118.77 m. Framing fallback if the eye sits in geometry or the protector leaves the frame: eye at local (2, 8), z 115 m (123247, 222924, 115000).

Raw times: `c3a_pov` marker down at raw 850, HoF in the bay at about 2180, Clear at v 33 at about 3810 (planned). `s3b` captures (measured in `c3b_tp`): the first shell leaves at raw 1060; the bursts start at about raw 2033 (light from about 1983), 3050, 3750 and 4450. The speed ramps ease along a smoothstep, so these run 50–100 ms later than an average-speed estimate.

`s3b_pov` is not first person: from the HoF's place beside the flag the banner and the pole stand between its eye and the doorway. It is a fixed eye just ahead of the HoF at local (−1.5, 1.5), z 112.6 m (127126, 216643, 112600), clear of pole and banner, looking down the corridor at local (0, 22), z 112.5 m, fov 70; the protector at local (0, 14) sits about 7° right of and 6° below the centre.

## Stills

Taken with `ffmpeg -ss` at raw ms from the captures. `c3b_tp` frames as planned (eye clear of geometry, protector in frame), so the framing fallback is not used.

- `c3a_pov` 1500: looking down the corridor out of the doorway, the first-person mortar in the upper left. The marker stands on the doorway floor at the centre, its orange beam running up the slope to the Clear, who carries its tag (name, health bar, bracket) on the hill.
- `c3a_pov` 3800: the corner block's grey wall fills the centre of the view, the first-person mortar the upper left. The Clear's mark shows on the wall near the centre: its knowledge tag (name "Clear", health bar, bracket) is held through the wall from raw about 2200 to the end of the clip without flicker.
- `c3b_pov` 2300: the doorway framed by the corridor walls with nothing in between; the protector's dome on the doorway floor just right of centre, the first burst a large yellow ball over the slope beyond it, the Clear's tag on its edge.
- `c3b_tp` 2300: the protector in the doorway at the lower left, barrel raised; the first burst a yellow ball outside the doorway between it and the Clear, who stands on the hill with its launcher.
- `c3b_tp` 4550: the same framing; the fourth burst at the same point, the protector's tracer running from its barrel through the burst.

## Lesson

`lesson.json` holds the title card, 14 segments (all splits, no outro, no coda) and the summary.

- Segments: points 1 (segments 1-5, `c1a`-`c1e`), 2 (segments 6-11: `c2a_pov`, `c2a_in`, `c2b_in`, `c2c_in`, `c2d_tp`, `c2d_pov`) and 3 (segments 12-14: `c3a_pov`, `c3b_pov`, `c3b_tp`). Marks: `x2` on segment 10 (1500-3210) and segment 12 (1000-2260); `x0.25` on segment 13 (900-2400). Every raw capture length matched the table above, so no window changed.
- Expected length: 2000 + 1500 + 41131 + 7000 + 4000 - 6 x 300 = 53831 ms.
- Measured length: `lesson: wrote generated/advent/final/09.mp4 (53831 ms)`; ffprobe reports 53.833 s.
- Render, from the main checkout after `chassis.sh`, `payload.sh` and `deploy.sh` have run:

```sh
python3 tools/capture/advent/lesson.py 09
```

Stills extracted with `ffmpeg -ss` from the render (`generated/advent/09/stills/final_*.png`):

| still | render ms | what it shows |
|---|---|---|
| `final_title.png` | 2400 | the title card: "today we learn about / throwables / in unbound" in green |
| `final_seg1.png` | 4400 | segment 1: "1 / 3", "chassis", one bullet "impact: bursts on hit", the note "same arc for all"; the impact grenade's red burst in the doorway |
| `final_seg5.png` | 20500 | segment 5: five bullets down to "ground mine: on touch" and "armed after 3 s", all inside the column |
| `final_seg6.png` | 22500 | segment 6: "2 / 3", "payload", "explosive: damage", the note "capper: 20 % armour"; the capper's pieces inside the red burst |
| `final_seg10.png` | 30000 | segment 10 during its mark: `x2` at the top right, four payload bullets, "lasts 5 s"; the rubber patch magenta on the slope |
| `final_seg12a.png` | 36532 | segment 12 during its mark: `x2`, "3 / 3", "or a deployable", "marker: spots enemies", the marker's beam running to the Clear |
| `final_seg12b.png` | 38532 | segment 12 after its mark: the corner block's wall fills the view and the Clear's tag (name, bar, bracket) shows on it |
| `final_seg13.png` | 40448 | segment 13 during its mark: `x0.25` at the top right, both deployable bullets, "shells, discs, grenades"; the protector in the doorway before the first shell |
| `final_seg14.png` | 42648 | segment 14: the protector at the lower centre and shell tracers over the slope; no burst ball is in frame at this instant |
| `final_summary.png` | 46431 | the summary: "throwables in Unbound", three rows inside the margins |

Notes on the stills: `final_seg14.png` was taken 1300 ms into the segment and a second still at render 42100 shows the same framing; neither frame shows a burst ball outside the doorway, only shell tracers, so the burst frame the plan asks for was not found; a still at the burst times (raw 3050, 3750, 4450 in `c3b_tp`) is open. Issues 26-12-14-09, -10 and -11 still apply to `c3a_pov`, `c2d_tp` and `c2c_in`.
