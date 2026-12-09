# Advent 05 gameplay: protect a friend

The middle section of video 5, `gameplay_scripted.mp4`, built by `gameplay.sh`: the feature's arx novena duel, plus a friendly heavy whose protector shoots down every bolt the medium fires at the light, which then kills the medium with its disc launcher S.
`gameplay_real.mp4` in the main checkout is the alternative (see "Real scene").

## Scripted scene

`scene_replay` on `arx_novena_ta`, mode tdm, 6000 ms; team 1 is drawn CORE, team 2 DEEP:
- agent 0, "deep light" (team 2, viewer): light suit at (184957, −311091) on its roof, sword, pistol and disc launcher S, pistol in hand, armour 10. It aims at the medium, empties a magazine (fire held 1100 ms from 200), reloads at 1300, empties the second from 2000, then switches to the disc launcher S at 3100 instead of reloading and taps fire every 200 ms from 3300 to 4300 (the disc launcher S fires on separate taps; a held fire after the switch never fires).
- agent 1, "core medium" (team 1): medium suit at (152957, −311091), buckler and impaler M, armour 8, no energy. It aims at the light, raises the buckler at 1350 for 1750 ms and fires the impaler for 500 ms from 3100.
- agent 2, "deep heavy" (team 2): heavy suit at (196957, −309091), facing −x, sword, pistol and disc launcher M (in hand), the protector in the arm slot. It walks forward 1200 ms, throws the protector at 1300 and backs away 2000 ms from 1700.

Keys: `--do '0:aim_at:1@0,0:fire_hold:1100@200,0:reload@1300,0:fire_hold:1100@2000,0:switch:2@3100,0:fire@3300,…,0:fire@4300,1:aim_at:0@0,1:melee_hold:1750@1350,1:fire_hold:500@3100,2:move:f:1200@0,2:throw@1300,2:move:b:2000@1700'`.

Timeline (scene ms = recording ms):

| time | event |
|---|---|
| 0–1300 | the heavy walks −x along y −309091, 2 m to the +y side of the line of fire, from outside the side view's frame to x 187127 |
| 200 … 1280 | the light's first magazine lands on the medium |
| 1300 | the heavy throws; the protector stands at (185405, −309091, 60100) from 1850 |
| 1350 | the medium raises the buckler |
| 1700–3700 | the heavy backs away along +x and steps off the roof's back edge |
| 2000 … 3080 | the second magazine; the buckler breaks at 2940 |
| 3100 | the light switches to the disc launcher S; the medium fires bolts at 3100, 3250, 3400, 3550 |
| 3300 | the first disc; it bursts mid-courtyard at 3400 |
| 3320, 3400, 3620, 3830 | the turret shoots down the four bolts |
| 4100 | the second disc |
| 4320 | it bursts at the medium: the medium dies |

The protector stands on the light's roof because a thrown protector lands about 2 m ahead of the thrower at the thrower's height, and the courtyard floor is about 11 m below the line of fire, outside the turret's 10 m track radius.

`gameplay.sh` stops before any capture unless the digest has the kill at 4320 by "deep light" with disc_launcher_s, 20 hits for 620 damage on the medium, the final lines (light alive armour 50, medium dead, heavy alive armour 3500) and no `hits source="core medium"` line, and the trace has `deployable 1 2 protector 185405 -309091 60100 1500 0` and the line `event buckler_block 0 1 31 pistol 152957 -311091 60600 1`.

## Captures

| Capture | From–to | HUD | Track | Raw | `out_ms` | Clip |
|---|---|---|---|---|---|---|
| `scripted_side` | 0–2200 | `killfeed` | `gameplay_scripted_side.track.ubd`: the courtyard from its +y end, eye (168957, −281091, 70000) at (168957, −311091, 60500), fov 70 | 2217 ms | 2210 | 2110 ms |
| `scripted_turret` | 3150–3900 | `killfeed` | `gameplay_scripted_turret.track.ubd`: eye (189405, −304091, 62100) on the roof, 4 m behind and 5 m beside the protector, at (178000, −310500, 60600), fov 70, 40 % speed | 1883 ms | 1880 | 1780 ms |
| `scripted_light` | 3950–4250 | `ego` | `gameplay_scripted_light.track.ubd`: the light's first person from 3950, 50 % speed | 617 ms | 610 | 510 ms |
| `scripted_blast` | 4150–5800 | `killfeed` | `gameplay_scripted_blast.track.ubd`: the side eye, 25 % from 4250 (ramp 100), full speed from 4500 (ramp 100) | 2300 ms | 2300 | 2200 ms |

`gameplay_scripted.mp4` is the four clips with hard cuts, 6617 ms by ffprobe.
Raw lengths are measured with ffprobe on the muxed `*_raw.mp4`; every edit list keeps from `in_ms` 100 (the first capture frame misses the match strip) to the raw length floored to 10 ms.
By the speed rule the raw lengths would be 2200, 1875, 600 and 2220 ms; the blast capture runs 80 ms longer.

No framing fallback was used: in the turret shot the light, the medium, the protector and the tracers are all in frame, and the heavy stands beside the light in the side shot (frame 72); it walks in from the left edge, from behind the light.
The light shot starts at 3950 so that the last impaler bolt's trail, which runs from the medium into the light's hand, has faded before its first frame (clip frame 234).

## Stills

Frames of `gameplay_scripted.mp4`, measured from the render (ISSUE 26-12-08-03: the speed rule underestimates slowed captures):

| Still | Recording ms | Frame |
|---|---|---|
| side, the heavy beside the light | 1300 | 72 |
| side, the protector standing | 1900 | 108 |
| turret, the first interception | 3320 | 146 |
| turret, the last interception | 3830 | 223 |
| light, the second disc leaving | 4100 | 245 |
| blast, the burst on the medium, debris flying | about 4330 | 285 |
| blast, the kill feed | 5000 | 343 |

```sh
still() { O=generated/advent/05; mkdir -p "$O/stills"; ffmpeg -v error -y -i "$O/gameplay_scripted.mp4" -vf "select=eq(n\,$1)" -frames:v 1 "$O/stills/gameplay_scripted_$2.png"; }
still 72 side_heavy
still 108 side_protector
still 146 turret_first
still 223 turret_last
still 245 light_disc2
still 285 blast_burst
still 343 blast_killfeed
```

## Real scene

`gameplay_real.mp4` in the main checkout's `generated/advent/05/` is the alternative, rendered from a snapshot-84 replay of the 12-02 drop playtest. `main` cannot open that replay and so cannot rebuild it; the branch `feature/advent-videos` holds the scripts that do.

## Rebuilding

Run from the checkout that should hold the output; it needs a display:

```sh
tools/capture/advent/05/gameplay.sh
```

## Picking one

In `tools/capture/advent/series.json`, video `05` uses `"sections": {"gameplay": "gameplay_scripted.mp4"}`. Set it to `"gameplay_real.mp4"` for the playtest render, then run from the main checkout:

```sh
python3 tools/capture/advent/assemble.py 05
```

It needs `feature.mp4` and `shenanigans.mp4` in `generated/advent/05/` of the main checkout.
