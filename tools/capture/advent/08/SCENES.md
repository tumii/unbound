# Video 08, point 1: throw and place (scenes 1a–1d)

`throw.sh` runs four scene_replay scenes in `ctf` on `dangerous_crossing_t1`, checks them and writes seven captures to `generated/advent/08/` (helpers in `scene_lib.sh`; `scene08_map` selects another map for later points). `THROW_CHECKS_ONLY=1 tools/capture/advent/08/throw.sh` runs the scenes and checks and stops before the captures.

## Time rule

`--do` times are scene ms. In `ctf` the trace starts after the pre-roll: its first `tick` line reads 3020000000, and trace block k (the k-th `tick` line, from 0) is the world after scene tick k, scene time 10·(k+1) ms, `tick` value (3010 + 10·(k+1)) ms. Captures (`--capture-from/to`) and track keys take recording ms = scene ms − 10. "At P" below is scene time P.

## Scenes

The Clear is a team-2 medium with sword, pistol, `disc_launcher_s` and `grenade_launcher_m`, sticky explosive grenades, slot 3 (the launcher) in hand. The map's team-1 flag stand is at (−168800, −163656), z 119486, inside the team-1 flag building, whose lower tunnel runs along the building's axis (−0.8732, 0.4873).

- **`s1a`:** the Clear stands 26 m out along −axis and 10 m to the side, aims at the −axis lower door and fires the launcher at 500, 1000, 1500 and 2000; the rounds bank off the tunnel wall and burst at 1740, 2260, 2800 and 3300. The heavy "HoF" (team 1, 10 % armour) on the stand takes 155, 155 and 141, backs out from 2400 and rests at (−174356, −159926) from 3500; the fourth burst misses it. The Clear taps the arm key at 500, during the first launcher shot; the sticky leaves at 1060 between launcher shots 1 and 2 with `grenade_launcher_m` still current and bursts at 3500 beside the −axis lower door (projectile ids: launcher rounds 0, 1, 3, 4, sticky 2).
- **`s1b`:** the Clear stands 34 m out along +axis and 9 m to the side of it (spawn (−202874, −154947), look −9.90, 2), 4 m further out and 1.5 m further right than before, and holds the arm key from 200 to 3000. The HoF (armour 4 %, 140) starts on the stand; the spammer "spam" fires 1a's salvo from 1a's Clear spot, and the HoF backs out at 2400 for 700 ms to 1a's retreat point. The sticky leaves at 3070, hits the HoF at 3750 (1 projectile damage), sticks to it and bursts at 5750 for 188 damage, killing it. At release 3000 or 3200, yaw −9.90 kills at pitches 1 to 4 and yaw −9.40 at 1 to 3; pitches 5 to 14 fly over the HoF. The HoF on the stand is hidden from the Clear's spot (static line-of-sight count 0 of 5, retreat point 5 of 5); that count missed its sanity row (it saw 1 of 5 points of the former 1b heavy that the old capture shows), so it is confirmed by the `c1b_pov` stills below.
- **`s1c`:** team 1 on the team-1 bridge, all facing along the deck (yaw 54.64, pitch −30): a light with a ground mine taps at 300, the medium "mark" with the marker at 800, the heavy "prot" with the protector at 1300. They land at 860, 1360 and 1860, each 2 m ahead of its owner on the deck; the mine arms before 4000.
- **`s1d`:** a team-2 light carrying the team-1 flag, 7 m inside the +axis upper door, taps the arm key at 300; the flag is thrown at 860 and rests on the slope at (−188190, −125507, 106810) from 4280.

## Checks

Before any capture each trace must hold these lines, exactly as in `throw.sh`; a failure prints `throw: scene <name>: expected '<line>'`.

| scene | line |
|---|---|
| `s1a` | `event damage 0 1 141 explosion` |
| `s1a` | `event explosion 0 3 launcher_grenade -168718 -163770 119526` |
| `s1a` | `event explosion 0 2 grenade -156063 -166793 120942` |
| `s1a` | `agent 0 2 -150545 -184680 117442 -7 48 -38 1500 500 2000 3 grenade_launcher_m 3 grenade 0 0 0 0 0 0 0` |
| `s1a` | `agent 1 1 -174356 -159926 119486 0 0 -32 350 49 4000 4 mortar 5 grenade 0 0 0 0 0 0 0` |
| `s1b` | `event fire 0 0 grenade` |
| `s1b` | `agent 1 1 -174356 -159926 119486 0 0 -32 140 49 4000 4 mortar 5 grenade 0 0 0 0 0 0 0` (the HoF at rest at the retreat point before the burst) |
| `s1b` | `event damage 0 1 1 projectile` |
| `s1b` | `event damage 0 1 188 explosion` |
| `s1b` | `event death 0 1` |
| `s1b` | `event explosion 0 0 grenade -174758 -159444 120677` |
| `s1c` | `deployable 1 0 mine -116213 -104845 100013 1 1` |
| `s1c` | `deployable 2 1 marker -113898 -101583 100063 100 0` |
| `s1c` | `deployable 3 2 protector -111583 -98321 100463 1500 0` |
| `s1d` | `event flag thrown 0 1 2` |
| `s1d` | `flag 0 1 dropped 0 -188190 -125507 106810` |

All four scenes and sixteen checks pass (`THROW_CHECKS_ONLY=1`).

## Captures and measured raw lengths (ffprobe)

All use config dir `generated/advent/08/config` (default bindings), 1536x1080. From–to are recording ms.

| name | scene | track | from–to | HUD | raw length |
|---|---|---|---|---|---|
| `c1a_pov` | `s1a` | `pov` | 300–2400 | `keys` | 2117 ms |
| `c1a_tp` | `s1a` | `s1a_tp` | 300–2400 | `keys` | 2117 ms |
| `c1a_in` | `s1a` | `s1a_in` | 0–3800 | `no` | 3817 ms |
| `c1b_pov` | `s1b` | `s1b_pov` | 0–6400 | `keys` | about 5350 ms (5334 computed, not measured) |
| `c1c` | `s1c` | `s1c` | 0–2600 | `no` | 2617 ms |
| `c1d_pov` | `s1d` | `pov` | 0–1800 | `keys` | about 1800 ms (not measured) |
| `c1d_tp` | `s1d` | `s1d_tp` | 0–4500 | `no` | 4517 |

## Cameras

- **`pov`:** agent 0 in first person.
- **`s1a_tp`:** follow agent 0, eye 1.2 m right, 3.5 m behind, 2.2 m up, looking 6 m ahead and 1.5 m up (the lower door).
- **`s1a_in`:** a fixed eye inside the lower tunnel, 12 m along +axis on its centre line (2.4 m inside the +axis door), 2.8 m over the floor, looking at the stand.
- **`s1b_pov`:** agent 0 in first person; 200 % speed through the sticky's fuse (recording 3300 to 5500, see the speed spans).
- **`s1c`:** a fixed eye 26 m along the deck, 4 m to its left and 3 m up, looking back at the three suits.
- **`s1d_tp`:** a fixed eye 34 m north of the flag's landing and 40 m over the ground, looking south up the slope at the upper door (the door in the upper part of the frame, the landing in the lower part).

Framing fallbacks (only when a still shows the fault):
- `c1a_tp` shows the Clear under the key caps: lower its look point's `up` from 1500 to 500.
- `c1d_tp`'s landing hidden behind the slope: eye z 155000, look point z 128000.
- `c1a_in` shows the camera outside the tunnel: eye (−177107, −158404, 122300).

Framing fallbacks applied: s1d_tp eye z 155000 and look z 128000 (door clipped at the top edge with the base geometry).

## Speed spans (`c1b_pov`, raw ms, computed; ramps at their average speed)

| raw span | recording span | speed |
|---|---|---|
| 0–3300 | 0–3300 | 100 % |
| 3300–3367 | 3300–3400 | ramp to 200 % |
| 3367–4367 | 3400–5400 | 200 % |
| 4367–4434 | 5400–5500 | ramp to 100 % |
| 4434–5334 | 5500–6400 | 100 % |

The release (recording 2990) falls at raw 2990, the hit (3740) at raw 3537, the kill (5740) at raw 4733.

## F badge

The lit F badge in the `weapons` element's arm row, as a pixel rectangle `x,y,w,h` in the 1536x1080 frame, for L-08-asm's `boxes`: `1324,1038,22,20` including the anti-aliased rim (white core `1325,1039,20,18`), equal in `c1a_pov` at raw 2350 and `c1b_pov` at raw 2000.

## Stills

| capture | raw ms | shows | verdict |
|---|---|---|---|
| `c1a_pov` | 300 | FIRE and F lit together, the frame gray except the F badge | not taken (no display in the coder sandbox) |
| `c1a_pov` | 900 | the sticky leaving while the launcher stays in hand, the frame in colour | not taken |
| `c1a_tp` | 300 | the same gray-out in third person | not taken |
| `c1a_in` | 1740 | a burst at the stand with the heavy on it | holds |
| `c1a_in` | 3750 | the heavy stopped nearer the camera, the stand empty (at raw 3500 the fourth burst's dome still covers it) | holds |
| `c1b_pov` | 400 | the frame gray except the F badge | not taken |
| `c1b_pov` | 1500 | F held, no heavy visible through the +axis lower door | holds |
| `c1b_pov` | 2950 | the HoF visible in or at the door, F still lit | not taken |
| `c1b_pov` | 4733 | the burst on the HoF | not taken |
| `c1c` | 2400 | three suits and three placed deployables on the deck | holds |
| `c1d_pov` | 1600 | the flag cloth below the crosshair (the pole foot passes at about 1000) | not taken |
| `c1d_tp` | 200 | the upper door in the upper part of the frame and the slope below it | holds |
| `c1d_tp` | 2000 | the flag in the air between the door and the camera | holds |
| `c1d_tp` | 4400 | the flag lying on the slope in the lower part of the frame | holds |

In every third-person still the named suit is in frame and not hidden by the key caps.

# Point 2 and 3c: grab and return (scenes 2a–2c), the rail on the arm (scene 3c)

`flag.sh` builds them; `FLAG_CHECKS_ONLY=1` stops after the checks. The time rule above holds.

## Scenes

Agent 0 in every scene is a team-2 medium on its default loadout (`disc_launcher_m` in hand) at (−195620, −128470), `look:21.74,0@0`, `move:f:2500@4300` (`s2a` alone adds `look:12.74,-30@4000`: the heading 9° right of the flag, the view pitched 30° down, so the flag stands about 9° left of centre; the 12° look left the flag high on the left with no claw in frame), with `--shield 0` (shield 0, regen gate closed from placement) and low armour. Agent 1, "thr", is s1d's flag thrower: it throws the team-1 flag at 860, and the flag rests on the slope at (−188190, −125507, 106810).

| scene | medium | agent 2 | what happens |
|---|---|---|---|
| `s2a` | `--armor 20`: armour 300 | none | the arm grabs the flag at 5230 (trace tick 8240); shield 0 until regen starts |
| `s2b` | `--armor 20` | "def", team-1 light (`loadout=1`, disc launcher) at (−190967, −145313) | one disc at 5450 kills at 5600 (27 projectile + 292 explosion); the flag rests at (−187109, −123944, 107131) from 5620; def walks onto it and returns it at 8430 |
| `s2c` | `--armor 20` | "run", team-1 light carrying the team-2 flag, from (−185412, −105700), revolver in hand | five rounds from 5450, 300 ms apart, kill at 6660 (four of 64, one of 49); the flag rests at (−178581, −122199, 107606); run steps onto it and it stays `dropped`; run throws the team-2 flag at 8220, and the team-1 flag goes home on that tick; regrab at 9680 |
| `s3c` | `--armor 30`: armour 450 | "rail", team-1 light with the railgun on its arm, at (−190967, −145313) | slug 1 at 5450 deals 279 (armour 176); slug 2 at 7050 kills at 7060; the flag rests at (−176333, −121631, 107982) from 7080; rail walks within 0.06 m of it at 11150, and it stays `dropped` |

## Checks

Exact trace lines (`scene08_expect_trace`):

| scene | line |
|---|---|
| `s2a` | `agent 0 2 -195620 -128470 110455 38 -31 -46 300 0 2000 3 disc_launcher_m 4 grenade 0 0 0 0 0 0 0` (at 4000: shield 0 after 4 s, the gate closed at placement) |
| `s2a` | `event flag grabbed 0 1 2` |
| `s2b` | `event damage 2 0 292 explosion` |
| `s2b` | `event death 2 0` |
| `s2b` | `flag 0 1 dropped 0 -187109 -123944 107131` |
| `s2b` | `event flag returned 2 1 1` |
| `s2c` | `agent 0 2 -179877 -122395 107420 8104 1121 1138 49 0 2000 3 disc_launcher_m 1 flag 0 0 0 0 0 0 0` (at 6500) |
| `s2c` | `event damage 2 0 49 projectile` |
| `s2c` | `flag 0 1 dropped 0 -178581 -122199 107606` |
| `s2c` | `event flag thrown 2 2 1` |
| `s2c` | `flag 1 2 dropped 0 -175283 -124536 106775` |
| `s2c` | `event flag grabbed 2 2 1` (the runner takes the team-2 flag again) |
| `s3c` | `agent 0 2 -187842 -124238 107361 7394 4100 -1915 176 0 2000 3 disc_launcher_m 1 flag 0 0 0 0 0 0 0` (at 5500) |
| `s3c` | `event damage 2 0 176 projectile` |
| `s3c` | `flag 0 1 dropped 0 -176333 -121631 107982` |

Negative check: `s3c`'s trace has no line starting `event flag grabbed 2 `; otherwise `flag: scene s3c: unexpected grab`.

## Captures and raw lengths

All 1536x1080, config `config`.

| name | scene | track | rec ms | HUD | expected raw | measured raw | key moments (raw ms) |
|---|---|---|---|---|---|---|---|
| `c2a_pov` | `s2a` | `s2a_pov` | 4000–6200 | `keys` | 2634 | 2667 | grab 1407 |
| `c2a_tp` | `s2a` | `s2a_tp` | 4000–6200 | `keys` | 2634 | 2667 | grab 1407 |
| `c2b` | `s2b` | `s2b` | 5300–8700 | `no` | 3400 | 3417 | kill 290, return 3120 |
| `c2c` | `s2c` | `s2c` | 5300–9900 | `no` | 4600 | 4617 | kill 1350, throw 2910, regrab 4370 |
| `c3c_pov` | `s3c` | `s3c_pov` | 5300–7400 | `keys` | 2100 | 2117 | slug 1 150, slug 2 1750 |
| `c3c` | `s3c` | `s3c` | 5300–11400 | `no` | 4466 | 4483 | kill 1750, walk-over 4206 |

## Speed spans (raw ms, computed; ramps at their average speed)

`c2a_pov` and `c2a_tp`:

| raw | recording | speed |
|---|---|---|
| 0–940 | 4000–4940 | 100 % |
| 940–1207 | 4940–5140 | ramp to 50 % |
| 1207–1807 | 5140–5440 | 50 % |
| 1807–2074 | 5440–5640 | ramp to 100 % |
| 2074–2634 | 5640–6200 | 100 % |

`c3c`:

| raw | recording | speed |
|---|---|---|
| 0–2100 | 5300–7400 | 100 % |
| 2100–2233 | 7400–7600 | ramp to 200 % |
| 2233–3733 | 7600–10600 | 200 % |
| 3733–3866 | 10600–10800 | ramp to 100 % |
| 3866–4466 | 10800–11400 | 100 % |

## Pointer rows

Pixel rectangles `x,y,w,h` in the 1536x1080 frame, the row's lit label box with its anti-aliased rim, for L-08-asm:
- flag row (`c2a_pov` at raw 1800): `1344,1028,182,36`; the flag row is not lit there (the lit box stays on row 3).
- rail row (`c3c_pov` at raw 400): `1344,1028,182,36`.

## Stills

| capture | raw ms | should show | verdict |
|---|---|---|---|
| `c2a_pov` | 700 | the flag lying ahead on the slope | holds weakly: the flag cloth is mostly behind the first-person launcher |
| `c2a_pov` | 1300 | the arm's claw reaching for the flag in the frame (inside the x0.5 span) | no claw with either look: the utility arm stays raised overhead at the grab and never reaches down to the flag (arm reach, outside this scene); fallback look `12.74,-30@4000` kept for the closer approach |
| `c2a_pov` | 1800 | the weapons element showing the flag row | holds (the row is not lit) |
| `c2a_tp` | 1407 | the medium in profile, the suit not hidden by the key caps | the arm raised overhead, not reaching the flag; flag picked up |
| `c2b` | 290 | the disc burst on the medium, the defender in frame | holds |
| `c2b` | 3000 | the defender beside the flag on the ground | holds |
| `c2c` | 1450 | the medium falling, the runner in frame | holds |
| `c2c` | 3200 | the thrown flag in flight or on the ground beside the runner | holds |
| `c3c_pov` | 400 | the railgun row in the weapons element, the medium ahead | holds |
| `c3c` | 1600 | the rail light in the right part of the frame, the medium in the left part, both clear of the building | holds |
| `c3c` | 4206 | the light standing over the flag on the ground | holds |

## Camera of `c3c`

`s3c.track.ubd`: `pose @0 eye -205768,-119804,132000 at -183650,-133472,108000 fov 70`. The eye sits 26 m north-west of the midpoint of the shooter–drop line, along its perpendicular, about 10 m over the ground, on the side away from the team-1 building; the building lies behind the shooter as background. The fov is horizontal: at 1536x1080 the half-angles are 35° and 26.2°. The shooter is about 28.2° right of centre (x about 1356), the drop about 28.2° left (x about 180); the light walks from right to left.

Fallback for this eye, should the shooter or the drop be cut at an edge: move the eye 6 m further out to (−210872, −116650), z 132000; if that puts it in terrain, z 140000.

Fallbacks applied:
- `s2b`: subject cut at the frame edge (the track fov is horizontal, so at fov 70 the half-angle is 35°, not 44.9°): eye moved 6 m back along the look line to (−167000, −134600, 115000); look point unchanged.
- `s3c`: replaced by the planner's revised geometry (the slab hid the shooter after both fallbacks).

# Point 3a and 3b: the arm key selects a light weapon, ballistic guidance (scenes 3a, 3b)

`weapon.sh` builds them; `WEAPON_CHECKS_ONLY=1` stops after the checks. The time rule above holds. The raw lengths and stills below are measured on the captures of the first shoot, except `c3b_pov`, whose end moved afterwards (see the captures table).

## Scenes

- `s3a` (ctf, team 1 CORE and team 2 DEEP; MERC is not shown, as every team mode has two teams): six suits stand 4 m apart on the team-1 bridge deck at P(30), P(34), ..., P(50), facing the deck's right normal (yaw −35.36°, pitch +3°), each with a different small weapon on its arm. The ego light (agent 0) taps the arm key at 300 (`throw_hold` and `switch:5`), so the F badge lights and `chaingun_s` is current, and fires it from 900.

| agent | suit | team | arm weapon | fire input | fired |
|---|---|---|---|---|---|
| 0 (ego) | light | 1 | `chaingun_s` | `fire_hold:4000@900` | `bullet_light` |
| 1 | medium | 2 | `disc_launcher_s` | `fire` taps from 750, step 700 | `disc` |
| 2 | heavy | 1 | `shuriken_launcher_s` | taps from 900 | `disc` |
| 3 | light | 2 | `impaler_s` | `fire_hold:4000@1050` | `bolt` |
| 4 | medium | 1 | `imploder_s` | `fire_hold:4000@1200` | `bolt` |
| 5 | heavy | 2 | `grenade_launcher_s` | taps from 1350 | `launcher_grenade` |

- `s3b` (ctf): the team-2 medium on the deck selects the arm's `grenade_launcher_s` at 0, switches the laser on at 300 and fires at 1700, 3900, 6100 and 8300. The first three shots (pitch −3.57, −2.14, −1.79) reach and touch down on their laser marks at 29.5, 49.3 and 59.1 m; the fourth (pitch 1.40) is out of reach, the crosshair shows the X, and the grenade bursts in the air 35.1 m short of the mark.

## Checks

Exact trace lines (`scene08_expect_trace`):

| scene | line |
|---|---|
| `s3a` | `agent 0 1 -104642 -88532 99963 0 0 0 500 500 1000 5 chaingun_s 3 weapon 0 0 0 0 0 0 0` |
| `s3b` | `event explosion 0 0 launcher_grenade -98239 -80091 100003` |
| `s3b` | `event explosion 0 1 launcher_grenade -108194 -93871 100003` |
| `s3b` | `event explosion 0 2 launcher_grenade -114744 -103059 100003` |
| `s3b` | `event explosion 0 3 launcher_grenade -131265 -125994 110044` |

Pattern checks on `s3a.trace`: `^event fire <i> [0-9]+ <body>$` for each agent (bodies `bullet_light`, `disc`, `disc`, `bolt`, `bolt`, `launcher_grenade`), otherwise `weapon: scene s3a: no <body> fire by agent <i>`. Negative check: no line starting `event damage `, otherwise `weapon: scene s3a: unexpected damage`.

## Captures and raw lengths

All 1536x1080, config `config`. Measured raw lengths from the first shoot; `c3b_pov` is to be re-measured after its end moved.

| name | scene | track | rec ms | HUD | expected raw | measured raw | key moments (raw ms) |
|---|---|---|---|---|---|---|---|
| `c3a_pov` | `s3a` | `pov` | 0–2500 | `keys` | 2500 | 2516 | F badge unlit at raw 100 and 250, lit from about 350 through the whole capture (the arm slot's selection keeps the cap lit after the 150 ms hold); `chaingun_s` current from 300, first round 1140 |
| `c3a` | `s3a` | `s3a` | 500–4500 | `no` | 4000 | 4016 | |
| `c3b_pov` | `s3b` | `s3b_pov` | 400–11000 | `keys` | 8386 | 8416 (the air burst shows from about raw 7740, peaks at 7950, fades by 8200) | low fire 874, touchdown 1304; mid fire 2358, touchdown 3088; high fire 3942, touchdown 4822; X look 4942, fire 5676, air burst from 7740, peak 7950 |

## Speed spans (`c3b_pov`, recording ms; ramps at their average speed)

| recording | speed |
|---|---|
| 400–700 | 100 % |
| 700–800 | ramp to 200 % |
| 800–1500 | 200 % |
| 1500–1600 | ramp to 100 % |
| 1600–2300 | 100 % |
| 2300–2400 | ramp to 200 % |
| 2400–3700 | 200 % |
| 3700–3800 | ramp to 100 % |
| 3800–4700 | 100 % |
| 4700–4800 | ramp to 200 % |
| 4800–5900 | 200 % |
| 5900–6000 | ramp to 100 % |
| 6000–7100 | 100 % |
| 7100–7200 | ramp to 200 % |
| 7200–8000 | 200 % |
| 8000–8100 | ramp to 100 % |
| 8100–11000 | 100 % |

## F badge

`c3a_pov`'s F badge rectangle is `1324,1038,22,20`, as measured in `c1a_pov`; re-checked on `c3a_pov` at raw 350 and `c3b_pov` at raw 900 and 5200: holds. The badge is lit from about raw 350 through the whole of both captures.

## Camera of `c3a`

`s3a.track.ubd`: a 4 s move from P(18) to P(42) along the deck, the eye 4 m left of the deck line and 3 m over the deck, looking at a point 1 m right of the line, 12 m ahead (view axis 22.6° right of the deck, pitched −10.9°). Fov 70 is horizontal (half-angles 35° and 26.2°).

Fallbacks (apply only if the still shows the fault):
- near suits cut at the right edge: both look points 2 m further right (3 m right of the line);
- the eye inside a bridge railing: both eyes 6 m left of the line (E(s) = P(s) + 6 L), z kept.

Fallbacks applied: none needed (no suit cut at the right edge at raw 800 and 3200; the camera is never inside a railing).

## Stills

Verdicts for `c3a_pov` and `c3a` are from the first shoot; `c3b_pov` from the shoot ending at rec 11000.

| capture | raw ms | should show | verdict |
|---|---|---|---|
| `c3a_pov` | 350 | the F badge lit at `1324,1038,22,20`, the arm row current | holds |
| `c3a_pov` | 1800 | FIRE lit and the tracers reaching the crosshair from the top; the chaingun itself is not in view in first person (it rides the over-shoulder arm) | differs: the chaingun is not visible in first person |
| `c3a` | 800 | at least four suits in frame, firing to the right | holds |
| `c3a` | 3200 | the last two suits in frame, firing | holds |
| `c3b_pov` | 900 | the laser beam on the deck, the crosshair tilted below centre | holds |
| `c3b_pov` | 1304 | the grenade at the beam's end on the deck | holds |
| `c3b_pov` | 5200 | the X in place of the crosshair's centre tick | holds |
| `c3b_pov` | 7950 | the burst in the air short of the laser's end | holds: an orange ball above the X, the laser's end on the deck beyond it |

# Point 4 and the design note (ubd_tutorial)

Scenes run in ctf on `ubd_tutorial` (`grapple.sh`: `s4`, `s4_miss`; `notes.sh`: `sn_b`, `sn_d`). The time rule above holds: trace tick = scene ms + 3010, recording ms = scene ms - 10.

## Scenes

- `s4`: a light on pillar D holds the arm key (grapple) from 200 to 2000, aimed 4 degrees beside the leg-E orb until 1100 (aim help: red X), then on the orb (aim help: orb). The cast leaves at 2010 and attaches at 2520. The light walks forward from 2800, swings north and peaks at 4860; a tap at 4900 cuts the rope (idle at 4910); it lands on the East roof at 6490 and rests at (147429, -5246, 36000).
- `s4_miss`: check scene only, the first aim cast at 200: no attach, the light stays on D's centre.
- `sn_b`: a light on pillar A throws an impulse grenade under its feet at 0, jumps and jets west from 350; burst at 630, apex 126.1 m at 5180, passes over B's catch tube (top 70 m) at about 7400.
- `sn_d`: a light on C's east edge throws a rubber grenade onto pad 1 at 0; burst at 1650, bounce on the pad at 3900, peak 38.3 m at 6660, rest on pillar D from 10510.

## Checks

Exact trace lines (`scene08_expect_trace`):
- `s4`: `agent 0 1 147429 -5246 36000 0 0 39 496 500 1000 2 disc_launcher_s 2 grapple 0 0 0 0 0 0 0` (the rest on the roof; only when the rope was cut and the light landed);
- `sn_b`: `event explosion 0 0 grenade 157728 70133 36070` and the light at 5990 over B (80687, 63950, 122829);
- `sn_d`: `event explosion 0 0 grenade 81604 -69218 2220` and the rest on D (160915, -70000, 36000).

Last-line check: the last `agent 0 ` line of `s4_miss.trace` is `agent 0 1 158000 -70000 36000 0 0 0 500 500 1000 2 disc_launcher_s 2 grapple 0 0 0 0 0 0 0` (one shot spent, still standing on D).

## Captures and raw lengths

Config `config`. Expected raw lengths are computed from the speed keys (each 100 ms ramp at its average speed); measured raw lengths are to be filled in after the shoot.

| name | scene | track | rec ms | HUD | size | expected raw (computed) | measured raw | key moments (raw ms, computed) |
|---|---|---|---|---|---|---|---|---|
| `c4_pov` | `s4` | `s4_pov` | 0-5950 | `keys` | 1536x1080 | 4984 | 5000 | F badge lit 190-1990; cast 2000, attach 2510; peak about 3814; F lit again 3924-4074, rope cut 3934; ends while falling toward the roof, before the roof's "E" sign (the landing is in `c4_tp`) |
| `c4_tp` | `s4` | `s4_tp` | 1500-7000 | `no` | 1536x1080 | 4534 | 4550 | the `c4_pov` moments minus 1500, cast at 500, landing 4014 |
| `cn_b` | `sn_b` | `sn_b` | 0-8900 | `no` | 1920x1080 | 4967 | 4983 | burst 620; apex about 3152; over B about 4300 |
| `cn_d` | `sn_d` | `sn_d` | 0-9900 | `no` | 1920x1080 | 5467 | 5483 | burst about 1340; bounce 2467; apex about 4392 |

## Speed spans (recording ms, computed; ramps at their average speed)

| capture | recording | speed |
|---|---|---|
| `c4_pov`, `c4_tp` | 2600-2700 | ramp to 200 % |
| | 2700-4500 | 200 % (raw 2667-3567) |
| | 4500-4600 | ramp to 100 % |
| `cn_b`, `cn_d` | 1000-1100 | ramp to 200 % |
| | 1100-end | 200 % (raw from 1067) |

## F badge

`c4_pov`'s F badge rectangle is `1324,1038,22,20`, as for points 1 and 3; confirmed lit from raw 190 to 1990 and from 3924 to 4074.

## Stills

Verdicts from the third shoot (`c4_pov` unchanged since the second). Fallbacks applied:
- no aim help in `c4_pov`: replay captures draw no aim help (no red pixels at raw 300, 600, 1100, 1500 and 1990: no X, no orb marker); the capture is kept;
- `c4_tp`: the round-1 eye `213000,-40000,50000` (61 m; the light measured 31 px tall at 1500; a 48 m eye was tried and dropped);
- `cn_b` and `cn_d`: the follow eyes `14000,-10000,5000` (the plan's fallback) and the first eyes sat on the closed side of the stopper rings and were pushed against pillar A's stopper wall, pillar D's side and C's wall; both are replaced by the eyes under "Cameras of `cn_b` and `cn_d`" below;
- `c4_pov` ends at rec 5950: from about raw 5100 the eye passed through the roof's "E" sign, so it cannot show the landing; `c4_tp` shows the landing.

| capture | raw ms | should show | verdict |
|---|---|---|---|
| `c4_pov` | 600 | the F badge lit; the aim line ends in a red X beside the orb | F badge lit at 1324,1038,22,20; orb right of the crosshair; no aim help (fallback 1) |
| `c4_pov` | 1500 | the aim line ends in the orb | orb under the crosshair; no aim help (fallback 1) |
| `c4_pov` | 3200 | the rope attached to the orb, the view swinging (the walk starts at raw about 2733) | holds: rope on the orb, view swinging, W lit |
| `c4_pov` | 4900 | falling toward the roof, no rope | holds: mid-fall after the cut, rope gone, sky only; the clip ends before the landing, which `c4_tp` shows |
| `c4_tp` | 1500 | the light on its rope below the orb, pillar D and the roof edge in frame | holds: light about 31 px on its rope below the orb; pillar D and the roof in frame |
| `c4_tp` | 2500 | the light off the rope over the roof | holds: light off the rope heading for the roof; low contrast against the sky |
| `cn_b` | 620 | the burst under the light's feet on pillar A | holds: the burst on A's top under the light's feet |
| `cn_b` | 4300 | the light high over B's tube, the tube's top rim in frame (computed at h -16.5, v -16.2 degrees from the view axis; the tube's foot is out of frame) | holds: light high over B's tube, the tube in frame below |
| `cn_d` | 1340 | the burst on pad 1 | differs: the light falls from C toward the pad; the pad and its burst are out of frame |
| `cn_d` | 2467 | the light's feet on the pad (measured) | holds: light on the pad at the bounce |
| `cn_d` | 5400 | the light over or on pillar D | holds: light standing on D's top |

## Cameras of `cn_b` and `cn_d`

A follow eye is (right, forward, up) in the light's view-yaw frame (yaw 180 in `sn_b`, 0 in `sn_d`), clipped against the map.
- `sn_b.track.ubd`: eye `-30000,0,20000` (30 m south of the westbound light, 20 m above its feet), at `0,15000,-10000`. A's stopper ring is closed to the north, east and west and open to the south, so the eye stays on the open side; the tube on B is seen from its open east side.
- `sn_d.track.ubd`: eye `-20000,-10000,10000` (20 m north of the eastbound light, 10 m behind it, 10 m up), at `0,0,900`. C's and D's rings are closed to the south; the eye stays north of them.

Computed by a throwaway python check (not committed) over the trace and `maps/ubd_tutorial_source/ubd_tutorial.json`'s boxes, frustums and sphere, at every 100 ms of the captured span: the segment from the eye to the light's centre and to the look point, sampled every 1/80 of its length, against every structure.
- `cn_b` (rec 0-8900): no structure nearer than 0.9 m anywhere on the segments, which is the light's own centre height over its support (the segment's end), so nothing is in the way; the light is at least 69 px tall at 1920x1080 and stays within 0.76 of the half-angles (35 and 21.5 degrees); the segment stays at least 36 m over the terrain.
- `cn_d` (rec 0-9900): the same minimum of 0.9 m; at least 102 px; the light is at the view centre; the segment stays at least 1.25 m over the terrain.
- For comparison, the previous eye `14000,-10000,5000` with `at 0,10000,0` computes to -0.23 m (inside a structure) at rec 800 for `sn_b`.

# Coda: the grapple tows the thrown flag

`coda.sh` runs one scene in `ctf` on `dangerous_crossing_t1`, checks it and writes two captures to `generated/advent/08/`. `CODA_CHECKS_ONLY=1 tools/capture/advent/08/coda.sh` stops after the checks. The time rule of point 1 holds: trace tick = scene ms + 3010, recording ms = scene ms - 10, raw = scene - 310.

## Scene

- `s_coda`: a team-2 light (ego, grapple on the arm) stands on top of the team-1 flag building at (-168375, -163277, 151500), facing yaw 125. Agent 1, a team-2 light named `thrower` carrying the team-1 flag in the +axis upper door, taps the arm key at 300 and throws the flag at 860 (it would rest at (-188190, -125507, 106810)). The ego jumps at 500 with forward, jet and lift, presses the arm key at 740, turns its view down at the flag at 1150 (`look:138.08,-74.16`), casts at 1240 and hooks the flag in the air at 1410, 14.3 m away. The rope tows the flag; the ego lands on the slope at 4260 (66 environment damage), the flag comes down at about 4500, and both creep while the rope pulls (the ego at 0.1 m/s from 5250). At 7000 the flag is 36.4 m from its untowed rest.

## Checks

Exact trace lines (`scene08_expect_trace`, otherwise `coda: scene s_coda: expected '<line>'`):

| line | meaning |
|---|---|
| `event flag thrown 1 1 2` | agent 1 (team 2) throws the team-1 flag |
| `event damage 0 0 66 environment` | the ego's landing on the slope |
| `agent 0 2 -203137 -110640 121156 13 -38 -186 434 500 1000 2 disc_launcher_s 2 grapple 0 0 0 0 0 0 0` | the ego at the last tick |
| `flag 0 1 flying 0 -211125 -111546 131441` | the towed flag at the last tick |

The last two lines occur once, at the final tick; both still creep while the rope pulls, so there is no resting line. No flag phase is checked after 4500 (it alternates every tick). `CODA_CHECKS_ONLY=1 coda.sh` exited 0 with all four lines.

## Captures and raw lengths

Config `config`, HUD `no`, 1920x1080, recording 300-5300.

| name | scene | track | expected raw | measured raw |
|---|---|---|---|---|
| `c_coda_pov` | `s_coda` | `pov` | 5000 | 5016 (301 frames at 60 fps) |
| `c_coda_tp` | `s_coda` | `s_coda_tp` | 5000 | 5016 (301 frames at 60 fps) |

Key moments (raw ms): 190 the jump; 550 the flag leaves the door; 840 the view turns down at the flag; 930 the cast; 1100 the hook on the flag; 3950 the ego hits the slope; 4190 the flag comes down; from about 4940 both nearly still.

`s_coda_tp.track.ubd`: `look_at @0 0 eye -148600,-111000,150000 fov 70`, a fixed eye 45-55 m right of the flight line and about 46 m over the ground below it, aimed at the ego's centre; the ego stays 48.4-64.4 m from the eye and the flag within 17 degrees of the view axis.

## Stills

Viewed at 1920x1080; each row says what it shows and the verdict.

| capture | raw ms | should show | verdict |
|---|---|---|---|
| `c_coda_pov` | 600 | the flag in the air below and ahead | partly: the flag's trail arcs across the sky ahead, the flag itself is not distinct |
| `c_coda_pov` | 1200 | the rope from the view down to the flag | shows it |
| `c_coda_pov` | 3000 | the flag on the rope, the slope coming up | partly: the slope and the gun only; rope and flag are out of view |
| `c_coda_tp` | 150 | the ego on the building's top | shows it |
| `c_coda_tp` | 1200 | the ego in the air with the rope to the flag | shows it |
| `c_coda_tp` | 4500 | ego and flag on the slope, joined by the rope | shows it |

Fallbacks, to apply if the stills need them: raise the `c_coda_tp` eye to z 165000 (x, y unchanged) if terrain or the building hides the ego at raw 150 or 4500; keep `c_coda_pov` as is if raw 1200 shows no rope or flag (the view pitched 74 degrees down sees only the body) and note it. Neither was needed.

## Lesson

`lesson.json` holds the title card, 20 segments (19 splits and the design card), the summary and a one-entry coda; no outro.

- Expected length: 94146 ms. `edit.py --dry-run` on the assembled edit list reports `total_ms 94146` and `total_frames 5649`.
- Render, from the main checkout after the six 08 scripts have run:

```sh
python3 tools/capture/advent/lesson.py 08
```

- Rendered with the 23 real captures (every raw length within 1 ms of the table): `lesson: wrote generated/advent/final/08.mp4 (94146 ms)`; ffprobe reports 94.150 s. The final ffmpeg run peaked at about 3.2 GB resident (sampled every 5 s).

Stills extracted with `ffmpeg -ss` from the render:

| still | render ms | what it showed |
|---|---|---|
| `render_title.png` | 2500 | the title card: "today we learn about / the arm slot / in unbound" in green |
| `render_seg1.png` | 5100 | segment 1: green outline around the lit F badge, "1 / 4", "throw & place", the three body lines and "minimum windup on tap" |
| `render_seg5.png` | 17600 | segment 5 during its mark: `x2` at the top right, "1 / 4", the note "can be held indefinitely" |
| `render_seg10.png` | 31600 | segment 10: the `x0.5` mark, and the arrow at the weapons element's bottom row with "flag replaces equipped" |
| `render_seg15.png` | 48664 | segment 15 during a mark: `x2`, "3 / 4", "weapon arm", the note "with ballistic guidance" |
| `render_seg16.png` | 56164 | segment 16: the arrow at the arm row with "slugs refill like grenades" |
| `render_seg18a.png` | 61730 | segment 18 at raw 600: the aim line ends beside the orb with a red X; the green box around the F badge |
| `render_seg18b.png` | 62630 | segment 18 at raw 1500: the aim line ends in the orb in a magenta dot |
| `render_design.png` | 72246 | the design card: heading and three lines on top, `cn_b` left and `cn_d` right |
| `render_summary.png` | 81000 | the summary: "the arm slot in Unbound", four rows inside the margins |
| `render_coda.png` | 88000 | the coda card: "no grapple cap" with the green "... except shenanigans", `c_coda_pov` left and `c_coda_tp` right |

Verdicts: all shown as intended. The rail still (segment 16) shows the arm row dim, as issue 26-12-13-08 records.
