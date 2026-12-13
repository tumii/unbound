# Video 08, point 1: throw and place (scenes 1a–1d)

`throw.sh` runs four scene_replay scenes in `ctf` on `dangerous_crossing_t1`, checks them and writes eight captures to `generated/advent/08/` (helpers in `scene_lib.sh`; `scene08_map` selects another map for later points). `THROW_CHECKS_ONLY=1 tools/capture/advent/08/throw.sh` runs the scenes and checks and stops before the captures.

## Time rule

`--do` times are scene ms. In `ctf` the trace starts after the pre-roll: its first `tick` line reads 3020000000, and trace block k (the k-th `tick` line, from 0) is the world after scene tick k, scene time 10·(k+1) ms, `tick` value (3010 + 10·(k+1)) ms. Captures (`--capture-from/to`) and track keys take recording ms = scene ms − 10. "At P" below is scene time P.

## Scenes

The Clear is a team-2 medium with sword, pistol, `disc_launcher_s` and `grenade_launcher_m`, sticky explosive grenades, slot 3 (the launcher) in hand. The map's team-1 flag stand is at (−168800, −163656), z 119486, inside the team-1 flag building, whose lower tunnel runs along the building's axis (−0.8732, 0.4873).

- **`s1a`:** the Clear stands 26 m out along −axis and 10 m to the side, aims at the −axis lower door and fires the launcher at 500, 1000, 1500 and 2000; the rounds bank off the tunnel wall and burst at 1740, 2260, 2800 and 3300. The heavy "hof" (team 1, 10 % armour) on the stand takes 155, 155 and 141, backs out from 2400 and rests at (−174356, −159926) from 3500; the fourth burst misses it. The Clear taps the arm key at 2600; the sticky leaves at 3160 with `grenade_launcher_m` still current (pouch 4 to 3) and bursts at 5600 beside the −axis lower door.
- **`s1b`:** the heavy at 1a's retreat point; the spammer "spam" (team-2 medium, the Clear's loadout) on the −axis side fires four launcher shots at 500–2000 that take the heavy to armour 225, shield 0. The Clear at axis +30 m, lateral −8 m, holds the arm key from 200 to 2200; the sticky leaves at 2270 and kills the heavy at 4840 (225 damage).
- **`s1c`:** team 1 on the team-1 bridge, all facing along the deck (yaw 54.64, pitch −30): a light with a ground mine taps at 300, the medium "mark" with the marker at 800, the heavy "prot" with the protector at 1300. They land at 860, 1360 and 1860, each 2 m ahead of its owner on the deck; the mine arms before 4000.
- **`s1d`:** a team-2 light carrying the team-1 flag, 7 m inside the +axis upper door, taps the arm key at 300; the flag is thrown at 860 and rests on the slope at (−188190, −125507, 106810) from 4280.

## Checks

Before any capture each trace must hold these lines, exactly as in `throw.sh`; a failure prints `throw: scene <name>: expected '<line>'`.

| scene | line |
|---|---|
| `s1a` | `event damage 0 1 141 explosion` |
| `s1a` | `event explosion 0 3 launcher_grenade -168718 -163770 119526` |
| `s1a` | `event explosion 0 4 grenade -156063 -166793 120942` |
| `s1a` | `agent 0 2 -150545 -184680 117442 -7 48 -38 1500 500 2000 3 grenade_launcher_m 3 grenade 0 0 0 0 0 0 0` |
| `s1a` | `agent 1 1 -174356 -159926 119486 0 0 -32 350 49 4000 4 mortar 5 grenade 0 0 0 0 0 0 0` |
| `s1b` | `event fire 0 0 grenade` |
| `s1b` | `agent 1 1 -174403 -160177 119486 0 0 0 225 0 4000 4 mortar 5 grenade 0 0 0 0 0 0 0` |
| `s1b` | `event damage 0 1 225 explosion` |
| `s1b` | `event death 0 1` |
| `s1b` | `event explosion 0 0 grenade -175052 -160190 120771` |
| `s1c` | `deployable 1 0 mine -116213 -104845 100013 1 1` |
| `s1c` | `deployable 2 1 marker -113898 -101583 100063 100 0` |
| `s1c` | `deployable 3 2 protector -111583 -98321 100463 1500 0` |
| `s1d` | `event flag thrown 0 1 2` |
| `s1d` | `flag 0 1 dropped 0 -188190 -125507 106810` |

All four scenes and fifteen checks pass (`THROW_CHECKS_ONLY=1`).

## Captures and measured raw lengths (ffprobe)

All use config dir `generated/advent/08/config` (default bindings), 1536x1080. From–to are recording ms.

| name | scene | track | from–to | HUD | raw length |
|---|---|---|---|---|---|
| `c1a_pov` | `s1a` | `pov` | 300–3800 | `keys` | 3517 ms |
| `c1a_tp` | `s1a` | `s1a_tp` | 300–3800 | `keys` | 3517 ms |
| `c1a_in` | `s1a` | `s1a_in` | 0–3800 | `no` | 3817 ms |
| `c1b_pov` | `s1b` | `pov` | 0–2900 | `keys` | 2917 ms |
| `c1b_tp` | `s1b` | `s1b_tp` | 1500–5400 | `keys` | 2983 ms |
| `c1c` | `s1c` | `s1c` | 0–2600 | `no` | 2617 ms |
| `c1d_pov` | `s1d` | `pov` | 0–2500 | `keys` | 2517 ms |
| `c1d_tp` | `s1d` | `s1d_tp` | 0–4500 | `no` | remeasured after reshoot (about 4500 ms) |

## Cameras

- **`pov`:** agent 0 in first person.
- **`s1a_tp`:** follow agent 0, eye 1.2 m right, 3.5 m behind, 2.2 m up, looking 6 m ahead and 1.5 m up (the lower door).
- **`s1a_in`:** a fixed eye inside the lower tunnel, 12 m along +axis on its centre line (2.4 m inside the +axis door), 2.8 m over the floor, looking at the stand.
- **`s1b_tp`:** follow agent 0, eye 1.5 m left, 4 m behind, 1.8 m up, looking 1 m right, 8 m ahead and 0.8 m up: past the Clear's left shoulder at the +axis lower door, the Clear right of centre; 200 % speed through the sticky's fuse.
- **`s1c`:** a fixed eye 26 m along the deck, 4 m to its left and 3 m up, looking back at the three suits.
- **`s1d_tp`:** a fixed eye 34 m north of the flag's landing and 40 m over the ground, looking south up the slope at the upper door (the door in the upper part of the frame, the landing in the lower part).

Framing fallbacks (only when a still shows the fault):
- `c1a_tp` shows the Clear under the key caps: lower its look point's `up` from 1500 to 500; `c1b_tp`: from 800 to 0.
- `c1d_tp`'s landing hidden behind the slope: eye z 155000, look point z 128000.
- `c1a_in` shows the camera outside the tunnel: eye (−177107, −158404, 122300).

Framing fallbacks applied: s1d_tp eye z 155000 and look z 128000 (door clipped at the top edge with the base geometry).

## Speed spans (`c1b_tp`, raw ms, computed; ramps at their average speed)

| raw span | recording span | speed |
|---|---|---|
| 0–1100 | 1500–2600 | 100 % |
| 1100–1233 | 2600–2800 | ramp to 200 % |
| 1233–2033 | 2800–4400 | 200 % |
| 2033–2166 | 4400–4600 | ramp to 100 % |
| 2166–2966 | 4600–5400 | 100 % |

The kill (recording 4830) falls at raw about 2396.

## F badge

The lit F badge in the `weapons` element's arm row, as a pixel rectangle `x,y,w,h` in the 1536x1080 frame, for L-08-asm's `boxes`: `1324,1038,22,20` including the anti-aliased rim (white core `1325,1039,20,18`), equal in `c1a_pov` at raw 2350 and `c1b_pov` at raw 2000.

## Stills

| capture | raw ms | shows | verdict |
|---|---|---|---|
| `c1a_pov` | 400 | the launcher in hand, the lower door ahead | holds |
| `c1a_pov` | 2350 | the F badge lit, FIRE not lit | holds |
| `c1a_pov` | 2950 | the sticky in flight, entering from the right of the view, while the launcher stays in hand | holds |
| `c1a_tp` | 2950 | the Clear with the launcher in hand and the throwing arm forward | holds |
| `c1a_in` | 1740 | a burst at the stand with the heavy on it | holds |
| `c1a_in` | 3750 | the heavy stopped nearer the camera, the stand empty (at raw 3500 the fourth burst's dome still covers it) | holds |
| `c1b_pov` | 1200 | the F badge lit | holds |
| `c1b_tp` | 1000 | the Clear right of centre with head and shoulders above the key caps and right of the vitals panel, the +axis lower door in frame | holds |
| `c1b_tp` | 2450 | the blast in the +axis lower door | holds |
| `c1c` | 2400 | three suits and three placed deployables on the deck | holds |
| `c1d_pov` | 900 | the flag leaving the view, the door opening ahead | holds |
| `c1d_tp` | 200 | the upper door in the upper part of the frame and the slope below it | open |
| `c1d_tp` | 2000 | the flag in the air between the door and the camera | open |
| `c1d_tp` | 4400 | the flag lying on the slope in the lower part of the frame | open |

In every third-person still the named suit is in frame and not hidden by the key caps.
