# Advent 05 feature: "Protect yourself"

`feature.sh` builds `generated/advent/05/feature.mp4` (1920×1080, 60 fps) from a `scene_replay` scene on the `arx_novena_ta` team-1 flag stand. Run it from the repo root of a checkout with a display.

## Scene

- Map `arx_novena_ta`, mode `tdm`, `--until 5500`. Team-1 stand S = (168957, −311091, 49000); the flag sits in a courtyard between two side houses whose roofs (half extents 12800 × 14050, top z 59600) are centred at rel x ±20443.
- Agent 0, "deep light" (team 2): light suit at (184957, −311091) on the +x roof; sword, pistol, disc launcher S; slot 1 (pistol); armour 10.
- Agent 1, "core medium" (team 1): medium suit at (152957, −311091) on the −x roof, 32.0 m away; buckler and impaler M; slot 1 (impaler M); armour 8, energy 0.
- Keys: `0:aim_at:1@0`, `0:fire_hold:1100@200`, `0:reload@1300`, `0:fire_hold:1100@2000`, `0:reload@3100`, `1:aim_at:0@0`, `1:melee_hold:1750@1350` (raises the buckler with the impaler M in hand), `1:fire_hold:500@3100`.
- Seen from the courtyard's +y end, the light stands on the left and the medium on the right.

Why the first magazine starts at 200: a medium's energy regenerates at about 0.70 per ms whatever its starting value, a raised buckler does not regenerate, and each blocked 33-damage pistol round costs about 67 energy. The round on which the buckler breaks therefore depends only on when it is raised. Raised at 1700 it outlasts a whole magazine; raised at 1350 it breaks on round 14 of the second magazine. Starting the first magazine at 200 lets it land in full and end before the raise at 1350.

Timeline (digest ms = recording ms):

| time | event |
|---|---|
| 200, 270, …, 1250 | the light's first magazine, 16 rounds; each lands 30 ms later |
| 230 … 1280 | all 16 hit the medium: shield 500 → 0, armour 120 → 94 (6 % of 1500) |
| 1300 | the light reloads (to 1950) |
| 1350 | the medium raises the buckler; energy 952 |
| 2000 … 3050 | the second magazine; blocks from 2030, 70 ms apart |
| 2940 | round 14: 31 blocked, the buckler breaks |
| 3010, 3080 | rounds 15 and 16 hit the medium's armour |
| 3100 | the light reloads (to 3750); the medium fires the impaler M at 3100, 3250, 3400, 3550 |
| 3390 | first bolt hits the light: 402 |
| 3540 | second bolt: 148, the light dies |

Checks before any capture (a failure prints `feature: scene: expected '<line>'` and exits non-zero): the digest has lines starting with

```
kill t_ms=3540 killer="core medium" victim="deep light" weapon=impaler_m
hits source="deep light" target="core medium" count=18 damage=588
hits source="core medium" target="deep light" count=2 damage=550
final agent="deep light" alive=0 armor=0
final agent="core medium" alive=1 armor=32
```

and the trace has the line `event buckler_block 0 1 31 pistol 152957 -311091 60600 1`.

## Captures

The side eye (168957, −281091, 70000) → (168957, −311091, 60500), fov 70, stands 30 m out from the courtyard's +y end. It is the closest eye that holds both agents, 32 m apart: a tighter eye at fov 70, (168957, −285091, 68500), kept both only at the frame edges, no larger, and one at fov 60, (168957, −291091, 66000), lost them. Agents under 90 px tall are accepted for this view.

| capture | from–to | track | HUD | shows |
|---|---|---|---|---|
| `side` | 0–300 | `feature_side.track.ubd` | `no` | side eye, quarter speed: both facing off; the first round leaves at 200 |
| `light` | 250–1350 | `feature_light.track.ubd` | `ego` | the light's first person: the magazine lands on the medium, the reload at 1300 |
| `medium` | 1200–2300 | `feature_medium.track.ubd` | `ego` | the medium's first person: shield empty, armour 6 %, the buckler raised at 1350, the first blocks |
| `behind` | 2250–2550 | `feature_behind.track.ubd` | `no` | follow agent 1, eye (1200, −3000, 1500) at (0, 10000, 500), fov 70, half speed: rounds on the dome, the light beyond |
| `fire` | 2550–3150 | `feature_fire.track.ubd` | `ego` | the medium's first person at half speed: the raised buckler held from 2600 (after `in_ms`), energy empties, the break at 2940, the first bolt at 3100 |
| `kill` | 3050–5300 | `feature_kill.track.ubd` | `killfeed` | the side eye; quarter speed 3250–3600 (ramps 100): both bolts, the death at 3540, the kill feed |

`behind` ends where `fire` begins, so no scene time repeats; `fire` shows the raised buckler for about 340 ms of scene time (about 0.7 s on screen) before it breaks.

The track `fov` is horizontal; `follow` offsets are (right, forward, up) mm in the agent's frame.

No framing fallback was used: the `behind` still shows the dome and the light beyond it, so the eye was neither mirrored nor widened.

## Lengths

Measured raw lengths (ffprobe), floored to 10 ms as `out_ms`; each clip starts at `in_ms` 100 (ISSUE 26-12-06-01):

| capture | raw | clip |
|---|---|---|
| side | 1216 → 1210 | 1110 |
| light | 1116 → 1110 | 1010 |
| medium | 1116 → 1110 | 1010 |
| behind | 616 → 610 | 510 |
| fire | 1216 → 1210 | 1110 |
| kill | 3200 | 3100 |
| `feature.mp4` | | 7850 (ffprobe 7883) |

The total is above 7820 ms, so the `kill` capture was not extended.

## Stills

Clip offsets in `feature.mp4`: side 0, light 1110, medium 2120, behind 3130, fire 3640, kill 4750.

Rule frame = round(clip ms × 60 / 1000). Clip ms follows the speed rule (a ramp from a to b over d ms of recording takes d / ((a + b) / 2) ms), minus `in_ms`.
On slowed captures the rule can be off by a frame or more (ISSUE 26-12-08-03), so the two event stills were measured:
- Break: frame 259 still shows the dome; frame 260 is the first without it.
- Kill: frame 348 has no kill feed; frame 349 is the first with "core medium — Impaler M → deep light".

| still | recording ms | rule frame | frame used |
|---|---|---|---|
| side, both facing off | 150 | 30 | 30 |
| light, rounds landing | 900 | 100 | 100 |
| medium, buckler going up, HUD low | 1450 | 136 | 136 |
| behind, a block on the dome | 2450 | 206 | 206 |
| fire, the buckler held | 2700 | 230 | 230 |
| fire, the break | 2940 | 259 | 260 (measured) |
| fire, the first bolt leaves | 3100 | 278 | 278 |
| kill, the light dies | 3540 | 346 | 349 (measured) |

```sh
cd generated/advent/05
mkdir -p stills
for f in 30 100 136 206 230 260 278 349; do
    ffmpeg -v error -y -i feature.mp4 -vf "select=eq(n\,$f)" -vframes 1 stills/feature_$f.png
done
```
