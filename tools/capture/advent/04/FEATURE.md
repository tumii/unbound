# Advent 04 feature: "Spot an enemy"

`feature.sh` builds `generated/advent/04/feature.mp4`: 1920x1080, 60 fps, four hard-cut clips, about 7.94 s (8.267 s measured with the full turret spotter clip, minus the 330 ms cut from it; to be re-measured by the orchestrator).
The katabatic_ta route light (agent 0, team 1, `routes/katabatic_ta.json`) skis toward team 2's flag. A team-2 medium's wrist laser spots it once, a marker turret once. Each time the team-2 heavy at its flag sees in first person the light's knowledge marker and nameplate appear and the spot callout arrive in chat.
All numbers come from the probes `generated/probe/advent04-1` to `-3`; `feature.sh` stops with `feature: <scene>: expected '<line>'` before any capture when a check below misses.
Times are digest ms, which equal the recording ms of the captures.

## Scenes

Names (`--name` and the agents' `name=`) say each team's faction, team 1 being drawn as CORE and team 2 as DEEP: `core light`, `deep heavy`, `deep medium`.

Both: `--map katabatic_ta --mode ctf --route-agent "0=routes/katabatic_ta.json" --viewer 0 --name 'core light'`, recorded with `--digest` and `--trace` to `generated/advent/04/feature_<scene>.{ubreplay,digest,trace}`.
Heavy (agent 1): `suit=heavy,team=2,x=179083,y=208751,yaw=248.2,slot=2,name=deep heavy`, action `1:aim_at:0@0`: by its flag, the light under its crosshair throughout.

| scene | `--until` | medium (agent 2) | medium actions | mark |
|---|---|---|---|---|
| laser | 48000 | `suit=medium,team=2,x=137196,y=-114576,yaw=0,name=deep medium` | `2:look:0,0@0`, `2:aim_at:0@44700`, `2:laser:1500@44700` | laser first on the light at 45030, tracked from 45100 |
| turret | 20000 | `suit=medium,team=2,x=4820,y=-392837,yaw=0,arm=marker,name=deep medium` | `2:look:0,0@0`, `2:throw@500`, `2:look:-32,0@1100`, `2:move:f:9000@1200` | turret lands at 1050, first marks the light at 14430, tracked from 14500 |

Chat at each mark, from agent 2: `Spotted fast full Light Flex Center`.

Checks, both digests:
- `hits source="core light" target="core light" count=1 damage=2`
- `final agent="core light" alive=1 armor=498`
- `final agent="deep heavy" alive=1 armor=3500`
- `final agent="deep medium" alive=1 armor=1500`

Turret trace: a line containing `deployable 1 2 marker 6820 -392837 65720 `.

## Captures

All with `--config-dir generated/advent/04/config --capture-hud spot`.
`spot.hud.cfg` is `configs/video.hud.cfg` with the score and announce elements emptied and `hud_element_4`/`spectator_element_4` = `type=chat name=chat anchor=top-left offset=52,204 size=344,240`, `hud_element_5`/`spectator_element_5` = `type=crosshair name=crosshair anchor=center offset=0,0 file=default` (the first free slots; both sets hold exactly 64).

| capture | replay | from–to | track | view | raw length | clip |
|---|---|---|---|---|---|---|
| `laser_spot` | `feature_laser` | 44300–45500 | `feature_laser_spot.track` | `--capture-view third` | 1833 ms | 100–1830 |
| `laser_pov` | `feature_laser` | 44700–47300 | `feature_laser_pov.track` | pov key | 2600 ms | 100–2600 |
| `turret_spot` | `feature_turret` | 13900–14900 | `feature_turret_spot.track` | `--capture-view third` | 1633 ms | 100–1300 (the light leaves the top of the frame at raw frame 84) |
| `turret_pov` | `feature_turret` | 14100–16700 | `feature_turret_pov.track` | pov key | 2600 ms | 100–2600 |

Raw lengths are from the track keys (`speed 50 ramp 100` at 44800 and 14200); `out_ms` is cut to the measured length if `mux.py` gives a shorter file.

Eyes:
- Laser: `pose @44300 eye 140812,-116906,28539 at 116681,-62925,11101 fov 70`, over the medium's right shoulder: 3.5 m behind its feet on the line away from the light at the mark, 2.5 m to the right of that line and 2.5 m above the feet, looking at the light at 45030 plus 0.9 m. The light's approach comes in on the left, the medium stands right of centre. The first eye sat on the light-to-medium line, and the medium's torso hid the laser landing until frame 88.
- Turret: `pose @13900 eye 10930,-394908,66536 at 985,-393863,68662 fov 75`, 2.9 m behind the turret along the light-to-turret line and 3.6 m to its right, on the downhill side, 0.8 m over the turret's centre. It looks toward the light's path past the turret, raised about 12 degrees. Computed from the eye: the turret 22 degrees below the axis; on the capture it sits lower right, the light at the mark about 20 degrees right and 6 below, and the light at recording 14900 about 28 degrees above, inside the 37.5-degree half height.
  - Ground heights, measured as the trace z of a medium spawned without z at each x,y (`scene_replay --until 200 --trace`): 64036 under the eye (2.5 m below it). Along the sight line to the light at the mark, 63574, 63257, 62915, 62641 and 62520 at 15, 30, 50, 70 and 85 % of the way, all at least 3.3 m under the line. Turret spot 65652.
  - History of this eye: the first one, 4 m behind and 4.3 m over the turret, put it 46 degrees below the axis, out of frame, and the plan's raise-or-halve rule would have made that worse (51 and 66 degrees). The second, 5 m straight behind at z 67200, was inside the uphill slope there: ground 67255 at that x,y, so the frames came out solid grey.

## POV frames

Raw frame numbers in `feature_<capture>_raw.mp4`, from the capture with the first eyes (the POV tracks are unchanged):
- `laser_pov`: chat line from raw frame 21 (recording 45050), marker and nameplate from raw frame 26 (about 45133).
- `turret_pov`: chat line from raw frame 21 (recording 14450), marker and nameplate from raw frame 25 (about 14517).

The chat line is drawn in the replay capture.

## Stills

- `laser_spot` at recording 45030: the medium's laser on the light.
- `turret_spot` at 14430: the turret beam on the light.
- `laser_pov` at 45130 and `turret_pov` at 14530: the ping (marker, nameplate, chat).

## Length

About 7.94 s: 7930 ms by the clip list (1730 + 2500 + 1200 + 2500); the cut with the full turret spotter clip measured 8.267 s with `ffprobe`. To be re-measured by the orchestrator.
