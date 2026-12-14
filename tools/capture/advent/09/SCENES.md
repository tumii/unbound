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
- **`s1d`, `s1e`:** the HoF (team 2 heavy) is the ego, spawned at local (0, 8) (122247, 221192, 110772), pitch −15, with `mine:explosive` (`s1d`), or at local (0, 10) (120515, 222192, 110772), pitch −30, with `ground_mine:explosive` (`s1e`); yaw 150. It taps the arm key at 300, looks level at 900 and backs off 2 s from 1000. The Clear (team 1 medium) starts on the hill at local (0, 36), (97998, 235192), yaw −30, and at 3500 jumps, jets 900 ms, thrusts up 450 ms and moves forward 3 s. Scene ends 7500.
  - `s1d`: the mine settles at 1790 hovering at (119359, 223051, 111971), 1.2 m over the floor just inside the doorway, and arms at 4780; the HoF stands at (136853, 212685); the mine bursts at 5390, 1.07 m from the Clear: 300 damage, Clear alive, HoF untouched (from the probe, not checked).
  - `s1e`: the mine lands at 860 flat on the corridor floor at (118783, 223192, 110822) and arms at 3850; the HoF stands at (135121, 213685); the mine bursts at 5400, 1.1 m from the Clear (300 damage, Clear alive, HoF untouched). At 6440 the Clear grabs the DEEP flag, after the capture's end.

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
| `s1d` | `agent 0 2 136853 212685 110772 0 0 0 3500 500 4000 4 mortar 4 grenade 0 0 0 0 0 0 0` (the HoF at its retreat point, unhurt) |
| `s1e` | `deployable 1 0 mine 118783 223192 110822 1 1` (armed) |
| `s1e` | `event explosion 0 9223372041149743104 mine 118783 223192 110822` |
| `s1e` | `event damage 0 1 300 explosion` |
| `s1e` | `agent 0 2 135121 213685 110772 0 0 0 3500 500 4000 4 mortar 4 grenade 0 0 0 0 0 0 0` |

## Captures

All 1536x1080, config dir `generated/advent/09/config`, HUD `keys`.

| name | scene | track | recording ms | raw length |
|---|---|---|---|---|
| `c1a` | `s1a` | `s1_tp` | 0–2300 | not yet measured |
| `c1b` | `s1b` | `s1_tp` | 0–2900 | not yet measured |
| `c1c` | `s1c` | `s1_tp` | 0–4300 | not yet measured |
| `c1d` | `s1d` | `pov` | 0–6100 | not yet measured |
| `c1e` | `s1e` | `pov` | 0–6100 | not yet measured |

`s1_tp` follows the Clear from behind its right shoulder (eye 1500,−7000,4000, look point 0,20000,8000, fov 70), looking 8.5° up at the doorway; the same track serves 1a–1c so the clips differ only in the chassis.

## Stills

To be extracted with `ffmpeg -ss` (raw ms = recording ms) once the captures exist: `c1a` 400 and 1580, `c1b` 1580, `c1c` 2500 and 3570, `c1d` 1000 and 5380, `c1e` 900 and 5390.
