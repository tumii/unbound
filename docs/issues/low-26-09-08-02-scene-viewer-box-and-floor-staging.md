# Scene viewer: multi-box staging, floor size, box artifact

Area: tools
Where: scene viewer --box, railgun scenes; tools/scene_viewer scene_script --box; tools/scene_viewer --box; tools/scene_viewer/scenes/ski_board_b_wall_lock.sh

Improve how the scene viewer stages boxes, walls and floors; done when each item below is resolved.

- [ ] (a) The default scene-viewer floor is 16 m across: any projectile fired far enough hits its wall, and `--box 40000` scenes cannot show a hit. The railgun scenes should use `--map` (e.g. `rolling_hills_1600x1600`) or the viewer should grow its default floor.
- [ ] (b) `--box` takes one structure, so there is no picture of a grapple bend or the three-bend cut, nor of the three-box base of `dangerous_crossing_t2` or the tutorial's plate-on-pylons (structure outlines); the wrap is pinned by `replay_test` only. Add multi-box CLI plumbing in `scene_script` (`--camera-at`/`--look-at` already place the viewer).
- [ ] (c) Every scene-viewer `--box` scene shows a solid dark blue-grey triangle about 0.3 m across hanging about 1.8 m in front of the suit at chest height before any cast (`attached_box_side/150.png` at about (685, 358)) - unexplained geometry. Find and remove it.
- [ ] (d) In `ski_board_b_wall_lock.sh` the front camera sits behind the box (grey frame), the box hides the lower body in third/third_wide late in the slide, and the rising_* shots frame the box out of view. Also never photographed: the chaingun L mark beyond 500 m (needs a near-level shot at a slope 600-900 m out). Fix the camera placement and add the missing shot.
- [ ] (e) `--box` cannot stage a long or rising wall, so the rising lock line is unphotographed, and there is no half-pipe scene. Add both.
