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
| 1600 | the light reloads (to 2250); the medium releases the buckler and fires the impaler M at 1600, 1750, 1900, 2050 |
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
| `wide` | 0–600 | `feature_wide.track` | `no` | (168957, −281091, 70000) → (168957, −311091, 60500), fov 70; half speed from 400 (ramp 100) |
| `buckler` | 590–1700 | `feature_buckler.track` | `no` | (158957, −307091, 62100) → (152957, −311091, 60600), fov 60; 40 % speed |
| `pov` | 1450–2100 | `feature_pov.track` | `ego` | the medium's first person; half speed |
| `kill` | 1700–4300 | `feature_kill.track` | `killfeed` | (178957, −297591, 62600) → (174000, −311750, 60200), fov 100; quarter speed 1800–2150 (ramps 100) |

The track `fov` is horizontal.

Changes from the first cut, each for what its stills showed:
- `wide` now ends at 600 (was 1100) and `buckler` starts at 590 (was 900).
  - Why: from the wide eye both suits are under 90 px tall, and the buckler's raise at 600 is only a faint half-dome.
  - The raise is now shown close, in `buckler`. Its first frame after `in_ms` is recording 630, and the dome grows on screen.
  - Two tighter wide eyes were tried and rejected. (168957, −285091, 68500) at fov 70: the 32 m between the agents put both at the frame edges, no larger than before. (168957, −291091, 66000) at fov 60: both agents fell outside the frame.
- `kill` moved from (190957, −309091, 62100) → (184957, −311091, 60500), fov 60.
  - Why: the old eye saw the light from behind, so the reload (1600–2250) showed only as a slab at its hip. The medium also stood in the top-right corner, under the kill feed.
  - The new eye stands on the +x roof, 6 m in front of the light (toward the medium) and 13.5 m to its +y side. It sees the light's front three-quarter with the pistol in hand on the left, and the medium at mid height on the right, clear of the kill feed.
  - A fov-70 eye over the courtyard, (174957, −295091, 62600), was tried first. It lost both agents behind the side-house edges.

No framing fallback from the plan's list was used.

## Lengths

Measured raw lengths (ffprobe), floored to 10 ms as `out_ms`; each clip starts at `in_ms` 100 (ISSUE 26-12-06-01):

| capture | raw | clip |
|---|---|---|
| wide | 750 | 650 |
| buckler | 2783 → 2780 | 2680 |
| pov | 1316 → 1310 | 1210 |
| kill | 3550 | 3450 |
| `feature.mp4` | | 7990 (ffprobe 8000) |

With the 8400 ms opening, the 6933 ms scripted gameplay section and 5500 ms of shenanigans, `final/05.mp4` comes to about 28.8 s.

## Stills

Clip offsets in `feature.mp4`: wide 0, buckler 650, pov 3330, kill 4540.

Rule frame = round(clip ms × 60 / 1000). Clip ms follows the speed rule (a ramp from a to b over d ms of recording takes d / ((a + b) / 2) ms), minus `in_ms`.

On slowed captures the rule can be off by a frame or more (ISSUE 26-12-08-03), so the two event stills were measured:
- Break: frames 166–169 still show the dome; frame 170 is the first without it.
- Kill: frame 316 has no kill feed; frame 317 is the first with "core medium — Impaler M → deep light".

| still | recording ms | rule frame | frame used |
|---|---|---|---|
| wide, the light firing | 580 | 36 | 36 |
| buckler, dome going up | 700 | 50 | 49 |
| buckler, a block | 1440 | 161 | 161 |
| buckler, the break | 1510 | 171 | 170 (measured) |
| pov, first bolt leaves | 1600 | 212 | 212 |
| kill, the light reloading | about 1910 | 285 | 285 |
| kill, death | 2040 | 316 | 317 (measured) |

```sh
cd generated/advent/05
mkdir -p stills
for f in 36 49 161 170 212 285 317; do
    ffmpeg -v error -y -i feature.mp4 -vf "select=eq(n\,$f)" -vframes 1 stills/feature_$f.png
done
```
