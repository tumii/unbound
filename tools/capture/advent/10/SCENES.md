# Video 10, point 1: the four weapon categories (scenes 1a–1d)

`cats.sh` runs four scene_replay scenes in `ctf` on `ubd_stalactite_s`, checks them and writes four captures to `generated/advent/10/` (helpers in `scene_lib.sh`; `scene10_map` selects another map). `CATS_CHECKS_ONLY=1 tools/capture/advent/10/cats.sh` runs the scenes and checks and stops before the captures.

## Time rule

`--do` times are scene ms. In `ctf` the trace starts after the pre-roll: its first `tick` line reads 3020000000, and a world at scene time P carries `tick` (P + 3010) ms. Captures (`--capture-from/to`) and track keys take recording ms = scene ms − 10. "At P" below is scene time P.

## Map frame

World mm on the north (DEEP, team 2) bastion. The flag sits at (0, 237000), z 186670. The terrace spans x −98…+37 m, y 246…290 m; its floor is 186.67 m from the front edge back to y 261, falling to 183.33 m at the back. The gangway runs along y = 285 m (floor 183.33 m, ceiling 211–222 m) to the ramp head at x ≈ 217–270 m. The serpentine's top strip runs west of the terrace (y 241–249 m), with a drop of more than 30 m south of it.

## Scenes

The DEEP heavy "Bastion" (team 2, agent 0, the viewer) carries buckler, shotgun (slot 1), impaler S (2), disc launcher M (3) and mortar (4). Its CORE (team 1) attackers are agent 1, and agent 2 in `s1a`.

- **`s1a`, large:** the Bastion stands at the terrace's back at the gangway's west end (33000, 278000) with the mortar, looks yaw 3.75, pitch 11.25 and fires at 750 east along the gangway. Two lights (Runner1, Runner2) climb the ramp and turn west onto the gangway (at 3850 and 4440). The mortar fires at 760; at 1300 the runners are still on the ramp (z 176–178 m); at 3700 the shell bursts at (218461, 283591, 184191) beside both, each takes 1000 and dies.
- **`s1b`, medium:** the Bastion stands at the terrace's west edge (−55000, 251000) with the disc M, leading its aim on the climber, a medium walking east along the strip from (−95000, 245000). The disc fires at 5260 and hits at 5310 at (−53947, 245000): 31 projectile plus 623 explosion; the climber survives. The push throws it south-east off the strip by about 5800; at 7000 it is at (−47316, 229276), z 173.6 m, and at 9000 at (−40293, 211738), z 129.6 m, 57 m under the terrace, falling. Its fall damage comes at 10270, after the scene's end.
- **`s1c`, small:** the Bastion stands near the terrace's front (25000, 252000) with the impaler S, leading its aim on the light (60 % armour) that runs, jumps at 500, jets and thrusts up, and fires its thumper straight down at 800 to boost up the cliff. The thumper fires at 810; the light reaches its apex of 202.5 m at 4660. The impaler rounds fire at 5510 and 5810; the first hits at 5850 (401), the second at 6070 (211) and kills the light in mid-air, about 17 m in front of the terrace edge (at 6000 it is at (43330, 228651), about 194 m).
- **`s1d`, side arm:** the Bastion stands at (3000, 257000) facing south (yaw −90) with the disc M. The capper (light, 40 % armour, shield 0) spawns 9 m over the gangway at (−3000, 283000, 192000) and jets and dashes forward toward the flag. At 1400 the Bastion turns to it and switches to the shotgun (in hand from 1450); at 1390 the capper is 5.8 m away at 14.4 m/s. At 1710 all 8 pellets fire, six hit for 32 and one for 8, and the capper, 4.0 m away at (−1034, 256859), dies on that tick.

The staged health (1c's 60 % armour, 1d's 40 % armour and zero shield) is not stated on screen.

Margins (each variant reaches the same outcome): 1b fire 5000 and 5500; 1c first round 5250 and 5750, each with a second 300 ms later; 1d turn 1300 and 1500, firing 300 ms later.

## Checks

Before any capture each trace must hold these lines, exactly as in `cats.sh`; a failure prints `cats: scene <name>: expected '<line>'`. `s1b`'s agent line is the climber at 9000, 57 m under the terrace and falling; `s1d`'s first agent line is the Bastion holding the shotgun, its second the capper 4 m from it the tick before the blast.

| scene | line |
|---|---|
| `s1a` | `event fire 0 0 mortar` |
| `s1a` | `event explosion 0 0 mortar 218461 283591 184191` |
| `s1a` | `event death 0 1` |
| `s1a` | `event death 0 2` |
| `s1b` | `event fire 0 0 disc` |
| `s1b` | `event explosion 0 0 disc -54008 245567 182806` |
| `s1b` | `event damage 0 1 623 explosion` |
| `s1b` | `agent 1 1 -40293 211738 129601 3412 -8533 -31062 1346 0 2000 3 disc_launcher_m 4 grenade 0 0 0 0 0 0 0` |
| `s1c` | `event fire 0 0 bolt` |
| `s1c` | `event fire 0 1 bolt` |
| `s1c` | `event damage 0 1 401 projectile` |
| `s1c` | `event damage 0 1 211 projectile` |
| `s1c` | `event death 0 1` |
| `s1d` | `event fire 0 0 bullet_light` |
| `s1d` | `event death 0 1` |
| `s1d` | `agent 0 2 3000 257000 186670 0 0 0 3500 500 4000 1 shotgun 5 grenade 0 0 0 0 0 0 0` |
| `s1d` | `agent 1 1 -1034 256859 186670 702 -8605 6 200 0 225 2 disc_launcher_s 3 grenade 0 0 0 0 0 0 0` |

## Captures

All use config dir `generated/advent/10/config`, size 1536x1080 and HUD `keys`.

| name | scene | track | from–to (recording ms) | raw length |
|---|---|---|---|---|
| `c1a` | `s1a` | `s1a` | 0–4400 | 4.417 s |
| `c1b` | `s1b` | `s1b` | 3800–7600 | 3.817 s |
| `c1c` | `s1c` | `s1c` | 3500–6050 | about 2.567 s (expected; 3.317 s at 3500–6800 before the change below) |
| `c1d` | `s1d` | `s1d` | 0–2400 | 3.200 s (slowed) |

- `s1a`: over the Bastion's right shoulder, then at rec 1300 a cut to a fov-20 telephoto from (40000, 283000, 190000) down the gangway at the burst point; Runner1 comes into sight from about 2900, Runner2 from about 3500.
- `s1b`: a fixed eye over the drop east of the strip at (−20000, 232000, 193000), looking west; the climber is thrown off the strip and falls toward the frame's lower left.
- `s1c`: over the Bastion's right shoulder, its view yaw following the light.
- `s1d`: a fixed eye south-west of the Bastion at (−4000, 249000, 188500), 1.8 m over the flag's overhang, slowed to 10 % from rec 1350 (ramp 40) back to 100 % at rec 1460 (ramp 40). Its 10 % stretch, as L-10-asm's `slow` mark needs it, runs from raw frame 89 (1483 ms at 60 fps), the first with the Bastion turned to the capper, to raw frame 118 (about 1967 ms), the frame after the draw (done at rec 1440, about 500 raw ms after the turn at 10 %). The playback stays at 10 % to rec 1460 (about raw 2150) and ramps back to 100 % over 40 rec ms (to about raw 2250); the ramp is not part of the stretch.

## Stills

Extracted with `ffmpeg -ss` (`c1a`–`c1c`) or taken from the capture's frame directory (`c1d`); frames at 60 fps. In `c1a`–`c1c` raw ms = recording ms − from; in `c1d` the frames are found by stepping (ISSUE 26-12-08-03).

| capture | raw | shows | frame |
|---|---|---|---|
| `c1a` | 800 | the Bastion's shoulder and raised mortar low in the frame, the gangway ahead, the shell leaving | 48 |
| `c1a` | 3290 | the telephoto down the gangway, Runner1 near its far end | 197 |
| `c1a` | 3830 | the burst's dome filling the far end of the gangway at the runners | 230 |
| `c1b` | 1500 | the disc's burst at the climber on the strip, the Bastion on the terrace edge above | 90 |
| `c1b` | 3200 | the climber in the air over the drop | 192 |
| `c1c` | 2340 | the light ahead of and above the Bastion at the first hit | 140 |
| `c1c` | 2520 | the second hit, the light in mid-air in front of the terrace edge | 151 |
| `c1d` | 1833 | the Bastion turned toward the capper, the shotgun half drawn | 110 |
| `c1d` | 2533 | the blast at the capper 4 m in front of the Bastion | 152 |

`c1c` deviates from the planned capture window: it ends at rec 6050 (last raw frame 153) instead of 6800. When the light dies, `aim_lead` loses its target and from raw frame 154 the follow camera snaps about 90° to the gangway wall and holds there, so the old window spent its last 0.75 s away from the death. The capture now ends on the kill. For the same reason the second-hit still is at raw 2520 (frame 151, the kill-feed line's first frame, the light still in frame), not 2560.

No framing fallback was needed: Runner1 is visible at `c1a` raw 3290, the light is in frame at `c1c` raw 2340, and the Bastion hides the capper in neither `c1d` still.

# Video 10, points 2 and 3: the main lines in every size (scenes s2_*, s3_*)

`lines.sh` runs 21 scene_replay scenes in `ctf` on `ubd_stalactite_s`, checks them and writes 21 captures to `generated/advent/10/`. `LINES_CHECKS_ONLY=1 tools/capture/advent/10/lines.sh` runs the scenes and checks and stops before the captures. The time rule above holds.

## Set-up

All scenes stand on the north (DEEP, team 2) bastion. The target (CORE, team 1, agent 1, yaw 90) stands at (−32000, 243500), z 186670, on the serpentine's top, 2 m north of a 34 m drop (y 241.5 m). The shooter (DEEP, agent 0, the viewer) stands 15 m north of it at (−32000, 258500). Every shooter first runs `aim_at:1@0`.

Fire pattern: `fire` taps every 100 ms from 500 (to 500 + length − 100); the chainguns (S, M, L) and the pistol use one `fire_hold` of the full length at 500.

## Scenes

- **Point 2, `s2_<w>`:** a DEEP medium "Keeper" (sword, pistol, `<w>`, slot 2, `--until 6500`, fire length 5000) shoots at a CORE light "Runner" with `shield=0` (500 armour). `w` is `disc_launcher_m`, `grenade_launcher_m`, `chaingun_m`, `imploder_m`, `shuriken_launcher_m` or `impaler_m`.
- **Point 3, `s3_<w>`:** a DEEP heavy "Bastion" (buckler, `<w>`, slot 1, `--until 4000`, fire length 3000) shoots at a full-health CORE medium "Climber". `w` is one of the 15 grid weapons, row-major (rows disc, grenades, chaingun, imploder; columns side arm, small, medium, large): U (no scene), `disc_launcher_s`, `disc_launcher_m`, `disc_launcher_l`; `thumper`, `grenade_launcher_s`, `grenade_launcher_m`, `grenade_launcher_l`; `pistol`, `chaingun_s`, `chaingun_m`, `chaingun_l`; `imploder_xs`, `imploder_s`, `imploder_m`, `imploder_l`.

Since the blast push, one disc M blast throws a full-health light 30 m off the edge, so the point 2 light has no shield.

## Measured results (scene ms)

Point 2:
- `s2_disc_launcher_m`: fires at 510; at 610 it hits for 36 + 464 and the light dies on the spot.
- `s2_grenade_launcher_m`: the first shell bursts at the light at 710 (3 + 154) and throws it south, off the edge and up over the drop. It leaves the frame by 1000 and is alive at the end of the scene (not checked by the script).
- `s2_chaingun_m`: spins up and fires from 1000, 32 per round; the light dies in place at 1760 after 16 hits.
- `s2_imploder_m`: fires at 510, 710, 910 and 1110; the light dies at 1240 on the fifth damage tick (the first round's implosion at 1140 deals 299), inside one magazine.
- `s2_shuriken_launcher_m`: hits 500 at 610 with no blast; the light dies.
- `s2_impaler_m`: hits 401 at 640 and 99 at 840; the light dies.

Point 3 (every weapon fires and hits within 3 s; first damage):

| row | side arm | small | medium | large |
|---|---|---|---|---|
| disc | — | 600: 31 + 498 | 600: 38 + 623 | 600: 45 + 748 |
| grenades | 710: 4 + 188 | 710: 4 + 125 | 710: 4 + 155 | 710: 4 + 188 |
| chaingun | 520: 33 | 760: 33 | 1010: 33 | 1260: 33 |
| imploder | 640: 52 | 640: 52 | 640: 52 | 640: 52 |

The medium dies to the imploder S, M and L (at 3140, 2740 and 2150) and survives the other twelve. The bigger blasts throw it; no kill is required.

These figures come from the planning probes; `lines.sh` pins the lines below.

## Checks

Before any capture each trace must hold these lines, exactly as in `lines.sh`; a failure prints `lines: scene <name>: expected '<line>'`.

| scene | line |
|---|---|
| `s2_disc_launcher_m` | `event damage 0 1 464 explosion` |
| `s2_disc_launcher_m` | `event death 0 1` |
| `s2_grenade_launcher_m` | `event explosion 0 0 launcher_grenade -32010 243747 187366` |
| `s2_grenade_launcher_m` | `event damage 0 1 154 explosion` |
| `s2_chaingun_m` | `event damage 0 1 32 projectile` |
| `s2_chaingun_m` | `event death 0 1` |
| `s2_imploder_m` | `event explosion 0 0 bolt -31999 243791 187489` |
| `s2_imploder_m` | `event death 0 1` |
| `s2_shuriken_launcher_m` | `event damage 0 1 500 projectile` |
| `s2_shuriken_launcher_m` | `event death 0 1` |
| `s2_impaler_m` | `event damage 0 1 401 projectile` |
| `s2_impaler_m` | `event death 0 1` |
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

## Captures

All use config dir `generated/advent/10/config`, track `s2` and HUD `no`, recording ms from 0.

| names | scenes | size | to (recording ms) | raw length |
|---|---|---|---|---|
| `c2_<w>` (6) | `s2_<w>` | 1536x1080 | 2400 | 2.417 s (145 frames at 60 fps) |
| `c3_<w>` (15) | `s3_<w>` | 1024x720 | 3900 | 3.917 s (235 frames at 60 fps) |

The track `s2.track.ubd` is one fixed eye at (−14000, 251000, 190000), 4.3 m over the flag's overhang, looking west at (−32000, 251000, 186500), fov 70, side-on to the line of fire: the shooter is on the right and the target on the left, both slightly above the frame's centre. The thrown light in `c2_grenade_launcher_m` leaves the frame between 750 and 1000.

Played spans for L-10-asm (capture ms, from `in_ms` for `duration_ms`; the captures themselves are unchanged):

| tiles | in_ms | duration_ms | ends | why |
|---|---|---|---|---|
| `c2_disc_launcher_m`, `c2_shuriken_launcher_m` | 300 | 800 | 1100 | the kill is at 600; the Keeper turns toward the camera and fires out of frame from about 1170 |
| `c2_grenade_launcher_m` | 300 | 1200 | 1500 | the burst is at 700 and the thrown light leaves the frame by 1000 |
| `c2_chaingun_m` | 300 | 2000 | 2300 | the kill is at 1750 |
| `c2_imploder_m` | 300 | 2000 | 2300 | the kill is at 1230; the Keeper turns out of frame at about 2400 |
| `c2_impaler_m` | 300 | 650 | 950 | the kill is at 830; the Keeper turns out of frame from about 970 |
| `c3_disc_launcher_s/m/l` | 300 | 1000 | 1300 | the hit is at 590; the medium is thrown out of frame by about 1000 |
| `c3_thumper`, `c3_grenade_launcher_s/m/l` | 300 | 1300 | 1600 | the burst is at 700; the medium leaves the frame at about 1170 to 1500 |
| `c3_pistol`, `c3_chaingun_s/m/l`, `c3_imploder_xs/s/m/l` | 300 | 3500 | 3800 | the medium stays in frame; the imploder S, M and L kill it by 3130 |

Deviation made on the art critic's blocker (point 3 disc and grenade rows) and finding (point 2): the first captures showed, past the spans above, the medium gone from frame while the heavy kept firing at its own feet (self-damage 1299, 1549 and 1451 in the disc row; the thumper's fourth shell bursts at its own feet) and the Keeper turning and firing out of frame after the kill. The spans are cut per row rather than stopping the fire, so no scene, check or capture window changed and no check line moved. A single span for the whole grid is not possible: the medium stays in frame against the chaingun and imploder rows for the full 3500 ms but leaves in the disc and grenade rows within about 1.5 s.

## Stills

Taken from the capture's frame directory; frames at 60 fps (frame f is at raw ms 1000 f / 60), no speed keys. Shooter on the right, target on the left; neither is cut by the frame edge in any still, so no framing fallback was needed (`fov 70` stands). Every still is at least four frames after the hit (the scene times are 10 ms later than the recording times, and the effects need a few frames to read), so each shows the weapon's effect on the target and not the round in flight.

| capture | frame | shows |
|---|---|---|
| `c2_disc_launcher_m` | 44 | the disc's blue dome with the light breaking at its rim |
| `c2_grenade_launcher_m` | 48 | the yellow burst dome at the edge, the light thrown up and left |
| `c2_chaingun_m` | 110 | the tracer on, the light splitting at the waist |
| `c2_imploder_m` | 80 | the red implosion sphere at full size, the light in fragments |
| `c2_shuriken_launcher_m` | 44 | the light cut in two at the waist, no blast |
| `c3_disc_launcher_l` | 44 | the expanding dome, the shielded medium thrown left, in the 1024x720 frame |
| `c3_thumper` | 46 | the thumper's yellow burst on the medium's shield |

# Video 10, points 4 and 5: unique weapons and slots per suit (scenes s4a–s4c, s5a–s5c)

`orbits.sh` runs six scene_replay scenes in `ctf` on `ubd_stalactite_s`, checks them and writes six orbit captures to `generated/advent/10/`. `ORBITS_CHECKS_ONLY=1 tools/capture/advent/10/orbits.sh` stops before the captures. Times follow the time rule of point 1.

## Scenes

All suits stand at their spawn on the north terrace, yaw −90 (south, over the drop), pitch 10, floor 186670; the orbit centre is (−82000, 256000).

| scene | what happens |
|---|---|
| `s4a` | A DEEP light carrying the railgun in the arm slot (`--arm-item weapon`, sixth `--weapons` token) switches to it at 800 and fires once at 1800. |
| `s4b` | A MERC medium (agent 1, 1.6 m west) draws the revolver at 500 and fires at 1300; then the CORE medium (the ego) draws the shotgun at 2000 and fires at 2800. |
| `s4c` | A DEEP heavy (the ego) fires the mortar at 1300; a second DEEP heavy (agent 1, 1.6 m west) draws the boom blaster at 2000 and fires at 2800. A heavy has one large slot, so two heavies are needed. |
| `s5a` | A MERC light (agent 1) stands with the sword in hand. The ego is parked 120 m away at (40000, 285000) on the gangway: a team-0 ego leaves the trace after 110 ms. |
| `s5b` | A CORE medium stands with the sword in hand (default loadout: sword, pistol, chaingun S, disc M). |
| `s5c` | A DEEP heavy stands with the sword in hand (default loadout: sword, shotgun, chaingun S, disc M, mortar). |

## Measured results (scene ms)

From the planning probes; agent 0 is the ego.
- `s4a`: the light switches to the arm at 800; the railgun fires a slug at 1810 and the light ends with the railgun in hand and 2 slugs left.
- `s4b`: the MERC's revolver fires at 1310 (`bullet_heavy`); the CORE's shotgun fires 8 pellets at 2810. Neither suit moves; nobody is hurt.
- `s4c`: the mortar fires at 1310, flies out over the drop and bursts 114 m south at 2810, out of the shot. The boom blaster fires 7 `shockwave` rounds at 2810; its recoil moves its heavy 0.6 m north, to (−83578, 256603). Nobody is hurt.
- `s5a`–`s5c`: each suit stands still with the sword in hand for the whole scene.
- Orbit clearance: every sample (every 250 ms along every orbit) has the eye at least 1.9 m over the floor and 30.6 m under the ceiling, with a clear line to the orbited suit and, in 4b and 4c, to its partner.

## Checks

Whole trace lines; `orbits.sh` runs all thirteen before the first capture and stops with `orbits: scene <name>: expected '<line>'`.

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

All thirteen pass.

## Captures

All use config dir `generated/advent/10/config`, size 1536x1080 and recording ms from 0. With the suits facing south, θ = −90° is the front and 90° the back.

| name | scene | track | to (recording ms) | HUD | orbit |
|---|---|---|---|---|---|
| `c4a` | `s4a` | `s4a` | 3600 | `keys` | 270° from behind-left (45°) through the front (−90° at 1800, the shot) to behind-right |
| `c4b` | `s4b` | `s4bc` | 4500 | `no` | radius 5500, round the east suit; shots at θ −33° (1300) and −123° (2800) |
| `c4c` | `s4c` | `s4c` | 4500 | `no` | 270° round the east heavy from behind (55° at the mortar's 1300) through its east side (−35° at the boom blaster's 2800, 55° off the firing direction so the shockwave crosses the frame) to front-left (−137°); the boom heavy 1.6 m west stays in frame |
| `c5a` | `s5a` | `s5a` | 3000 | `no` | 270° from front-left (−45°) round the back (90° at 1500), round agent 1 |
| `c5b` | `s5b` | `s5` | 3000 | `no` | as `c5a`, round the ego |
| `c5c` | `s5c` | `s5` | 3000 | `no` | as `c5a`, round the ego |

Raw lengths (ffprobe): `c4a` 3.617 s, `c4b` and `c4c` 4.517 s, `c5a`, `c5b` and `c5c` 3.017 s.

## Stills

Extracted with `ffmpeg -ss` (`c1a`–`c1c`) or taken from the capture's frame directory (`c1d`); frames at 60 fps. In `c1a`–`c1c` raw ms = recording ms − from; in `c1d` the frames are found by stepping (ISSUE 26-12-08-03).

| capture | raw | shows | frame |
|---|---|---|---|
| `c1a` | 800 | the Bastion's shoulder and raised mortar low in the frame, the gangway ahead, the shell leaving | 48 |
| `c1a` | 3290 | the telephoto down the gangway, Runner1 near its far end | 197 |
| `c1a` | 3830 | the burst's dome filling the far end of the gangway at the runners | 230 |
| `c1b` | 1500 | the disc's burst at the climber on the strip, the Bastion on the terrace edge above | 90 |
| `c1b` | 3200 | the climber in the air over the drop | 192 |
| `c1c` | 2340 | the light ahead of and above the Bastion at the first hit | 140 |
| `c1c` | 2520 | the second hit, the light in mid-air in front of the terrace edge | 151 |
| `c1d` | 1833 | the Bastion turned toward the capper, the shotgun half drawn | 110 |
| `c1d` | 2533 | the blast at the capper 4 m in front of the Bastion | 152 |

`c1c` deviates from the planned capture window: it ends at rec 6050 (last raw frame 153) instead of 6800. When the light dies, `aim_lead` loses its target and from raw frame 154 the follow camera snaps about 90° to the gangway wall and holds there, so the old window spent its last 0.75 s away from the death. The capture now ends on the kill. For the same reason the second-hit still is at raw 2520 (frame 151, the kill-feed line's first frame, the light still in frame), not 2560.

No framing fallback was needed: Runner1 is visible at `c1a` raw 3290, the light is in frame at `c1c` raw 2340, and the Bastion hides the capper in neither `c1d` still.

# Video 10, points 2 and 3: the main lines in every size (scenes s2_*, s3_*)

`lines.sh` runs 21 scene_replay scenes in `ctf` on `ubd_stalactite_s`, checks them and writes 21 captures to `generated/advent/10/`. `LINES_CHECKS_ONLY=1 tools/capture/advent/10/lines.sh` runs the scenes and checks and stops before the captures. The time rule above holds.

## Set-up

All scenes stand on the north (DEEP, team 2) bastion. The target (CORE, team 1, agent 1, yaw 90) stands at (−32000, 243500), z 186670, on the serpentine's top, 2 m north of a 34 m drop (y 241.5 m). The shooter (DEEP, agent 0, the viewer) stands 15 m north of it at (−32000, 258500). Every shooter first runs `aim_at:1@0`.

Fire pattern: `fire` taps every 100 ms from 500 (to 500 + length − 100); the chainguns (S, M, L) and the pistol use one `fire_hold` of the full length at 500.

## Scenes

- **Point 2, `s2_<w>`:** a DEEP medium "Keeper" (sword, pistol, `<w>`, slot 2, `--until 6500`, fire length 5000) shoots at a CORE light "Runner" with `shield=0` (500 armour). `w` is `disc_launcher_m`, `grenade_launcher_m`, `chaingun_m`, `imploder_m`, `shuriken_launcher_m` or `impaler_m`.
- **Point 3, `s3_<w>`:** a DEEP heavy "Bastion" (buckler, `<w>`, slot 1, `--until 4000`, fire length 3000) shoots at a full-health CORE medium "Climber". `w` is one of the 15 grid weapons, row-major (rows disc, grenades, chaingun, imploder; columns side arm, small, medium, large): U (no scene), `disc_launcher_s`, `disc_launcher_m`, `disc_launcher_l`; `thumper`, `grenade_launcher_s`, `grenade_launcher_m`, `grenade_launcher_l`; `pistol`, `chaingun_s`, `chaingun_m`, `chaingun_l`; `imploder_xs`, `imploder_s`, `imploder_m`, `imploder_l`.

Since the blast push, one disc M blast throws a full-health light 30 m off the edge, so the point 2 light has no shield.

## Measured results (scene ms)

Point 2:
- `s2_disc_launcher_m`: fires at 510; at 610 it hits for 36 + 464 and the light dies on the spot.
- `s2_grenade_launcher_m`: the first shell bursts at the light at 710 (3 + 154) and throws it south, off the edge and up over the drop. It leaves the frame by 1000 and is alive at the end of the scene (not checked by the script).
- `s2_chaingun_m`: spins up and fires from 1000, 32 per round; the light dies in place at 1760 after 16 hits.
- `s2_imploder_m`: fires at 510, 710, 910 and 1110; the light dies at 1240 on the fifth damage tick (the first round's implosion at 1140 deals 299), inside one magazine.
- `s2_shuriken_launcher_m`: hits 500 at 610 with no blast; the light dies.
- `s2_impaler_m`: hits 401 at 640 and 99 at 840; the light dies.

Point 3 (every weapon fires and hits within 3 s; first damage):

| row | side arm | small | medium | large |
|---|---|---|---|---|
| disc | — | 600: 31 + 498 | 600: 38 + 623 | 600: 45 + 748 |
| grenades | 710: 4 + 188 | 710: 4 + 125 | 710: 4 + 155 | 710: 4 + 188 |
| chaingun | 520: 33 | 760: 33 | 1010: 33 | 1260: 33 |
| imploder | 640: 52 | 640: 52 | 640: 52 | 640: 52 |

The medium dies to the imploder S, M and L (at 3140, 2740 and 2150) and survives the other twelve. The bigger blasts throw it; no kill is required.

These figures come from the planning probes; `lines.sh` pins the lines below.

## Checks

Before any capture each trace must hold these lines, exactly as in `lines.sh`; a failure prints `lines: scene <name>: expected '<line>'`.

| scene | line |
|---|---|
| `s2_disc_launcher_m` | `event damage 0 1 464 explosion` |
| `s2_disc_launcher_m` | `event death 0 1` |
| `s2_grenade_launcher_m` | `event explosion 0 0 launcher_grenade -32010 243747 187366` |
| `s2_grenade_launcher_m` | `event damage 0 1 154 explosion` |
| `s2_chaingun_m` | `event damage 0 1 32 projectile` |
| `s2_chaingun_m` | `event death 0 1` |
| `s2_imploder_m` | `event explosion 0 0 bolt -31999 243791 187489` |
| `s2_imploder_m` | `event death 0 1` |
| `s2_shuriken_launcher_m` | `event damage 0 1 500 projectile` |
| `s2_shuriken_launcher_m` | `event death 0 1` |
| `s2_impaler_m` | `event damage 0 1 401 projectile` |
| `s2_impaler_m` | `event death 0 1` |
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

## Captures

All use config dir `generated/advent/10/config`, track `s2` and HUD `no`, recording ms from 0.

| names | scenes | size | to (recording ms) | raw length |
|---|---|---|---|---|
| `c2_<w>` (6) | `s2_<w>` | 1536x1080 | 2400 | 2.417 s (145 frames at 60 fps) |
| `c3_<w>` (15) | `s3_<w>` | 1024x720 | 3900 | 3.917 s (235 frames at 60 fps) |

The track `s2.track.ubd` is one fixed eye at (−14000, 251000, 190000), 4.3 m over the flag's overhang, looking west at (−32000, 251000, 186500), fov 70, side-on to the line of fire: the shooter is on the right and the target on the left, both slightly above the frame's centre. The thrown light in `c2_grenade_launcher_m` leaves the frame between 750 and 1000.

Played spans for L-10-asm (capture ms, from `in_ms` for `duration_ms`; the captures themselves are unchanged):

| tiles | in_ms | duration_ms | ends | why |
|---|---|---|---|---|
| `c2_disc_launcher_m`, `c2_shuriken_launcher_m` | 300 | 800 | 1100 | the kill is at 600; the Keeper turns toward the camera and fires out of frame from about 1170 |
| `c2_grenade_launcher_m` | 300 | 1200 | 1500 | the burst is at 700 and the thrown light leaves the frame by 1000 |
| `c2_chaingun_m` | 300 | 2000 | 2300 | the kill is at 1750 |
| `c2_imploder_m` | 300 | 2000 | 2300 | the kill is at 1230; the Keeper turns out of frame at about 2400 |
| `c2_impaler_m` | 300 | 650 | 950 | the kill is at 830; the Keeper turns out of frame from about 970 |
| `c3_disc_launcher_s/m/l` | 300 | 1000 | 1300 | the hit is at 590; the medium is thrown out of frame by about 1000 |
| `c3_thumper`, `c3_grenade_launcher_s/m/l` | 300 | 1300 | 1600 | the burst is at 700; the medium leaves the frame at about 1170 to 1500 |
| `c3_pistol`, `c3_chaingun_s/m/l`, `c3_imploder_xs/s/m/l` | 300 | 3500 | 3800 | the medium stays in frame; the imploder S, M and L kill it by 3130 |

Deviation made on the art critic's blocker (point 3 disc and grenade rows) and finding (point 2): the first captures showed, past the spans above, the medium gone from frame while the heavy kept firing at its own feet (self-damage 1299, 1549 and 1451 in the disc row; the thumper's fourth shell bursts at its own feet) and the Keeper turning and firing out of frame after the kill. The spans are cut per row rather than stopping the fire, so no scene, check or capture window changed and no check line moved. A single span for the whole grid is not possible: the medium stays in frame against the chaingun and imploder rows for the full 3500 ms but leaves in the disc and grenade rows within about 1.5 s.

## Stills

Taken from the capture's frame directory; frames at 60 fps (frame f is at raw ms 1000 f / 60), no speed keys. Shooter on the right, target on the left; neither is cut by the frame edge in any still, so no framing fallback was needed (`fov 70` stands). Every still is at least four frames after the hit (the scene times are 10 ms later than the recording times, and the effects need a few frames to read), so each shows the weapon's effect on the target and not the round in flight.

| capture | frame | shows |
|---|---|---|
| `c2_disc_launcher_m` | 44 | the disc's blue dome with the light breaking at its rim |
| `c2_grenade_launcher_m` | 48 | the yellow burst dome at the edge, the light thrown up and left |
| `c2_chaingun_m` | 110 | the tracer on, the light splitting at the waist |
| `c2_imploder_m` | 80 | the red implosion sphere at full size, the light in fragments |
| `c2_shuriken_launcher_m` | 44 | the light cut in two at the waist, no blast |
| `c3_disc_launcher_l` | 44 | the expanding dome, the shielded medium thrown left, in the 1024x720 frame |
| `c3_thumper` | 46 | the thumper's yellow burst on the medium's shield |

# Video 10, points 4 and 5: unique weapons and slots per suit (scenes s4a–s4c, s5a–s5c)

`orbits.sh` runs six scene_replay scenes in `ctf` on `ubd_stalactite_s`, checks them and writes six orbit captures to `generated/advent/10/`. `ORBITS_CHECKS_ONLY=1 tools/capture/advent/10/orbits.sh` stops before the captures. Times follow the time rule of point 1.

## Scenes

All suits stand at their spawn on the north terrace, yaw −90 (south, over the drop), pitch 10, floor 186670; the orbit centre is (−82000, 256000).

| scene | what happens |
|---|---|
| `s4a` | A DEEP light carrying the railgun in the arm slot (`--arm-item weapon`, sixth `--weapons` token) switches to it at 800 and fires once at 1800. |
| `s4b` | A MERC medium (agent 1, 1.6 m west) draws the revolver at 500 and fires at 1300; then the CORE medium (the ego) draws the shotgun at 2000 and fires at 2800. |
| `s4c` | A DEEP heavy (the ego) fires the mortar at 1300; a second DEEP heavy (agent 1, 1.6 m west) draws the boom blaster at 2000 and fires at 2800. A heavy has one large slot, so two heavies are needed. |
| `s5a` | A MERC light (agent 1) stands with the sword in hand. The ego is parked 120 m away at (40000, 285000) on the gangway: a team-0 ego leaves the trace after 110 ms. |
| `s5b` | A CORE medium stands with the sword in hand (default loadout: sword, pistol, chaingun S, disc M). |
| `s5c` | A DEEP heavy stands with the sword in hand (default loadout: sword, shotgun, chaingun S, disc M, mortar). |

## Measured results (scene ms)

From the planning probes; agent 0 is the ego.
- `s4a`: the light switches to the arm at 800; the railgun fires a slug at 1810 and the light ends with the railgun in hand and 2 slugs left.
- `s4b`: the MERC's revolver fires at 1310 (`bullet_heavy`); the CORE's shotgun fires 8 pellets at 2810. Neither suit moves; nobody is hurt.
- `s4c`: the mortar fires at 1310, flies out over the drop and bursts 114 m south at 2810, out of the shot. The boom blaster fires 7 `shockwave` rounds at 2810; its recoil moves its heavy 0.6 m north, to (−83578, 256603). Nobody is hurt.
- `s5a`–`s5c`: each suit stands still with the sword in hand for the whole scene.
- Orbit clearance: every sample (every 250 ms along every orbit) has the eye at least 1.9 m over the floor and 30.6 m under the ceiling, with a clear line to the orbited suit and, in 4b and 4c, to its partner.

## Checks

Whole trace lines; `orbits.sh` runs all thirteen before the first capture and stops with `orbits: scene <name>: expected '<line>'`.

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

All thirteen pass.

## Captures

All use config dir `generated/advent/10/config`, size 1536x1080 and recording ms from 0. With the suits facing south, θ = −90° is the front and 90° the back.

| name | scene | track | to (recording ms) | HUD | orbit |
|---|---|---|---|---|---|
| `c4a` | `s4a` | `s4a` | 3600 | `keys` | 270° from behind-left (45°) through the front (−90° at 1800, the shot) to behind-right |
| `c4b` | `s4b` | `s4bc` | 4500 | `no` | radius 5500, round the east suit; shots at θ −33° (1300) and −123° (2800) |
| `c4c` | `s4c` | `s4c` | 4500 | `no` | 270° round the east heavy from behind (55° at the mortar's 1300) through its east side (−35° at the boom blaster's 2800, 55° off the firing direction so the shockwave crosses the frame) to front-left (−137°); the boom heavy 1.6 m west stays in frame |
| `c5a` | `s5a` | `s5a` | 3000 | `no` | 270° from front-left (−45°) round the back (90° at 1500), round agent 1 |
| `c5b` | `s5b` | `s5` | 3000 | `no` | as `c5a`, round the ego |
| `c5c` | `s5c` | `s5` | 3000 | `no` | as `c5a`, round the ego |

Raw lengths: not measured. The captures need a display, and the run that wrote this had none (`SDL_Init failed: No available video device`), so no capture, length or still exists yet. Expected from the 60 fps rule of the other points: 3.617 s, 4.517 s and 3.017 s.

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
| `c5a`, `c5b`, `c5c` | 90 | 1500 | the suit from behind, its mounted weapons on its back and hips |

The first `c4c` used the `s4bc` track, which faced the boom blaster's shot head-on at 2800 against the darkest cave wall; it has its own track `s4c.track.ubd` now (angles in the captures table).
