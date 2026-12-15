# Video 10, point 1: the four weapon categories (scenes 1a–1d)

`cats.sh` runs four scene_replay scenes in `ctf` on `ubd_stalactite_s`, checks them and writes five captures (one camera per category, both for the large one) to `generated/advent/10/` (helpers in `scene_lib.sh`; `scene10_map` selects another map). `CATS_CHECKS_ONLY=1 tools/capture/advent/10/cats.sh` runs the scenes and checks and stops before the captures.

## Time rule

`--do` times are scene ms. In `ctf` the trace starts after the pre-roll: its first `tick` line reads 3020000000, and a world at scene time P carries `tick` (P + 3010) ms. Captures (`--capture-from/to`) and track keys take recording ms = scene ms − 10. "At P" below is scene time P.

## Map frame

World mm on the north (DEEP, team 2) bastion. The flag sits at (0, 237000), z 186670. The terrace spans x −98…+37 m, y 246…290 m; its floor is 186.67 m from the front edge back to y 261, falling to 183.33 m at the back. The gangway runs along y = 285 m (floor 183.33 m, ceiling 211–222 m) to the ramp head at x ≈ 217–270 m. The serpentine's top strip runs west of the terrace (y 241–249 m), with a drop of more than 30 m south of it.

## Scenes

The DEEP heavy "Bastion" (team 2, agent 0, the viewer) carries buckler, shotgun (slot 1), impaler S (2), disc launcher M (3) and mortar (4). Its CORE (team 1) attackers are agent 1, and agent 2 in `s1a`.

- **`s1a`, large:** the Bastion stands at the terrace's back at the gangway's west end (33000, 278000) with the mortar, looks yaw 3.75, pitch 11.25 and fires at 750 east along the gangway. Two lights (Runner1, Runner2) climb the ramp and turn west onto the gangway (at 3850 and 4440). The mortar fires at 760; at 1300 the runners are still on the ramp (z 176–178 m); at 3700 the shell bursts at (218461, 283591, 184191) beside both, each takes 1000 and dies.
- **`s1b`, medium:** the Bastion stands at the terrace's back (30000, 270000) with the disc M, looking east along the gangway (yaw 3.75, pitch 0). From 2500 to 3300 it turns about 160° to the right toward the flag side (`scene10_sweep 3.75 0 -158.98 0.65 2500 3300`), at 3310 leads its aim on the climber (`aim_lead:1:60@3310`) and fires at 3500. The climber, a CORE medium spawned at (−60000, 245000) on strip 0 of the serpentine walking east (yaw 0), reaches the terrace top at x −37 m at 3000. The disc fires at 3510 and hits at 3960 at (−29625, 245000, 186670), 64.7 m out: 34 projectile plus 623 explosion. At 4460 the climber is at (−30025, 239391, 190645), thrown past the front edge (the floor at y 241 m falls to 152 m there) and rising; it lands far below (z 67.9 m by 9000) and survives (no `event death 0 1`). Unshot, it would walk off the front by itself at x ≈ −21.5 m from about 5000, 1 s after the hit.
- **`s1c`, small:** the Bastion stands near the terrace's front (25000, 252000) with the impaler S, leading its aim on the light (60 % armour) that runs, jumps at 500, jets and thrusts up, and fires its thumper straight down at 800 to boost up the cliff. The thumper fires at 810; the light reaches its apex of 202.5 m at 4660. The impaler rounds fire at 5510 and 5810; the first hits at 5850 (401), the second at 6070 (211) and kills the light in mid-air, about 17 m in front of the terrace edge; its last agent line (6060) is at (41311, 229619, 192992), v (−33592, 16119, −13214). The scene runs twice to `--until 8000`: pass 1 as described, then `scene10_frag_looks s1c 1 900 -63.49 7.339 25034 251932 188695 1500 200` reads pass 1's trace and pass 2 adds its actions, so after the kill the Bastion's view follows the pieces' ballistic centre (the body's middle, feet + 900 mm, under gravity) for 1.5 s: `aim_point:40303,230102,193491@6080` releases the post-kill aim hold, then 150 `look` keys from 6080 to 7570 blend in from the held view (yaw −63.49, pitch 7.339, eye (25034, 251932, 188695)) over 200 ms and end at yaw 176.40, pitch −36.96. Pass 2's trace up to the kill is pass 1's; it is the one checked and captured.
- **`s1d`, side arm:** the Bastion stands at (3000, 257000) facing south (yaw −90) with the disc M. The capper (light, 40 % armour, shield 0) spawns 9 m over the gangway at (−3000, 283000, 192000) and jets and dashes forward toward the flag. At 1400 the Bastion turns to it and switches to the shotgun (in hand from 1450); at 1390 the capper is 5.8 m away at 14.4 m/s. At 1710 all 8 pellets fire, six hit for 32 and one for 8, and the capper, 4.0 m away at (−1034, 256859), dies on that tick.

The staged health (1c's 60 % armour, 1d's 40 % armour and zero shield) is not stated on screen.

Margins (planning probes): 1b turn start 3000 (fire 1000 ms later) also throws the climber off (falling at 4940), 2000 hits but leaves it on the floor; 1c first round 5250 and 5750, each with a second 300 ms later; 1d turn 1300 and 1500, firing 300 ms later.

## Checks

Before any capture each trace must hold these lines, exactly as in `cats.sh`; a failure prints `cats: scene <name>: expected '<line>'`. `s1b` must also hold no `event death 0 1` (else `cats: scene s1b: unexpected 'event death 0 1'`); its agent line is the climber alive at 4460, 500 ms after the hit, past the front edge and rising, and it must hold no `event fire 0 ...` after scene 3510 (`cats: scene s1b: fire after 3510`); `s1c`'s agent line is the light's last before the kill, checked on pass 2's trace; `s1d`'s first agent line is the Bastion holding the shotgun, its second the capper 4 m from it the tick before the blast.

| scene | line |
|---|---|
| `s1a` | `event fire 0 0 mortar` |
| `s1a` | `event explosion 0 0 mortar 218461 283591 184191` |
| `s1a` | `event death 0 1` |
| `s1a` | `event death 0 2` |
| `s1b` | `event fire 0 0 disc` |
| `s1b` | `event damage 0 1 34 projectile` |
| `s1b` | `event damage 0 1 623 explosion` |
| `s1b` | `agent 1 1 -30025 239391 190645 -775 -11186 5507 1343 0 2000 3 disc_launcher_m 4 grenade 0 0 0 0 0 0 0` |
| `s1b` | no `event death 0 1` |
| `s1b` | no fire after 3510 |
| `s1c` | `event fire 0 0 bolt` |
| `s1c` | `event fire 0 1 bolt` |
| `s1c` | `event damage 0 1 401 projectile` |
| `s1c` | `event damage 0 1 211 projectile` |
| `s1c` | `event death 0 1` |
| `s1c` | `agent 1 1 41311 229619 192992 -33592 16119 -13214 211 0 630 1 thumper 3 grenade 0 0 0 0 0 0 0` |
| `s1d` | `event fire 0 0 bullet_light` |
| `s1d` | `event death 0 1` |
| `s1d` | `agent 0 2 3000 257000 186670 0 0 0 3500 500 4000 1 shotgun 5 grenade 0 0 0 0 0 0 0` |
| `s1d` | `agent 1 1 -1034 256859 186670 702 -8605 6 200 0 225 2 disc_launcher_s 3 grenade 0 0 0 0 0 0 0` |

All twenty pass.

## Captures

All use config dir `generated/advent/10/config`, size 1536x1080 and HUD `keys`. Track `pov` is agent 0 (the Bastion) in first person.

| name | scene | track | from–to (recording ms) | raw length |
|---|---|---|---|---|
| `c1a_fp` | `s1a` | `pov` | 0–4400 | expected 4.417 s |
| `c1a` | `s1a` | `s1a` | 0–4400 | 4.417 s |
| `c1b_fp` | `s1b` | `pov` | 2000–6000 | 4.017 s |
| `c1c_fp` | `s1c` (pass 2) | `pov` | 3500–7560 | expected 4.067 s |
| `c1d` | `s1d` | `s1d` | 0–2400 | 3.200 s (slowed) |

"Expected" lengths follow from the windows and have not been measured on a capture yet.

- `s1a`: over the Bastion's right shoulder, then at rec 1300 a cut to a fov-20 telephoto from (40000, 283000, 190000) down the gangway at the burst point; Runner1 comes into sight from about 2900, Runner2 from about 3500.
- `s1d`: a fixed eye south-west of the Bastion at (−4000, 249000, 188500), 1.8 m over the flag's overhang, slowed to 10 % from rec 1350 (ramp 40) back to 100 % at rec 1460 (ramp 40). Its 10 % stretch, as L-10-asm's `slow` mark needs it, runs from raw frame 89 (1483 ms at 60 fps), the first with the Bastion turned to the capper, to raw frame 118 (about 1967 ms), the frame after the draw (done at rec 1440, about 500 raw ms after the turn at 10 %). The playback stays at 10 % to rec 1460 (about raw 2150) and ramps back to 100 % over 40 rec ms (to about raw 2250); the ramp is not part of the stretch.

## Spans

Played spans for the lesson (capture raw ms = recording ms − from; recording ms = scene ms − 10). The large category plays its first-person shot and its third-person repeat, joined by a cut; medium and small play in first person only, the side arm in third person only.

| capture | in_ms | out_ms | why |
|---|---|---|---|
| `c1a_fp` | 100 | 4400 | the mortar shot to the burst at the runners (rec 3690) |
| `c1a` | 1300 | 4400 | from the telephoto cut at rec 1300 |
| `c1b_fp` | 400 | 4000 | rec 2400–6000: the Bastion looking east, the turn (rec 2490–3290), the shot (rec 3500), the hit (rec 3950, raw 1950) and the climber thrown off and falling |
| `c1c_fp` | 100 | 2950 | rec 3600–6450: the light's flight, the kill (rec 6060, raw 2560) and about 0.4 s of falling pieces |
| `c1d` | 100 | 3183 | with the `x0.1` slow mark 1350–2200 |

The `c1c_fp` span ends at raw 2950: the frag follow pitches down about 37° from the Bastion's eye, and from about raw 3000 the view runs into the Bastion's own body (pack and impaler at raw 3200, a shoulder at 3600, the suit's inside at 4000) and the pieces leave the frame from about raw 3200. The capture keeps the full 1.5 s follow; the cut uses its first 0.4 s.

## Stills

Extracted with `ffmpeg -ss` (`c1a`) or taken from the capture's frame directory (`c1d`); frames at 60 fps. In `c1a` raw ms = recording ms − from; in `c1d` the frames are found by stepping (ISSUE 26-12-08-03).

| capture | raw | shows | frame |
|---|---|---|---|
| `c1a` | 800 | the Bastion's shoulder and raised mortar low in the frame, the gangway ahead, the shell leaving | 48 |
| `c1a` | 3290 | the telephoto down the gangway, Runner1 near its far end | 197 |
| `c1a` | 3830 | the burst's dome filling the far end of the gangway at the runners | 230 |
| `c1d` | 1833 | the Bastion turned toward the capper, the shotgun half drawn | 110 |
| `c1d` | 2533 | the blast at the capper 4 m in front of the Bastion | 152 |

Stills of the first-person captures (the frame is raw ms × 60 / 1000), checked on the captures.

| capture | raw | should show |
|---|---|---|
| `c1a_fp` | 3690 | the mortar's burst far down the gangway at the runners |
| `c1b_fp` | 2130 | the disc's burst at the climber on the switchback's top (first shows at raw about 1983, peaks 2130–2230) |
| `c1c_fp` | 2900 | the light's pieces in the frame's middle third, falling below the terrace edge (confirmed) |

Failed still, recorded rather than retuned: in `c1b_fp` the knock-off does not read. The turn (raw 490–1290) is smooth, but the climber is about 10 px at 65 m against dark rock, the aim lead keeps it centred, and at the segment's end (scene 6010) it is still at terrace height (z about 187 m), so no fall is visible.

# Video 10, points 2 to 4: the main lines, their alternatives, the main lines in every size (scenes s2_*, s2x_*, s3_*)

`lines.sh` runs 23 scene_replay scenes in `ctf` on `ubd_stalactite_s`, checks them and writes 23 captures to `generated/advent/10/`. `LINES_CHECKS_ONLY=1 tools/capture/advent/10/lines.sh` runs the scenes and checks and stops before the captures. The time rule above holds.

## Set-up

All scenes stand on the north (DEEP, team 2) bastion with the shooter (agent 0, the viewer) at (−32000, 258500); the target is CORE (team 1, agent 1, yaw 90).

- **Point 2, `s2_<w>`:** a DEEP medium "Keeper" (sword, pistol, `<w>`, slot 2, `--until 3500`, `aim_lead:1@0`) shoots at a full-health CORE light "Runner" 8 m away. All four stand as the alternatives below: the Keeper at (−32000, 258500), the light 8 m south at (−32000, 250500). The first disc throws the light off the bastion and the second kills it in mid-air. `w` is `disc_launcher_m`, `grenade_launcher_m`, `chaingun_m` or `imploder_m`. Fire: `fire` taps every 100 ms from 500 to 1300 (disc), 1400 (grenade launcher, imploder); the chaingun one `fire_hold:2000@500`. 8 m is the closest distance at which the disc does not damage its shooter.
- **Point 3, `s2x_<w>`:** the same Keeper shoots at a full-health CORE medium "Climber" from (−32000, 258500) at (−32000, 250500). `w` is `disc_launcher_m`, `shuriken_launcher_m`, `imploder_m` or `impaler_m`; taps every 100 ms from 500 to 2700, 1900, 2600 and 1900.
- **Point 4, `s3_<w>`:** a DEEP heavy "Bastion" (buckler, `<w>`, slot 1, `--until 4000`, `aim_at:1@0`, fire length 3000: taps every 100 ms from 500 to 3400, the chainguns and the pistol one `fire_hold:3000@500`) shoots at a full-health CORE medium "Climber" 15 m south at (−32000, 243500), z 186670, on the serpentine's top, 2 m north of a 34 m drop (y 241.5 m). `w` is one of the 15 grid weapons, row-major (rows disc, grenades, chaingun, imploder; columns side arm, small, medium, large): U (no scene), `disc_launcher_s`, `disc_launcher_m`, `disc_launcher_l`; `thumper`, `grenade_launcher_s`, `grenade_launcher_m`, `grenade_launcher_l`; `pistol`, `chaingun_s`, `chaingun_m`, `chaingun_l`; `imploder_xs`, `imploder_s`, `imploder_m`, `imploder_l`.

No tap of `s2_*` or `s2x_*` comes after its kill: each weapon's next shot after its last kill-relevant one falls after the death (the disc's cooldown after its 1210 shot, the imploder's reload).

## Measured results (scene ms)

From the traces of this tree (with the post-kill aim hold).

Point 2:
- `s2_disc_launcher_m`: fires at 510 and 1210; the first disc hits at 560 (37 + 624) and throws the light off the bastion's front edge. The second disc hits at 1380 (31 + 308) and the light dies on it in mid-air, 25.1 m from the Keeper; at 1370 it is at (−31760, 233490, 185231), 12.5 m south of the edge, falling at 5240 mm/s. Two direct hits, no self-damage; the next disc would fire at 1910, after the death.
- `s2_grenade_launcher_m`: shells at 510, 910 and 1310 hit at 610, 1060 and 1540 (4 + 155 each); the light survives. No shot after 1500.
- `s2_chaingun_m`: fires from 1000, 33 per round (the last 32); the light dies at 2500 after 31 hits. The hold's last round fires on the death's tick (2500), none after.
- `s2_imploder_m`: fires at 510, 710, 910 and 1110 (52, 52, 52, 51); implosions at 1070 (300) and 1270 (299), and the third at 1470 (194) kills the light.

Point 3:
- `s2x_disc_launcher_m`: discs at 510, 1210, 1910 and 2610 hit at 550, 1270, 1990 (38 or 36 + 623 each) and 2730 (21); the medium dies at 2730 on the fourth direct hit.
- `s2x_shuriken_launcher_m`: shots at 510, 1210 and 1910 hit for 831, 831 and 338 with no blast; the medium dies at 1960 on the third.
- `s2x_imploder_m`: eight rounds (510–2510) and their implosions; the medium dies at 2670 (102 explosion).
- `s2x_impaler_m`: five rounds at 510, 710, 910, 1110 and 1910 hit for 402, 400, 400, 400 and 398; the medium dies at 1970.
- No shooter is damaged in any `s2_*` or `s2x_*` scene.

Point 4 (every weapon fires and hits within 3 s; first damage, from the planning probes):

| row | side arm | small | medium | large |
|---|---|---|---|---|
| disc | — | 600: 31 + 498 | 600: 38 + 623 | 600: 45 + 748 |
| grenades | 710: 4 + 188 | 710: 4 + 125 | 710: 4 + 155 | 710: 4 + 188 |
| chaingun | 520: 33 | 760: 33 | 1010: 33 | 1260: 33 |
| imploder | 640: 52 | 640: 52 | 640: 52 | 640: 52 |

The medium dies to the imploder S, M and L (at 3140, 2740 and 2150) and survives the other twelve. The bigger blasts throw it; no kill is required.

## Checks

Before any capture each trace must hold these lines, exactly as in `lines.sh`; a failure prints `lines: scene <name>: expected '<line>'`. The hit counts are `grep -c` of `event damage 0 1 <n> projectile` lines (`lines: scene <name>: expected <n> hits`), and `scene10_no_fire_after NAME MS` fails (`lines: scene <name>: fire after <ms>`) on any `event fire 0 ...` after a tick past scene ms MS.

| scene | check |
|---|---|
| `s2_disc_launcher_m` | `event damage 0 1 37 projectile` |
| `s2_disc_launcher_m` | `event damage 0 1 31 projectile` |
| `s2_disc_launcher_m` | `event damage 0 1 308 explosion` |
| `s2_disc_launcher_m` | `event death 0 1` |
| `s2_disc_launcher_m` | `agent 1 1 -31760 233490 185231 220 -15713 -5240 339 0 1000 2 disc_launcher_s 3 grenade 0 0 0 0 0 0 0` |
| `s2_disc_launcher_m` | 2 projectile hits |
| `s2_disc_launcher_m` | no fire after 1380 |
| `s2_grenade_launcher_m` | `event explosion 0 0 launcher_grenade -32009 250755 187596` |
| `s2_grenade_launcher_m` | `event damage 0 1 155 explosion` |
| `s2_grenade_launcher_m` | no fire after 1500 |
| `s2_chaingun_m` | `event damage 0 1 33 projectile` |
| `s2_chaingun_m` | `event death 0 1` |
| `s2_chaingun_m` | no fire after 2500 |
| `s2_imploder_m` | `event damage 0 1 52 projectile` |
| `s2_imploder_m` | `event death 0 1` |
| `s2_imploder_m` | no fire after 1470 |
| `s2x_disc_launcher_m` | `event damage 0 1 623 explosion` |
| `s2x_disc_launcher_m` | `event death 0 1` |
| `s2x_disc_launcher_m` | 4 projectile hits |
| `s2x_disc_launcher_m` | no fire after 2730 |
| `s2x_shuriken_launcher_m` | `event damage 0 1 831 projectile` |
| `s2x_shuriken_launcher_m` | `event death 0 1` |
| `s2x_shuriken_launcher_m` | 3 projectile hits |
| `s2x_shuriken_launcher_m` | no fire after 1960 |
| `s2x_imploder_m` | `event damage 0 1 102 explosion` |
| `s2x_imploder_m` | `event death 0 1` |
| `s2x_imploder_m` | no fire after 2670 |
| `s2x_impaler_m` | `event damage 0 1 398 projectile` |
| `s2x_impaler_m` | `event death 0 1` |
| `s2x_impaler_m` | no fire after 1970 |
| `s3_thumper` | `event damage 0 1 188 explosion` |
| `s3_pistol` | `event damage 0 1 33 projectile` |
| `s3_imploder_xs` | `event damage 0 1 52 projectile` |
| `s3_disc_launcher_s` | `event damage 0 1 498 explosion` |
| `s3_grenade_launcher_s` | `event damage 0 1 125 explosion` |
| `s3_chaingun_s` | `event damage 0 1 33 projectile` |
| `s3_imploder_s` | `event damage 0 1 52 projectile` |
| `s3_disc_launcher_m` | `event damage 0 1 623 explosion` |
| `s3_grenade_launcher_m` | `event damage 0 1 155 explosion` |
| `s3_chaingun_m` | `event damage 0 1 33 projectile` |
| `s3_imploder_m` | `event damage 0 1 52 projectile` |
| `s3_disc_launcher_l` | `event damage 0 1 748 explosion` |
| `s3_grenade_launcher_l` | `event damage 0 1 188 explosion` |
| `s3_chaingun_l` | `event damage 0 1 33 projectile` |
| `s3_imploder_l` | `event damage 0 1 52 projectile` |

All forty-five pass.

## Captures

All use config dir `generated/advent/10/config`, recording ms from 0.

| names | scenes | track | HUD | size | to (recording ms) | raw length |
|---|---|---|---|---|---|---|
| `c2_<w>` (4) | `s2_<w>` | `pov` | `keys` | 1536x1080 | 2900 | expected 2.917 s |
| `c2x_<w>` (4) | `s2x_<w>` | `pov` | `keys` | 1536x1080 | 3000 | expected 3.017 s |
| `c3_<w>` (15) | `s3_<w>` | `s2` | `no` | 1024x720 | 3900 | 3.917 s (235 frames at 60 fps) |

`pov` is the Keeper in first person; the target is drawn by DEEP's knowledge of it. The track `s2.track.ubd` is one fixed eye at (−14000, 251000, 190000), 4.3 m over the flag's overhang, looking west at (−32000, 251000, 186500), fov 70, side-on to the line of fire: the shooter is on the right and the target on the left.

## Spans

Capture raw ms = scene ms − 10. Point 2 splits end about 300 ms after the kill. Point 3 grids play both tiles from `in_ms` 300 for `duration_ms`, covering the slower kill; the disc pair ends 280 ms after the disc's kill so that it fits the 3017 ms capture. These are derived from the traces and not yet checked on the captures.

| tiles | in_ms | out_ms or duration_ms | why |
|---|---|---|---|
| `c2_disc_launcher_m` | 300 | out 2300 | the kill on the second hit in mid-air at raw 1370, then about 0.9 s of the pieces falling |

Still, confirmed on the capture: `c2_disc_launcher_m` raw 1370, the second disc's burst at the airborne light (kill feed "midair 25 m"); exactly two discs fire.
| `c2_grenade_launcher_m` | 300 | out 1500 | the second burst at 1050; the light survives |
| `c2_chaingun_m` | 300 | out 2790 | the kill at 2490 |
| `c2_imploder_m` | 300 | out 1760 | the kill at 1460 |
| `c2x_disc_launcher_m`, `c2x_shuriken_launcher_m` | 300 | duration 2700 | the disc's kill at 2720 (the shuriken's at 1950) |
| `c2x_imploder_m`, `c2x_impaler_m` | 300 | duration 2660 | the imploder's kill at 2660 (the impaler's at 1960) |
| `c3_disc_launcher_s/m/l` | 300 | 1000 | 1300 | the hit is at 590; the medium is thrown out of frame by about 1000 |
| `c3_thumper`, `c3_grenade_launcher_s/m/l` | 300 | 1300 | 1600 | the burst is at 700; the medium leaves the frame at about 1170 to 1500 |
| `c3_pistol`, `c3_chaingun_s/m/l`, `c3_imploder_xs/s/m/l` | 300 | 3500 | 3800 | the medium stays in frame; the imploder S, M and L kill it by 3130 |

Deviation made on the art critic's blocker (4 x 4 grid disc and grenade rows): the first captures showed, past the spans above, the medium gone from frame while the heavy kept firing at its own feet (self-damage 1299, 1549 and 1451 in the disc row; the thumper's fourth shell bursts at its own feet). The spans are cut per row rather than stopping the fire, so no scene, check or capture window changed and no check line moved. A single span for the whole grid is not possible: the medium stays in frame against the chaingun and imploder rows for the full 3500 ms but leaves in the disc and grenade rows within about 1.5 s.

## Stills

`c3_*`: taken from the capture's frame directory; frames at 60 fps (frame f is at raw ms 1000 f / 60), no speed keys.

| capture | frame | shows |
|---|---|---|
| `c3_disc_launcher_l` | 44 | the expanding dome, the shielded medium thrown left, in the 1024x720 frame |
| `c3_thumper` | 46 | the thumper's yellow burst on the medium's shield |

Still to be taken from the new first-person captures, one per capture at its first hit, each to show the target drawn ahead:

| capture | raw | should show |
|---|---|---|
| `c2_disc_launcher_m` | 550 | the first disc's burst on the light |
| `c2_grenade_launcher_m` | 600 | the first shell's burst on the light |
| `c2_chaingun_m` | 990 | the first round on the light |
| `c2_imploder_m` | 1060 | the first implosion on the light |
| `c2x_disc_launcher_m` | 540 | the first disc's burst on the medium |
| `c2x_shuriken_launcher_m` | 540 | the first shuriken hit, no blast |
| `c2x_imploder_m` | 1060 | the first implosion on the medium |
| `c2x_impaler_m` | 560 | the first impaler hit |

# Video 10, points 5 and 6: unique weapons and slots per suit (scenes s4a–s4c, s5_merc, s5_core, s5_deep)

`orbits.sh` runs six scene_replay scenes in `ctf` on `ubd_stalactite_s`, checks them and writes six orbit captures to `generated/advent/10/`. `ORBITS_CHECKS_ONLY=1 tools/capture/advent/10/orbits.sh` stops before the captures. Times follow the time rule of point 1.

## Scenes

All suits stand at their spawn on the north terrace, yaw −90 (south, over the drop), pitch 10, floor 186670; the orbit centre is (−82000, 256000). In the `s5_*` rows the light stands at x −80000, the medium at −82000 and the heavy at −84000 (y 256000), so from behind (north) they read light, medium, heavy from left to right; each carries a saved loadout of `configs/default.loadouts.cfg` with its melee in hand (slot 0).

| scene | what happens |
|---|---|
| `s4a` | A DEEP light carrying the railgun in the arm slot (`--arm-item weapon`, sixth `--weapons` token) switches to it at 800 and fires once at 1800. |
| `s4b` | A MERC medium (agent 1, 1.6 m west) draws the revolver at 500 and fires at 1300; then the CORE medium (the ego) draws the shotgun at 2000 and fires at 2800. |
| `s4c` | A DEEP heavy (the ego) fires the mortar at 1300; a second DEEP heavy (agent 1, 1.6 m west) draws the boom blaster at 2000 and fires at 2800. A heavy has one large slot, so two heavies are needed. |
| `s5_merc` | MERC (team 0) agents 1–3: light loadout 1 (LD), medium loadout 2 (MD), heavy loadout 3 (HoF). The ego (a CORE light) is parked at (40000, 285000) on the gangway. |
| `s5_core` | CORE (team 1): the ego is the medium, loadout 5 (Grapple); agent 1 the light, loadout 4 (Bounce Cap); agent 2 the heavy, loadout 6 (Protector). |
| `s5_deep` | DEEP (team 2): the ego is the medium, loadout 8 (Clear); agent 1 the light, loadout 7 (Cap); agent 2 the heavy, loadout 9 (HO). |

## Measured results (scene ms)

From the planning probes; agent 0 is the ego.
- `s4a`: the light switches to the arm at 800; the railgun fires a slug at 1810 and the light ends with the railgun in hand and 2 slugs left.
- `s4b`: the MERC's revolver fires at 1310 (`bullet_heavy`); the CORE's shotgun fires 8 pellets at 2810. Neither suit moves; nobody is hurt.
- `s4c`: the mortar fires at 1310, flies out over the drop and bursts 114 m south at 2810, out of the shot. The boom blaster fires 7 `shockwave` rounds at 2810; its recoil moves its heavy 0.6 m north, to (−83578, 256603). Nobody is hurt.
- `s5_merc`, `s5_core`, `s5_deep`: each suit stands still with its melee in hand for the whole scene (measured on this tree).
- Orbit clearance: every sample (every 250 ms along every orbit) has the eye at least 1.9 m over the floor and 30.6 m under the ceiling, with a clear line to the orbited suit and, in 4b and 4c, to its partner.

## Checks

Whole trace lines; `orbits.sh` runs all nineteen before the first capture and stops with `orbits: scene <name>: expected '<line>'`.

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
| `s5_merc` | `agent 1 0 -80000 256000 186670 0 0 0 500 500 1000 0 speed_lance 3 grenade 0 0 0 0 0 0 0` |
| `s5_merc` | `agent 2 0 -82000 256000 186670 0 0 0 1500 500 2000 0 shock_baton 4 weapon 0 0 0 0 0 0 0` |
| `s5_merc` | `agent 3 0 -84000 256000 186670 0 0 0 3500 500 4000 0 buckler 5 grenade 0 0 0 0 0 0 0` |
| `s5_core` | `agent 0 1 -82000 256000 186670 0 0 0 1500 500 2000 0 speed_lance 4 grapple 0 0 0 0 0 0 0` |
| `s5_core` | `agent 1 1 -80000 256000 186670 0 0 0 500 500 1000 0 speed_lance 3 grenade 0 0 0 0 0 0 0` |
| `s5_core` | `agent 2 1 -84000 256000 186670 0 0 0 3500 500 4000 0 buckler 1 protector 0 0 0 0 0 0 0` |
| `s5_deep` | `agent 0 2 -82000 256000 186670 0 0 0 1500 500 2000 0 sword 4 grenade 0 0 0 0 0 0 0` |
| `s5_deep` | `agent 1 2 -80000 256000 186670 0 0 0 500 500 1000 0 speed_lance 3 grenade 0 0 0 0 0 0 0` |
| `s5_deep` | `agent 2 2 -84000 256000 186670 0 0 0 3500 500 4000 0 buckler 5 grenade 0 0 0 0 0 0 0` |

All nineteen pass.

## Captures

All use config dir `generated/advent/10/config`, size 1536x1080 and recording ms from 0. With the suits facing south, θ = −90° is the front and 90° the back.

| name | scene | track | to (recording ms) | HUD | orbit |
|---|---|---|---|---|---|
| `c4a` | `s4a` | `s4a` | 3600 | `keys` | 270° from behind-left (45°) through the front (−90° at 1800, the shot) to behind-right |
| `c4b` | `s4b` | `s4bc` | 4500 | `no` | radius 5500, round the east suit; shots at θ −33° (1300) and −123° (2800) |
| `c4c` | `s4c` | `s4c` | 4500 | `no` | 270° round the east heavy from behind (55° at the mortar's 1300) through its east side (−35° at the boom blaster's 2800, 55° off the firing direction so the shockwave crosses the frame) to front-left (−137°); the boom heavy 1.6 m west stays in frame |
| `c5_merc` | `s5_merc` | `s5_merc` | 3000 | `no` | 270° from front-left (−45°) round the back (90° at 1500) to front-right, 6 m out and 1.5 m up, round agent 2 (the medium) |
| `c5_core` | `s5_core` | `s5_row` | 3000 | `no` | as `c5_merc`, round the ego (the medium) |
| `c5_deep` | `s5_deep` | `s5_row` | 3000 | `no` | as `c5_core` |

Raw lengths (ffprobe): `c4a` 3.617 s, `c4b` and `c4c` 4.517 s; `c5_merc`, `c5_core` and `c5_deep` are expected at 3.017 s (not yet measured). Radius 6000 keeps the eye at least 4 m from each end suit (2 m off centre); the floor is flat within 7 m of the centre and the ceiling at least 32.5 m above (planning probe).

## Stills

Frames at 60 fps (frame f is at raw ms 1000 f / 60), no speed keys. Every suit is whole in frame in every still, so no framing fallback was needed (radius and height stand).

| capture | frame | raw ms | shows |
|---|---|---|---|
| `c4a` | 54 | 900 | the light from its left front, the railgun coming out on its arm |
| `c4a` | 126 | 2100 | the slug's trail leaving, side-on |
| `c4b` | 78 | 1300 | the MERC's revolver shot, both suits in frame |
| `c4b` | 168 | 2800 | the CORE's shotgun blast |
| `c4c` | 78 | 1300 | the mortar leaving the first heavy |
| `c4c` | 168 | 2800 | the boom blaster's shockwave |
| `c5_merc`, `c5_core`, `c5_deep` | 90 | 1500 | to be taken: the row from behind, light, medium, heavy from left to right, each suit's mounted weapons on its back and hips |

The first `c4c` used the `s4bc` track, which faced the boom blaster's shot head-on at 2800 against the darkest cave wall; it has its own track `s4c.track.ubd` now (angles in the captures table).

## Lesson

`lesson.json` holds the title card, 20 segments (splits and grids, no outro, no coda) and the summary, in six points: "categories", "main lines", "main line alts", "in every size", "unique weapons", "slots per suit".

- Point 1 (segments 1–5): `c1a_fp` and its third-person repeat `c1a` joined by a cut, then `c1b_fp`, `c1c_fp` (first person only) and `c1d` (third person only; the `x0.1` slow mark 1350–2200); spans in point 1's table. Bodies grow by one category per category: "large", then "medium", "small", "side arm".
- Point 2 (segments 6–9): splits `c2_disc_launcher_m`, `c2_grenade_launcher_m`, `c2_chaingun_m`, `c2_imploder_m`; bodies grow "disc: all-rounder", "grenades: area denial", "chaingun: sustain", "imploder: burst".
- Point 3 (segments 10–11): 2-tile grids `[c2x_disc_launcher_m, c2x_shuriken_launcher_m]` (body "shuriken") and `[c2x_imploder_m, c2x_impaler_m]` (body "impaler"), each with the note "no splash", "more dps". A 1536x1080 capture in a 2-tile cell is fitted to 764 x 536.
- Point 4 (segments 12–14): the 4 x 4 grid as before; body "main-line weapons", "exist in every size", "=> pick your priorities"; note "discs scale damage", "grenades scale damage", "chaingun scales RoF", "imploder scales burst", a blank line, "other stats remain".
- Point 5 (segments 15–17): `c4a`–`c4c`, bodies "railgun (arm only)", then "revolver (side arm)", "shotgun (side arm)", then "mortar (large)", "boom blaster (large)"; the note "slugs regrow" on segment 15.
- Point 6 (segments 18–20): `c5_merc`, `c5_core`, `c5_deep` (100–3000), each with "light: side arm, small", "medium: + medium", "heavy: + large".
- Summary rows: "categories", "main lines", "unique weapons", "slots (light)", "slots (medium)", "slots (heavy)".
- Expected length: 2000 + 1500 + 53943 + 7000 + 4000 − 9 x 300 = 65743 ms (`lesson.expected_length_ms` over this `lesson.json` gives the same). The cut with `c1c_fp` to 4050 measured 66850 ms against an expected 66843.
- `python3 tools/capture/advent/lesson.py 10 --dry-run` passes its load checks; until the new captures exist it stops with `lesson: missing ...` (exit 3) for each.
- Render, from the main checkout after `cats.sh`, `lines.sh` and `orbits.sh` have run:

```sh
python3 tools/capture/advent/lesson.py 10
```
