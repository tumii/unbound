# Advent video 2: the "Grab a flag" and "Midair a friend" sections

Run the scripts from the repo root. Everything they write goes to `generated/advent/02/` (git-ignored) of the checkout they run in.
The two sections, `feature.mp4` and `gameplay.mp4`, are 1920x1080 at 60 fps; of the intermediate clips, `gameplay_b.mp4` is 30 fps and the others 60 fps.
Both scripts capture with the config directory `generated/advent/02/config`, which they fill with the shipped defaults and `self_view = high`; `gameplay.sh` also writes the HUD set `killfeed.hud.cfg` there, the video HUD without its score and announcement elements.

## Files

- `feature.sh`: makes `generated/advent/02/feature.mp4` (8.00 s), three route bots shown through their grab, fast-forwarded home and shown through their capture.
  It records each route with `scene_replay`, checks the grab and capture times against the edit list, captures with the route's track, muxes and cuts.
- `feature_katabatic_ta.track`, `feature_raindance_t1.track`, `feature_dangerous_crossing_t2.track`: the camera of each route capture.
  A shot that keeps the bot and the flag in frame at the grab, a raised follow shot with the carried flag beside the path for the run home, a follow shot with the home flag ahead at the capture, and the normal third-person replay camera where a follow shot would sit inside walls.
- `feature_edit.json`: the `clip_edit` list of the feature section, three clips per route.
  About 1 s through the grab with sound, the run home sped up to about 0.75 s, and about 1 s through the capture with sound. Raindance's capture clip is 0.38 s of video and a 0.52 s held still of capture frame 1197 (two frames after the capture), because the bot then runs into the base and out of every shot; dangerous crossing skips the 0.66 s before its capture clip, where the replay camera loses the bot.
- `gameplay.sh`: makes `generated/advent/02/gameplay.mp4` (7.00 s) from two drop match replays in the main checkout's `replays/`.
  It captures the two midair kills with the three tracks, muxes and joins them.
- `gameplay_a.track`: the camera track of clip A, agent 1's first person in the replay of 21:46.
  Agent 1 fires its impaler at 102870; the round ends at 104000 and the kill feed names the 115 m midair kill on agent 0 at 104080.
- `gameplay_b_lead.track`: the lead-in of clip B, agent 1's first person up to its disc shot in the replay of 21:11.
  Agent 1 fires at 210100; from 209900 the playback eases to half speed.
- `gameplay_b.track`: clip B, the ride on agent 1's disc from 210160, from 210600 an orbit round agent 0, 90.0 m from the shot, and from 210690 a held camera at the orbit's last eye and target.
  It is captured at 30 fps and 30 % speed (one frame per 10 ms tick), because the disc is drawn at whole-tick positions and stays steady in front of the riding camera only then.
  The disc is drawn up to 210685, about 2 m short of the body; from 210695 the body hangs limp, the kill feed line comes at 210735 and the blast is drawn from 210795, in which the body breaks up beside the dropped flag.
  The camera is held because agent 0 leaves the recorded world at 210700 and respawns far away at 210750: an orbit without its agent falls back to the first person, and would then follow the respawned agent.
- `gameplay_edit.json`: the `clip_edit` list of the gameplay section: clip A (2600 ms), the lead-in (1567 ms) and clip B in two parts, its frames 0 to 57 (1933 ms) and 63 to 89 (900 ms); hard cuts.
  Clip B's frames 58 to 62 (210745 to 210785) are left out: in the first the respawning agent 0 is drawn beside its own body, and in the others the dropped flag is not drawn.
  The lead-in's and clip B's lengths follow from the tracks' speed keys; when those change, the `in_ms` and `out_ms` values change with them.
- `README.md`: this file.
  It lists every capture line of the scripts below.

## Capture lines

Each opens a hidden window and needs a display. `RA` and `RB` are `replays/20261202-214646-ubd_drop-client-low.ubreplay` and `replays/20261202-211148-ubd_drop-client-low.ubreplay` of the main checkout, `C` is `generated/advent/02/config`, `O` is `generated/advent/02`, `H` is `tools/capture/advent/02`.

```sh
./play --config-dir C --replay O/katabatic_ta.ubreplay --capture O/cap_katabatic_ta --capture-view third --capture-hud video --capture-track H/feature_katabatic_ta.track --capture-from 70000 --capture-to 95440
./play --config-dir C --replay O/raindance_t1.ubreplay --capture O/cap_raindance_t1 --capture-view third --capture-hud video --capture-track H/feature_raindance_t1.track --capture-from 23570 --capture-to 44090
./play --config-dir C --replay O/dangerous_crossing_t2.ubreplay --capture O/cap_dangerous_crossing_t2 --capture-view third --capture-hud video --capture-track H/feature_dangerous_crossing_t2.track --capture-from 38380 --capture-to 65690
./play --config-dir C --replay RA --capture O/cap_gameplay_a --capture-from 102070 --capture-to 104900 --capture-track H/gameplay_a.track --capture-hud killfeed
./play --config-dir C --replay RB --capture O/cap_gameplay_b_lead --capture-from 207700 --capture-to 210160 --capture-track H/gameplay_b_lead.track --capture-hud killfeed
./play --config-dir C --replay RB --capture O/cap_gameplay_b --capture-fps 30 --capture-from 210165 --capture-to 211055 --capture-track H/gameplay_b.track --capture-hud killfeed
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
still feature 300 feature_09_raindance_capture_still
still feature 345 feature_10_dangerous_crossing_approach
still feature 372 feature_11_dangerous_crossing_grab
still feature 440 feature_12_dangerous_crossing_before_capture
still feature 468 feature_13_dangerous_crossing_capture
still gameplay 40 gameplay_1_clip_a_before_fire
still gameplay 116 gameplay_2_clip_a_round_end
still gameplay 125 gameplay_3_clip_a_kill_feed
still gameplay 238 gameplay_4_clip_b_lead_fire
still gameplay 250 gameplay_5_clip_b_ride_first
still gameplay 338 gameplay_6_clip_b_orbit_first
still gameplay 356 gameplay_7_clip_b_hit
still gameplay 366 gameplay_8_clip_b_blast
still gameplay 419 gameplay_9_clip_b_last
```

In `feature.mp4` each route takes 160 frames: katabatic 0 to 159, raindance 160 to 319 (its held still from 289), dangerous crossing 320 to 479.
In `gameplay.mp4` clip A is frames 0 to 155, the lead-in 156 to 249, the disc ride 250 to 337, the orbit 338 to 355, the held camera before the blast 356 to 365 and with the blast 366 to 419.
A frame n of clip B's capture is frames 250 + 2n and 251 + 2n up to n = 57, and 240 + 2n and 241 + 2n from n = 63.
