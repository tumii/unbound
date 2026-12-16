# Advent 15 leftovers after the refine review

Area: presentation (advent capture)
Where: `tools/capture/advent/15/shenanigans.track.ubd`, `tools/capture/advent/15/s6.track.ubd` (`pose @2402070`), `tools/capture/advent/15/gameplay_edit.json`

- Shenanigans: at 80 m up with fov 75 and no HUD the two suits are 15-25 px sparks at 1080p, and a flat black wedge of the world edge shows top right (0-4.4 s, 8.8-10 s). Untested option: keep the `look_at` keys and set `fov 45`; or the round-4 track in `probes/advent15-refine-4/output.txt` (R 95 m, H 50 m, fov 60).
- s6 fixed camera: an unexplained matte magenta sphere the size of Busch's torso sits right of him for the whole hold; identify it (likely a deployable) or re-probe the pose eye.
- s5_replay: about 0.9 s of empty flag stand after imot's body leaves the frame; `out_ms` about 3500 instead of 3990.
- s4_tumi: about 1.1 s of tumi standing before the shot; `in_ms` 1300 would tighten it.
Done when the shenanigans suits are readable at 1080p and the s6 hold has no unexplained object.
