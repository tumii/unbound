# Advent 04 feature: "Spot an enemy"

`feature.sh` builds `generated/advent/04/feature.mp4`: 1920x1080, 60 fps, four hard-cut clips, 8.26 s by the clip list (not yet measured with `ffprobe`).
The katabatic_ta route light (`bot_light`, agent 0, team 1, `routes/katabatic_ta.json`) skis toward team 2's flag. A team-2 medium's wrist laser spots it once, a marker turret once. Each time the team-2 heavy at its flag sees in first person the light's knowledge marker and nameplate appear and the spot callout arrive in chat.
All numbers come from the probes `generated/probe/advent04-1` to `-3`; `feature.sh` stops with `feature: <scene>: expected '<line>'` before any capture when a check below misses.
Times are digest ms, which equal the recording ms of the captures.

## Scenes

Both: `--map katabatic_ta --mode ctf --route-agent "0=routes/katabatic_ta.json" --viewer 0`, recorded with `--digest` and `--trace` to `generated/advent/04/feature_<scene>.{ubreplay,digest,trace}`.
Heavy (agent 1): `suit=heavy,team=2,x=179083,y=208751,yaw=248.2,slot=2`, action `1:aim_at:0@0`: by its flag, the light under its crosshair throughout.

| scene | `--until` | medium (agent 2) | medium actions | mark |
|---|---|---|---|---|
| laser | 48000 | `suit=medium,team=2,x=137196,y=-114576,yaw=0` | `2:look:0,0@0`, `2:aim_at:0@44700`, `2:laser:1500@44700` | laser first on the light at 45030, tracked from 45100 |
| turret | 20000 | `suit=medium,team=2,x=4820,y=-392837,yaw=0,arm=marker` | `2:look:0,0@0`, `2:throw@500`, `2:look:-32,0@1100`, `2:move:f:9000@1200` | turret lands at 1050, first marks the light at 14430, tracked from 14500 |

Chat at each mark, from agent 2: `Spotted fast full Light Flex Center`.

Checks, both digests:
- `hits source="bot_light" target="bot_light" count=1 damage=2`
- `final agent="bot_light" alive=1 armor=498`
- `final agent="bot_heavy" alive=1 armor=3500`
- `final agent="bot_medium" alive=1 armor=1500`

Turret trace: a line containing `deployable 1 2 marker 6820 -392837 65720 `.

## Captures

All with `--config-dir generated/advent/04/config --capture-hud spot`.
`spot.hud.cfg` is `configs/video.hud.cfg` with the score and announce elements emptied and `hud_element_4`/`spectator_element_4` = `type=chat name=chat anchor=top-left offset=52,204 size=344,240`, `hud_element_5`/`spectator_element_5` = `type=crosshair name=crosshair anchor=center offset=0,0 file=default` (the first free slots; both sets hold exactly 64).

| capture | replay | from–to | track | view | raw length | clip |
|---|---|---|---|---|---|---|
| `laser_spot` | `feature_laser` | 44300–45500 | `feature_laser_spot.track` | `--capture-view third` | 1833 ms | 100–1830 |
| `laser_pov` | `feature_laser` | 44700–47300 | `feature_laser_pov.track` | pov key | 2600 ms | 100–2600 |
| `turret_spot` | `feature_turret` | 13900–14900 | `feature_turret_spot.track` | `--capture-view third` | 1633 ms | 100–1630 |
| `turret_pov` | `feature_turret` | 14100–16700 | `feature_turret_pov.track` | pov key | 2600 ms | 100–2600 |

Raw lengths are from the track keys (`speed 50 ramp 100` at 44800 and 14200); `out_ms` is cut to the measured length if `mux.py` gives a shorter file.

Eyes:
- Laser: `pose @44300 eye 138488,-117828,28539 at 116681,-62925,11101 fov 70`, 3.5 m behind and 2.5 m above the medium's feet on the line away from the light at the mark, looking at the light at 45030 plus 0.9 m.
- Turret: `pose @13900 eye 10468,-391201,70000 at -9135,-399993,69719 fov 70`, 4 m behind the turret at z 70000, looking at the light at 14430 plus 0.9 m.
- Neither eye has been rendered yet.

## POV frames

Not yet measured (no capture has run):
- `laser_pov`: frame of the first marker and nameplate, frame of the first chat line.
- `turret_pov`: frame of the first marker and nameplate, frame of the first chat line.

## Stills

- `laser_spot` at recording 45030: the medium's laser on the light.
- `turret_spot` at 14430: the turret beam on the light.
- `laser_pov` at 45130 and `turret_pov` at 14530: the ping (marker, nameplate, chat).

## Length

8260 ms by the clip list: 1730 + 2500 + 1530 + 2500.
