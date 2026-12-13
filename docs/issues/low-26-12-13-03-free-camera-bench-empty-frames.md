# A free-camera scene_viewer bench without a pose at the last tick records empty frames and exits 0

Area: tools
Where: `tools/scene_viewer/scene_viewer.cpp` (the `--bench-frames` loop, `render_tick`)

- **Symptom:** with `--camera free` and no camera pose at the last tick, `render_tick` returns before drawing. Bench frames pass `want_screenshot = false`, so `free_camera_failed` is never set; the capture holds N frames of nothing and the run exits 0, unless a shot at the same tick already failed.
- **Expected:** the run refuses (exit 2, as for a skipped free-camera shot) instead of writing a capture.

Done when such a bench exits non-zero and writes no capture.
