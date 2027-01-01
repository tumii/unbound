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
| `s1d` | `event flag thrown 0 1 2 -1` |
| `s1d` | `flag 0 1 dropped 0 -188190 -125507 106810` |

All four scenes and sixteen checks pass (`THROW_CHECKS_ONLY=1`).

## Captures and measured raw lengths (ffprobe)

All use config dir `generated/advent/08/config` (default bindings), 1536x1080. From–to are recording ms.

| name | scene | track | from–to | HUD | raw length |
|---|---|---|---|---|---|
| `c1a_pov` | `s1a` | `pov` | 300–2400 | `keys` | 2117 ms |
| `c1a_tp` | `s1a` | `s1a_tp` | 300–2400 | `keys` | 2117 ms |
| `c1a_in` | `s1a` | `s1a_in` | 0–3800 | `no` | 3817 ms |
| `c1b_pov` | `s1b` | `s1b_pov` | 0–6400 | `keys` | 5350 ms (5334 computed) |
| `c1c` | `s1c` | `s1c` | 0–2600 | `no` | 2617 ms |
| `c1d_pov` | `s1d` | `pov` | 0–1800 | `keys` | 1817 ms |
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
| `c1a_pov` | 300 | FIRE and F lit together, the frame gray except the F badge | holds (art critic, orchestrator) |
| `c1a_pov` | 900 | the sticky leaving while the launcher stays in hand, the frame in colour | holds |
| `c1a_tp` | 300 | the same gray-out in third person | holds |
| `c1a_in` | 1740 | a burst at the stand with the heavy on it | holds |
| `c1a_in` | 3750 | the heavy stopped nearer the camera, the stand empty (at raw 3500 the fourth burst's dome still covers it) | holds |
| `c1b_pov` | 400 | the frame gray except the F badge | holds |
| `c1b_pov` | 1500 | F held, no heavy visible through the +axis lower door | holds |
| `c1b_pov` | 2950 | the HoF visible in or at the door, F still lit | holds |
| `c1b_pov` | 4733 | the burst on the HoF | holds |
| `c1c` | 2400 | three suits and three placed deployables on the deck | holds |
| `c1d_pov` | 1600 | the flag cloth below the crosshair (the pole foot passes at about 1000) | holds |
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
| `s3c` | `--armor 30`: armour 450 | "rail", team-1 light with the railgun on its arm, on the slope 6 m east and 4.5 m north of the pagoda (−205000, −235000, yaw 80), feet z 150.1 m, 42.6 m above the medium | slug 1 fired at 5460 hits at 5480 for 275; the light jumps and skis down from 5700; slug 2 fired at 7110 kills at 7130 for 182; the flag drops at (−176239, −121685, 107959); from 7300 the light looks at yaw 69, lands at 9580, jets at 10500, lands at 11890 and skis through the flag at 12440, 0.96 m from it at 18.6 m/s; the flag stays `dropped`, because the arm holds the railgun |

## Checks

Exact trace lines (`scene08_expect_trace`):

| scene | line |
|---|---|
| `s2a` | `agent 0 2 -195620 -128470 110455 38 -31 -46 300 0 2000 3 disc_launcher_m 4 grenade 0 0 0 0 0 0 0` (at 4000: shield 0 after 4 s, the gate closed at placement) |
| `s2a` | `event flag grabbed 0 1 2 -1` |
| `s2b` | `event damage 2 0 292 explosion` |
| `s2b` | `event death 2 0` |
| `s2b` | `flag 0 1 dropped 0 -187109 -123944 107131` |
| `s2b` | `event flag returned 2 1 1 -1` |
| `s2c` | `agent 0 2 -179877 -122395 107420 8104 1121 1138 49 0 2000 3 disc_launcher_m 1 flag 0 0 0 0 0 0 0` (at 6500) |
| `s2c` | `event damage 2 0 49 projectile` |
| `s2c` | `flag 0 1 dropped 0 -178581 -122199 107606` |
| `s2c` | `event flag thrown 2 2 1 -1` |
| `s2c` | `flag 1 2 dropped 0 -175283 -124536 106775` |
| `s2c` | `event flag grabbed 2 2 1 -1` (the runner takes the team-2 flag again) |
| `s3c` | `event damage 2 0 275 projectile` (slug 1 from the slope) |
| `s3c` | `event damage 2 0 182 projectile` (slug 2 while skiing) |
| `s3c` | `event death 2 0` |
| `s3c` | `flag 0 1 dropped 0 -176239 -121685 107959` |
| `s3c` | `agent 2 1 -177142 -121354 108396 6407 17516 8824 420 500 470 5 railgun 1 weapon 1 0 0 0 311 855 416` (the light on the flag at 12440) |

Negative check: `s3c`'s trace has no line starting `event flag grabbed 2 `; otherwise `flag: scene s3c: unexpected grab`.

## Captures and raw lengths

All 1536x1080, config `config`.

| name | scene | track | rec ms | HUD | expected raw | measured raw | key moments (raw ms) |
|---|---|---|---|---|---|---|---|
| `c2a_pov` | `s2a` | `s2a_pov` | 4000–6200 | `keys` | 2634 | 2667 | grab 1407 |
| `c2a_tp` | `s2a` | `s2a_tp` | 4000–6200 | `keys` | 2634 | 2667 | grab 1407 |
| `c2b` | `s2b` | `s2b` | 5300–8700 | `no` | 3400 | 3417 | kill 290, return 3120 |
| `c2c` | `s2c` | `s2c` | 5300–9900 | `no` | 4600 | 4617 | kill 1350, throw 2910, regrab 4370 |
| `c3c_pov` | `s3c` | `s3c_pov` | 5300–12700 | `keys` | 5234 | 5250 | slug 1 150, kill 1820, flag 4964 |
| `c3c` | `s3c` | `s3c` | 11600–13000 | `no` | 1400 | 1417 | flag pass 830 |

## Speed spans (raw ms, computed; ramps at their average speed)

`c2a_pov` and `c2a_tp`:

| raw | recording | speed |
|---|---|---|
| 0–940 | 4000–4940 | 100 % |
| 940–1207 | 4940–5140 | ramp to 50 % |
| 1207–1807 | 5140–5440 | 50 % |
| 1807–2074 | 5440–5640 | ramp to 100 % |
| 2074–2634 | 5640–6200 | 100 % |

`c3c_pov`:

| raw | recording | speed |
|---|---|---|
| 0–2100 | 5300–7400 | 100 % |
| 2100–2167 | 7400–7500 | ramp to 200 % |
| 2167–4267 | 7500–11700 | 200 % |
| 4267–4334 | 11700–11800 | ramp to 100 % |
| 4334–5234 | 11800–12700 | 100 % |

The x2 mark spans raw 2100–4300. `c3c` runs at 100 % throughout.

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
| `c3c_pov` | 100 | the medium far below, the pagoda's slope underfoot | holds weakly: the carrier at about 117 m is about 10 px tall, read through its markers |
| `c3c_pov` | 1820 | the kill, the flag dropping | holds weakly: slug 2's beam and the kill feed show; the drop itself is not visible at that range |
| `c3c_pov` | 3800 | the flag ahead, just above the crosshair, with its CAPTURE marker | holds (frames 204–258, raw 3400–4300, inside the x2 span); raw 4900 cannot hold: the light is 64 ms before the pass, about 1.2 m short of the flag at 0.96 m side offset, so the flag stands about 40° right of the view axis |
| `c3c` | 830 | the light on the flag, the flag still on the ground after it | to be retaken with the new eye |

## Camera of `c3c`

`s3c.track.ubd`: `pose @0 eye -183813,-112685,113000 at -176239,-121685,108500 fov 70`. The eye sits off the flag's y line, so the dropped flag's cloth is seen three-quarter; with the eye on the line (the earlier eye (−188000, −121685), looking due east) the cloth was seen exactly edge-on and read as a bare post.

Bearing arithmetic: the eye is 9000 north of the flag's y line and 7574 west of the flag, horizontal range sqrt(7574² + 9000²) = 11763, the earlier range of 11761. The view bearing from the eye to the flag is atan2(−9000, 7574) = −49.9° (east = 0°, north positive), 49.9° off the old due-east axis. The light's velocity at the pass is (6407, 17516), bearing +69.9°, so its component along the view axis (0.644, −0.765) is −0.50 of its speed (toward the eye) and along the view's right vector (−0.765, −0.644) is −0.87 (leftwards): it crosses the frame from the right to the left. The fov is horizontal, half-angle 35° and half-width about 8.2 m at 11.8 m. The light's time in frame at the new eye is not measured.

At the earlier eye the light was in frame from about raw 500 to 1170 (about 0.7 s); the "about 0.9 s" estimate did not hold.

Fallback for this eye, should terrain cover the light or the flag at `c3c` raw 830: raise the eye to z 118000 and keep `at` unchanged (this does not change the cloth's angle). Not applied.

Known: one frame after the kill (recording about 7133) the `c3c_pov` view snaps about 300 px as `aim_lead` loses its target, before `look:69,0@7300` takes over. In the 1x span the flag slides from the top edge under the first-person railgun to the right edge, so the pass is not seen clearly in first person. Both are kept; the scene actions are unchanged, and `c3c` shows the pass.

Fallbacks applied:
- `s2b`: subject cut at the frame edge (the track fov is horizontal, so at fov 70 the half-angle is 35°, not 44.9°): eye moved 6 m back along the look line to (−167000, −134600, 115000); look point unchanged.

# Point 3a and 3b: the arm key selects a light weapon, ballistic guidance (scenes 3a, 3b)

`weapon.sh` builds them; `WEAPON_CHECKS_ONLY=1` stops after the checks. The time rule above holds. `c3a` is measured on the first shoot; `c3b_pov` on the shoot of the rewritten `s3b`.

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

- `s3b` (ctf): the team-2 medium stands at the centre of bridge 2, (−88870, −66679) on the deck at z 99963, selects the arm's `grenade_launcher_s` at 0, switches the laser on at 300 and looks yaw −75, pitch −8. From 1500 to 9500 the view sweeps (`scene08_sweep`, smoothstep-eased) to yaw −35 at the same pitch, and it fires every 0.7 s from 1700 to 9400 (twelve shots, `--until 12500`). The mark recedes from 91 m to 152 m out on the ground beside the bridge and the crosshair rises. Shots 0 to 8 land on the mark 1350–1720 ms after their fire; shots 9 to 11 are out of reach and burst in the air exactly 2000 ms after their fire (the hard fuse). The medium never moves.

## Checks

Exact trace lines (`scene08_expect_trace`):

| scene | line |
|---|---|
| `s3a` | `agent 0 1 -104642 -88532 99963 0 0 0 500 500 1000 5 chaingun_s 3 weapon 0 0 0 0 0 0 0` |
| `s3b` | `event explosion 0 0 launcher_grenade -65434 -153719 89187` (first shot on the ground) |
| `s3b` | `event explosion 0 8 launcher_grenade -5366 -142964 85971` (last shot on the ground) |
| `s3b` | `event explosion 0 9 launcher_grenade 13111 -148339 87385` (first air burst) |
| `s3b` | `agent 0 2 -88870 -66679 99963 0 0 0 1500 500 2000 5 grenade_launcher_s 4 weapon 0 0 0 0 0 0 0` (the medium never moves) |

Timing check on `s3b.trace`: for k = 0 … 11 the scene time of `event explosion 0 k launcher_grenade` minus that of `event fire 0 k launcher_grenade` is below 2000 ms for k ≤ 8 and equal to 2000 ms for k ≥ 9 (scene time = 10 × the number of `tick` lines up to the event's block), otherwise `weapon: scene s3b: shot <k> burst at <dt> ms`.

Pattern checks on `s3a.trace`: `^event fire <i> [0-9]+ <body>$` for each agent (bodies `bullet_light`, `disc`, `disc`, `bolt`, `bolt`, `launcher_grenade`), otherwise `weapon: scene s3a: no <body> fire by agent <i>`. Negative check: no line starting `event damage `, otherwise `weapon: scene s3a: unexpected damage`.

## Captures and raw lengths

All 1536x1080, config `config`.

| name | scene | track | rec ms | HUD | expected raw | measured raw | key moments (raw ms) |
|---|---|---|---|---|---|---|---|
| `c3a` | `s3a` | `s3a` | 500–4500 | `no` | 4000 | 4016 | |
| `c3b_pov` | `s3b` | `s3b_pov` | 1000–10800 | `keys` | 7784 | 7800 | shot 0 fired 700, its burst 2050; double speed 2200–4284; shot 9 (first out of reach) fired 4984; its air burst 6984; shot 10's air burst 7684 |

## Speed spans (`c3b_pov`, recording ms; ramps at their average speed)

| recording | speed |
|---|---|
| 1000–3200 | 100 % |
| 3200–3300 | ramp to 200 % |
| 3300–7200 | 200 % |
| 7200–7300 | ramp to 100 % |
| 7300–10800 | 100 % |

Expected raw = (3200 − 1000) + 67 + (7200 − 3300) / 2 + 67 + (10800 − 7300) = 7784.

## Camera of `c3a`

`s3a.track.ubd`: a 4 s move from P(18) to P(42) along the deck, the eye 4 m left of the deck line and 3 m over the deck, looking at a point 1 m right of the line, 12 m ahead (view axis 22.6° right of the deck, pitched −10.9°). Fov 70 is horizontal (half-angles 35° and 26.2°).

Fallbacks (apply only if the still shows the fault):
- near suits cut at the right edge: both look points 2 m further right (3 m right of the line);
- the eye inside a bridge railing: both eyes 6 m left of the line (E(s) = P(s) + 6 L), z kept.

Fallbacks applied: none needed (no suit cut at the right edge at raw 800 and 3200; the camera is never inside a railing).

## Stills

Verdicts for `c3a` are from the first shoot; those for `c3b_pov` are from the art critic on the real capture.

| capture | raw ms | should show | verdict |
|---|---|---|---|
| `c3a` | 800 | at least four suits in frame, firing to the right | holds |
| `c3a` | 3200 | the last two suits in frame, firing | holds |
| `c3b_pov` | 600 | the laser mark on the ground off the bridge, the crosshair raised above centre with its link line | holds: the ladder top is 78 px above the centre tick, on the laser end |
| `c3b_pov` | 2150 | the first burst at the laser's end (the dome shows 2100–2283) | burst beside the dot, not on it (known, see below): about 50 px right of the laser dot |
| `c3b_pov` | 4900 | the crosshair higher than at 600, still with its centre tick | holds: the top is 30 px higher than at 600, the tick present |
| `c3b_pov` | 5000 | the X in place of the centre tick | holds: the X is crisp at the laser end; the whole crosshair shaft pops 25 px up for 3 frames at 5000–5033 (pre-existing) |
| `c3b_pov` | 7116 | the burst in the air short of the laser's end (the sphere shows about 7066–7266) | the sphere is about 50 px right of the X at the same height |

Known (accepted by the developer): with a continuous sweep and fire all the while, each round lands where the dot was at launch, 50–150 px right of the current dot (the view turns left). Shots 7 and 8 (fired 3917 and 4284) land as ground domes after the X shows at 4984. The crosshair rises 4 px in raw 0–3267 and 32 px in 3267–4983. The view turns left (SSE to ESE), not right.

# Point 4 and the design note (ubd_tutorial)

Scenes run in ctf on `ubd_tutorial` (`grapple.sh`: `s4`, `s4_miss`; `notes.sh`: `sn_b`, `sn_d`). The time rule above holds: trace tick = scene ms + 3010, recording ms = scene ms - 10.

## Scenes

- `s4`: a light on pillar D looks at the roof's E (`look:99.15,5.5`, from its eye 1665 mm over its feet) and holds the arm key (grapple) from 200 to 2000. From 400 to 1700 `scene08_sweep` turns the view to today's cast pose (`98.28,49.46`) with an ease in and out, one `look` per 10 ms. The aim help shows the red X until the view nears the orb and the orb from at most 1700. The cast leaves at 2010 and attaches at 2520. The light walks forward from 2800, swings north and peaks at 4860; a tap at 4900 cuts the rope (idle at 4910); it lands on the East roof at 6490 and rests at (147429, -5246, 36000).
- `s4_miss`: check scene only, the cast at 200 from the sweep's pose at pitch 48 (`look:98.31,48`, 1.46 degrees below the orb): no attach, the light stays on D's centre.
- `sn_b`: a light on pillar A (yaw 176) throws an impulse grenade under its feet at 0, jumps and jets west from 350 for 3300 ms; burst at 630 (125 damage), apex 128.3 m at 5300, crosses B's east rim (x 50 m) at 9660 at z 40.4 m, so B's stopper ring catches it, lands at 9780 (161 environment damage) and rests on B at (42162, 67331, 36000), 3.4 m from B's centre. At yaw 180 the light drifts 10-15 m south of B. A 3200 ms burn falls short (rest at x 55.2 m, off the pillar); 3400 ms lands 8.2 m from B's centre, still on B (radius 10 m).
- `sn_d`: a light on C's east edge throws a rubber grenade onto pad 1 at 0; burst at 1650, bounce on the pad at 3900, peak 38.3 m at 6660, rest on pillar D from 10510.

## Checks

Exact trace lines (`scene08_expect_trace`):
- `s4`: `agent 0 1 147429 -5246 36000 0 0 39 496 500 1000 2 disc_launcher_s 2 grapple 0 0 0 0 0 0 0` (the rest on the roof; only when the rope was cut and the light landed);
- `sn_b`: `event explosion 0 0 grenade 157734 70157 36070` and the rest on B `agent 0 1 42162 67331 36000 0 0 0 339 500 1000 2 disc_launcher_s 3 grenade 0 0 0 0 0 0 0`;
- `sn_d`: `event explosion 0 0 grenade 81604 -69218 2220` and the rest on D (160915, -70000, 36000).

Last-line check: the last `agent 0 ` line of `s4_miss.trace` is `agent 0 1 158000 -70000 36000 0 0 0 500 500 1000 2 disc_launcher_s 2 grapple 0 0 0 0 0 0 0` (one shot spent, still standing on D).

`GRAPPLE_CHECKS_ONLY=1`, `NOTES_CHECKS_ONLY=1` and `CODA_CHECKS_ONLY=1` each exited 0 with all lines.

## Captures and raw lengths

Config `config`. Expected raw lengths are computed from the speed keys (each 100 ms ramp at its average speed); measured raw lengths are from the orchestrator's shoot.

| name | scene | track | rec ms | HUD | size | expected raw (computed) | measured raw | key moments (raw ms, computed) |
|---|---|---|---|---|---|---|---|---|
| `c4_pov` | `s4` | `pov` | 0-3000 | `keys` | 1536x1080 | 3000 | 3017 | F badge lit 190-1990; sweep 390-1690; cast 2000, attach 2510; ends 2 m into the swing |
| `c4_tp` | `s4` | `s4_tp` | 1500-7000 | `no` | 1536x1080 | 4534 | 4550 | cast at 500, landing 4014 |
| `cn_b` | `sn_b` | `sn_b` | 0-10200 | `no` | 1920x1080 | 5617 | 5633 | burst 620; landing 5402 |
| `cn_d` | `sn_d` | `sn_d` | 0-10200 | `no` | 1920x1080 | 5617 | 5633 | burst about 1340; bounce 2467 |

## Speed spans (recording ms, computed; ramps at their average speed)

| capture | recording | speed |
|---|---|---|
| `c4_pov` | 0-3000 | 100 % |
| `c4_tp` | 2600-2700 | ramp to 200 % |
| | 2700-4500 | 200 % (raw 2667-3567) |
| | 4500-4600 | ramp to 100 % |
| `cn_b`, `cn_d` | 1000-1100 | ramp to 200 % |
| | 1100-end | 200 % (raw from 1067) |

## F badge

`c4_pov`'s F badge rectangle is `1324,1038,22,20`, as for points 1 and 3; lit from raw 190 to 1990.

## Stills

Verdicts from the orchestrator's shoot and the art critic. The plan's fallback eye `-2500,-2500,2500` for `cn_d` was not used: its target-to-eye line is still clipped (see "Cameras"). No aim help fallback was needed for `c4_pov`.

| capture | raw ms | should show | verdict |
|---|---|---|---|
| `c4_pov` | 300 | the aim line ending in a red X, the roof and its E ahead, the F badge lit | holds |
| `c4_pov` | 1200 | the view half way up, still the X | holds |
| `c4_pov` | 1850 | the aim line ending in the orb | holds (the X turns to the dot at raw about 1600-1670) |
| `c4_pov` | 2900 | the rope on the orb, the view starting to swing | holds weakly (the swing has barely begun) |
| `cn_b` | 300 | the close-up, the light on pillar A over its throw | to be retaken (the first eye cropped helmet and arm) |
| `cn_b` | 5402 | the light at pillar B's ring | holds |
| `cn_b` | 5600 | the light standing on B | holds |
| `cn_d` | 300 | the close-up of the throw toward pad 1 | to be retaken (the first eye was clipped below the deck) |
| `cn_d` | 2462 | the light on the pad (far camera) | holds |

## Cameras of `cn_b` and `cn_d`

A follow eye is (right, forward, up) in the light's view-yaw frame (yaw 176 in `sn_b`, 0 in `sn_d`), clipped against the map. Both tracks open on a close-up key and cut to the far follow key at rec 1000, with no blend.
- `sn_b.track.ubd`: close-up eye `-4500,-2000,2500` (4.5 m on the light's left, 2 m behind, 2.5 m up) at `0,500,600` (0.5 m ahead, chest height); far eye `-30000,0,20000` (30 m south of the westbound light, 20 m above its feet) at `0,15000,-10000`. A's stopper ring is closed to the north, east and west and open to the south, so both eyes stay on the open side. The first close-up (`-3500,-1500,1200` at `0,1000,0`) cropped the helmet and arm and lost the grenade through the top edge.
- `sn_d.track.ubd`: close-up eye `-1500,-3000,2500` (1.5 m behind, 3 m north, 2.5 m up) at `2000,0,500`; far eye `-20000,-10000,10000` at `0,0,900`. C's and D's rings are closed to the south; the eyes stay north of them.

Clip arithmetic for the `sn_d` close-up (the light on C's cap at x 48 m, rim x 50 m, slab z 35-36 m, feet at z 36 m; offsets are relative to the feet): the target is (50, -70, 36.5) and the eye (46.5, -67, 38.5). The target-to-eye line runs from x 50 to 46.5, so it stays inside the rim, and from z 36.5 to 38.5, so it stays above the slab's top at 36 m by at least 0.5 m. The first key's target `0,8000,-4000` sat at (56, -70, 32), 6 m past the rim and 4 m below the deck, so its line crossed x 50 at z about 35.2 inside the slab and pulled the eye outside the rim below deck level until the jump lifted the anchor. The plan's fallback eye `-2500,-2500,2500` with that target crosses at z about 35.7, still inside the slab. For `sn_b` the same reasoning: target (157.5, 70, 36.6), eye 4.5 m south and 2 m behind at z 38.5, so the line stays above the deck, on the open south side.

The close-up eyes were checked by the arithmetic above, not against the map's boxes; the retaken stills decide.

# Coda: the grapple tows the thrown flag

`coda.sh` runs one scene in `ctf` on `dangerous_crossing_t1`, checks it and writes two captures to `generated/advent/08/`. `CODA_CHECKS_ONLY=1 tools/capture/advent/08/coda.sh` stops after the checks. The time rule of point 1 holds: trace tick = scene ms + 3010, recording ms = scene ms - 10, raw = scene - 310.

## Scene

- `s_coda`: a team-2 light (ego, grapple on the arm) stands on top of the team-1 flag building at (-168375, -163277, 151500), facing yaw 125. Agent 1, a team-2 light named `thrower` carrying the team-1 flag in the +axis upper door, taps the arm key at 300 and throws the flag at 860 (it would rest at (-188190, -125507, 106810)). The ego jumps at 500 with forward, jet and lift, presses the arm key at 740, turns its view down at the flag with `scene08_sweep` from 850 to 1150 (to `138.08,-74.16`, eased), casts at 1240 and hooks the flag in the air at 1410, 14.3 m away. From 1500 to 2300 a second sweep turns the view up to `125,-15`, about 18 degrees below the horizon toward the landing site. A 2 s jet with lift burns from 1700. The rope tows the flag; the ego lands on the slope at 4340 (30 environment damage, 65 without the burst). At the last tick the flag is 36.7 m from its untowed rest.

## Checks

Exact trace lines (`scene08_expect_trace`, otherwise `coda: scene s_coda: expected '<line>'`):

| line | meaning |
|---|---|
| `event flag thrown 1 1 2 -1` | agent 1 (team 2) throws the team-1 flag |
| `event damage 0 0 30 environment` | the ego's softer landing on the slope |
| `agent 0 2 -216224 -88733 134818 48 4 14 470 500 1000 2 disc_launcher_s 2 grapple 0 0 0 0 0 0 0` | the ego at the last tick |
| `flag 0 1 dropped 0 -217965 -103967 140334` | the towed flag at the last tick |

The last two lines occur once, at the final tick. `CODA_CHECKS_ONLY=1 coda.sh` exited 0 with all four lines.

## Captures and raw lengths

Config `config`, HUD `no`, 1920x1080, recording 300-5300.

| name | scene | track | expected raw | measured raw |
|---|---|---|---|---|
| `c_coda_pov` | `s_coda` | `pov` | 5000 | 5017 |
| `c_coda_tp` | `s_coda` | `s_coda_tp` | 5000 | 5017 |

Key moments (raw ms, computed from the scene ms): 190 the jump; 550 the flag leaves the door; 540-840 the down-sweep; 930 the cast; 1100 the hook on the flag; 1190-1990 the up-sweep; 1390-3390 the jet burst; 4030 the ego hits the slope.

The `s_coda_tp` rig follows the ego's longer flight; its distances above were measured on the earlier flight and are not re-checked.

`s_coda_tp.track.ubd`: `look_at @0 0 eye -148600,-111000,150000 fov 70`, a fixed eye 45-55 m right of the flight line and about 46 m over the ground below it, aimed at the ego's centre; the ego stays 48.4-64.4 m from the eye and the flag within 17 degrees of the view axis.

## Stills

Verdicts from the orchestrator's shoot.

| capture | raw ms | should show | verdict |
|---|---|---|---|
| `c_coda_pov` | 900 | the view turning down toward the flag | holds |
| `c_coda_pov` | 2500 | the view raised toward the slope ahead, below the horizon | holds; the first-person grapple launcher (ISSUE 26-09-28-03 (a)) fills the top-right quarter from raw 1400 to the end, accepted for this video |
| `c_coda_tp` | 1800 | thruster flames while the rope pulls the flag | not readable: faint pale streaks, the ego about 25 px; accepted |

Fallback for `c_coda_tp`, not applied: raise the eye to z 165000 if terrain or the building hides the ego.

## Lesson

`lesson.json` holds the title card, 18 segments (the splits and the design card), the summary and a one-entry coda; no outro.

- Expected length: 85812 ms: 88797 − 2399 (`c3a_pov` dropped) − 600 (`c3b_pov` out_ms 8300 to 7700) + 14 (`c3c_pov` span 2000 to 5100, `c3c` span 4366 to 1280) = 85812. The 88797 is 90080 after points 1 and 2 − 1283 (`c4_pov` out_ms 4983 to 3000, design card 4800 to 5500). Computed from the segment spans; `lesson.py 08 --dry-run` prints no `total_ms`, so the render measures it.
- Render, from the main checkout after the six 08 scripts have run:

```sh
python3 tools/capture/advent/lesson.py 08
```

- The last full render, before the point 4, design-card and coda rework (90080 ms after points 1 and 2), used the real captures; the 94146 ms render before them: `lesson: wrote generated/advent/final/08.mp4 (94146 ms)`; ffprobe reports 94.150 s. The final ffmpeg run peaked at about 3.2 GB resident (sampled every 5 s).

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

Stills and verdicts of that render (not repeated for the reworked clips): all shown as intended. The rail still (segment 16) shows the arm row dim, as issue 26-12-13-08 records.
