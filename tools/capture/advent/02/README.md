# Advent video 2: the "Grab a flag" and "Midair a friend" sections

Run the scripts from the repo root. Everything they write goes to `generated/advent/02/` (git-ignored) of the checkout they run in.
The two sections, `feature.mp4` and `gameplay.mp4`, are 1920x1080 at 60 fps; of the intermediate clips, `gameplay_b.mp4` is 30 fps and the others 60 fps.
Both scripts capture with the config directory `generated/advent/02/config`, which `gameplay.sh` fills through `tools/capture/advent/config.sh` (`advent_config`) with the shipped defaults, `self_view = high` and the HUD sets `killfeed.hud.cfg` (the video HUD without its score, announcement, round banner and match strip elements), `ego.hud.cfg` (the shooter's own HUD: bars, weapons, crosshair, minimap, compass and the event log, without ping, fps, chat, score or announcement) and `spot.hud.cfg`. `feature.sh` writes its own config block.

## Files

- `feature.sh`: makes `generated/advent/02/feature.mp4` (8.00 s), three route bots shown through their grab, fast-forwarded home and shown through their capture.
  It records each route with `scene_replay`, checks the grab and capture times against the edit list, captures with the route's track, muxes and cuts.
- `feature_katabatic_ta.track.ubd`, `feature_raindance_t1.track.ubd`, `feature_dangerous_crossing_t2.track.ubd`: the camera of each route capture.
  A shot that keeps the bot and the flag in frame at the grab, a raised follow shot with the carried flag beside the path for the run home, a follow shot with the home flag ahead at the capture, and the normal third-person replay camera where a follow shot would sit inside walls.
  Raindance: a fixed orbit south-west of the bot through the grab, the run-home follow shot, a fixed orbit north-east of the bot through the capture.
- `feature_edit.json`: the `clip_edit` list of the feature section, three clips per route.
  About 1 s through the grab with sound, the run home sped up to about 0.7 s, and about 1 s through the capture with sound. Raindance's capture clip ends 0.18 s after the capture, because the bot then flies into the tower and the orbit's eye follows it inside 0.2 s after the capture; dangerous crossing skips the 0.66 s before its capture clip, where the replay camera loses the bot.
- `gameplay.sh`: makes `generated/advent/02/gameplay.mp4` (8.05 s, 483 frames) from two match replays in the main checkout's `replays/`.
  It captures three midair disc kills with the four tracks, muxes and joins them: two quick kills, then the 90 m disc ride. The three first-person shots draw the `ego` HUD, the orbit clip B the `killfeed` HUD.
- `gameplay_q2.track.ubd`, `gameplay_q1.track.ubd`: the quick kills, in the order they play.
  Each is agent 1's first person from 600 ms before the fire through the disc's arrival at the target in the air and the blast, with the `ego` HUD.
  - `gameplay_q2.track.ubd`: the raindance TA replay of 20:45, agent 1's 47.0 m kill on agent 0; fire 216990, round end 217310, kill feed line 217390.
  - `gameplay_q1.track.ubd`: the drop replay of 21:11, agent 1's 48.3 m kill on agent 0; fire 330710, round end 331020, kill feed line 331090.
- `gameplay_b_lead.track.ubd`: the lead-in of clip B, agent 1's first person up to its disc shot in the replay of 21:11, with the `ego` HUD.
  Agent 1 fires at 210100; from 209900 the playback eases to half speed.
- `gameplay_b.track.ubd`: clip B, the ride on agent 1's disc from 210160, from 210600 an orbit round agent 0, 90.0 m from the shot, and from 210690 a held camera at the orbit's last eye and target.
  The orbit runs 7 m out and 1.5 m below the target: outside the 4.5 m blast, and with the target against the sky.
  It is captured at 30 fps and 30 % speed (one frame per 10 ms tick), because the disc is drawn at whole-tick positions and stays steady in front of the riding camera only then.
  The disc is drawn up to 210685, about 2 m short of the body; from 210695 the body hangs limp, the kill feed line comes at 210735 and the blast is drawn from 210795, in which the body breaks up beside the dropped flag.
  The camera is held because agent 0 leaves the recorded world at 210700 and respawns far away at 210750: an orbit without its agent falls back to the first person, and would then follow the respawned agent.
- `gameplay_edit.json`: the `clip_edit` list of the gameplay section: the quick kills (1820 and 1810 ms; each from 500 ms before the fire to 1000 ms after the round's end), the lead-in (1567 ms) and clip B in two parts, its frames 0 to 57 (1933 ms) and 63 to 89 (900 ms); hard cuts.
  Clip B's frames 58 to 62 (210745 to 210785) are left out: in the first the respawning agent 0 is drawn beside its own body, and in the others the dropped flag is not drawn.
  The lead-in's and clip B's lengths follow from the tracks' speed keys; when those change, the `in_ms` and `out_ms` values change with them.
- `README.md`: this file.
  It lists every capture line of the scripts below.

## Capture lines

Each opens a hidden window and needs a display. `RB` and `RC` are `replays/20261202-211148-ubd_drop-client-low.replay.ubd` and `replays/20261202-204524-raindance_ta-client-low.replay.ubd` of the main checkout, `C` is `generated/advent/02/config`, `O` is `generated/advent/02`, `H` is `tools/capture/advent/02`.

```sh
./play --config-dir C --replay O/katabatic_ta.replay.ubd --capture O/cap_katabatic_ta --capture-view third --capture-hud video --capture-track H/feature_katabatic_ta.track.ubd --capture-from 70000 --capture-to 95440
./play --config-dir C --replay O/raindance_t1.replay.ubd --capture O/cap_raindance_t1 --capture-view third --capture-hud video --capture-track H/feature_raindance_t1.track.ubd --capture-from 22340 --capture-to 43820
./play --config-dir C --replay O/dangerous_crossing_t2.replay.ubd --capture O/cap_dangerous_crossing_t2 --capture-view third --capture-hud video --capture-track H/feature_dangerous_crossing_t2.track.ubd --capture-from 38380 --capture-to 65690
./play --config-dir C --replay RC --capture O/cap_gameplay_q2 --capture-from 216390 --capture-to 218410 --capture-track H/gameplay_q2.track.ubd --capture-hud ego
./play --config-dir C --replay RB --capture O/cap_gameplay_q1 --capture-from 330110 --capture-to 332120 --capture-track H/gameplay_q1.track.ubd --capture-hud ego
./play --config-dir C --replay RB --capture O/cap_gameplay_b_lead --capture-from 207700 --capture-to 210160 --capture-track H/gameplay_b_lead.track.ubd --capture-hud ego
./play --config-dir C --replay RB --capture O/cap_gameplay_b --capture-fps 30 --capture-from 210165 --capture-to 211055 --capture-track H/gameplay_b.track.ubd --capture-hud killfeed
```

## Stills

Frame numbers are 0-based frames of the finished mp4s. Run from the repo root.

```sh
O=generated/advent/02
mkdir -p "$O/stills"
still() { ffmpeg -v error -y -i "$O/$1.mp4" -vf "select=eq(n\,$2)" -frames:v 1 "$O/stills/$3.png"; }
still feature 15 feature_01_katabatic_approach
still feature 40 feature_02_katabatic_grab
still feature 115 feature_03_katabatic_before_capture
still feature 135 feature_04_katabatic_capture
still feature 185 feature_05_raindance_approach
still feature 202 feature_06_raindance_grab
still feature 212 feature_07_raindance_after_grab
still feature 280 feature_08_raindance_before_capture
still feature 315 feature_09_raindance_after_capture
still feature 345 feature_10_dangerous_crossing_approach
still feature 372 feature_11_dangerous_crossing_grab
still feature 440 feature_12_dangerous_crossing_before_capture
still feature 468 feature_13_dangerous_crossing_capture
still gameplay 30 gameplay_01_q2_fire
still gameplay 36 gameplay_02_q2_disc_flight
still gameplay 49 gameplay_03_q2_round_end
still gameplay 58 gameplay_04_q2_blast
still gameplay 140 gameplay_05_q1_fire
still gameplay 146 gameplay_06_q1_disc_flight
still gameplay 159 gameplay_07_q1_round_end
still gameplay 170 gameplay_08_q1_blast
still gameplay 301 gameplay_09_clip_b_lead_fire
still gameplay 313 gameplay_10_clip_b_ride_first
still gameplay 401 gameplay_11_clip_b_orbit_first
still gameplay 419 gameplay_12_clip_b_hit
still gameplay 429 gameplay_13_clip_b_blast
still gameplay 482 gameplay_14_clip_b_last
```

In `feature.mp4` each route takes 160 frames: katabatic 0 to 159, raindance 160 to 319 (grab at about frame 202, capture at about 309), dangerous crossing 320 to 479.
In `gameplay.mp4` the quick kills are frames 0 to 109 and 110 to 218 (the shooter's first person throughout), the lead-in 219 to 312, the disc ride 313 to 400, the orbit 401 to 418, the held camera before the blast 419 to 428 and with the blast 429 to 482.
`clip_edit` trims with ffmpeg's `trim=start:end`, which keeps the source frames whose timestamps fall in [in, out), so a clip can come out a frame longer or shorter than its length: the lead-in's 1567 ms are 94.02 frames and give 94, the quick kills' 1820 and 1810 ms are 109.2 and 108.6 frames and give 110 and 109. The section has 483 frames (8.05 s) where the edit list's 8030 ms are 481.8.
A frame n of clip B's capture is frames 313 + 2n and 314 + 2n up to n = 57, and 303 + 2n and 304 + 2n from n = 63.
