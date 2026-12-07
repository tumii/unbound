# Advent 05 feature: "Protect yourself"

`feature.sh` builds `generated/advent/05/feature.mp4` (1920×1080, 60 fps) from a `scene_replay` scene on the `arx_novena_ta` team-1 flag stand. Run it from the repo root of a checkout with a display.

## Scene

- Map `arx_novena_ta`, mode `tdm`, `--until 4500`. Team-1 stand S = (168957, −311091, 49000); the flag sits in a courtyard between two side houses whose roofs (half extents 12800 × 14050, top z 59600) are centred at rel x ±20443.
- Agent 0, "deep light" (team 2): light suit at (184957, −311091) on the +x roof; sword, pistol, disc launcher S; slot 1 (pistol); armour 10.
- Agent 1, "core medium" (team 1): medium suit at (152957, −311091) on the −x roof, 32.0 m away; buckler and impaler M; slot 1 (impaler M); armour 4, energy 14.
- Keys: `0:aim_at:1@0`, `0:fire_hold:1100@500`, `0:reload@1600`, `1:aim_at:0@0`, `1:melee_hold:1000@600` (raises the buckler with the impaler M in hand), `1:fire_hold:500@1600`.
- Seen from the courtyard's +y end, the light stands on the left and the medium on the right.

Timeline (digest ms = recording ms):

| time | event |
|---|---|
| 500, 570, …, 1550 | the light's 16 pistol rounds, 70 ms apart; each lands 30 ms after it is fired |
| 530–740 | rounds 1–4 hit the medium for 33 each (shield 500 → 368) |
| 600 | the medium raises the buckler |
| 810–1440 | rounds 5–14 blocked |
| 1510 | round 15: 14 blocked, 19 through; the buckler's energy gives out and it breaks |
| 1580 | round 16 hits in full |
| 1600 | the light reloads (to 2250); the medium drops the buckler and fires the impaler M at 1600, 1750, 1900, 2050 |
| 1890 | first bolt hits the light: 402 |
| 2040 | second bolt: 148, the light dies |

Checks before any capture (a failure prints `feature: scene: expected '<line>'` and exits non-zero): the digest has lines starting with

```
kill t_ms=2040 killer="core medium" victim="deep light" weapon=impaler_m
hits source="deep light" target="core medium" count=6 damage=184
hits source="core medium" target="deep light" count=2 damage=550
final agent="deep light" alive=0 armor=0
final agent="core medium" alive=1 armor=60
```

and the trace has the line `event buckler_block 0 1 14 pistol 152957 -311091 60600 1`.

## Captures

| capture | from–to | track | HUD | eye → target |
|---|---|---|---|---|
| `wide` | 0–1100 | `feature_wide.track` | `no` | (168957, −281091, 70000) → (168957, −311091, 60500), fov 70; half speed from 400 (ramp 100) |
| `buckler` | 900–1700 | `feature_buckler.track` | `no` | (158957, −307091, 62100) → (152957, −311091, 60600), fov 60; 40 % speed |
| `pov` | 1450–2100 | `feature_pov.track` | `ego` | the medium's first person; half speed |
| `kill` | 1700–4300 | `feature_kill.track` | `killfeed` | (190957, −309091, 62100) → (184957, −311091, 60500), fov 60; quarter speed 1800–2150 (ramps 100) |

No framing fallback was needed: every still shows both eyes outside structures, the agents in frame and the buckler dome visible.

## Lengths

Measured raw lengths (ffprobe), floored to 10 ms as `out_ms`; each clip starts at `in_ms` 100 (ISSUE 26-12-06-01):

| capture | raw | clip |
|---|---|---|
| wide | 1750 | 1650 |
| buckler | 2016 → 2010 | 1910 |
| pov | 1316 → 1310 | 1210 |
| kill | 3550 | 3450 |
| `feature.mp4` | | 8220 (ffprobe 8233) |

With the 8400 ms opening, the 6933 ms scripted gameplay section and 5500 ms of shenanigans, `final/05.mp4` comes to about 29.1 s.

## Stills

Clip offsets in `feature.mp4`: wide 0, buckler 1650, pov 3560, kill 4770. Frame = round(clip ms × 60 / 1000), where clip ms follows the speed rule (a ramp from a to b over d ms of recording takes d / ((a + b) / 2) ms) minus `in_ms`. The rule runs early on slowed captures (ISSUE 26-12-08-03); the kill frame is the measured one.

| still | recording ms | rule frame | frame used |
|---|---|---|---|
| wide, buckler up | 600 | 38 | 38 |
| buckler, a block | 1440 | 174 | 174 |
| buckler, the break | 1510 | 185 | 185 |
| pov, first bolt leaves | 1600 | 226 | 226 |
| kill, death | 2040 | 329 | 336 (kill feed shown, light collapsing) |

```sh
cd generated/advent/05
mkdir -p stills
for f in 38 174 185 226 336; do
    ffmpeg -v error -y -i feature.mp4 -vf "select=eq(n\,$f)" -vframes 1 stills/feature_$f.png
done
```
