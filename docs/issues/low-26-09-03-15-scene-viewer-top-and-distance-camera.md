# Scene viewer: top camera, distance clamp, camera offset

Area: tools
Where: tools/scene_viewer camera; FrameScene; tools/scene_viewer, src/unbound/render/view_tuning.hpp:k_chase_distance_max_mm, render/renderer3d_impl.cpp; tools/scene_viewer --camera top; tools/scene_viewer; tools/scene_viewer, `k_third_dolly_scale_max`; tools/scene_viewer scenes; tools/scene_viewer cameras; tools/scene_viewer --distance --fov

Fix the scene viewer camera framing and range (top camera crops the suit, third-person dolly clamps at about 20 m, no target offset); done when a scripted shot can frame the whole target at long distance and top/close shots show the full suit.

- [ ] (a) `--camera top` is the third-person camera at its pitch limit, not a true overhead; it shows the slab and its dark circular spawn hole but no suit. A real top view needs a camera path exposed through `FrameScene`.
- [ ] (b) scene_viewer `--distance` above 20 m is silently clamped by the third-person dolly limit (`k_chase_distance_max_mm`, 20 m), so no scripted shot can frame a whole 10 m wall or a mid-distance target. The `top` orbit camera also clamps against nearby geometry (150 m and 320 m `--distance` gave the same frame). Wanted: raise the clamp for the viewer, or add a free camera placement flag, and an orbit distance that ignores collision. (`--spawn-xy` already exists.) Same need for every rolling_hills-size map. Done when a scripted shot at 150 m distance frames the target.
- [ ] (c) `--camera top` frames the suit half off the bottom edge with the arm out of frame - a viewer defect (also the top camera cuts off the heavy's back).
- [ ] (d) The viewer's older gaps stand: the ego is placed at the map origin (a `--spawn-xy` now exists - use it to frame a real base), one `--box`, `--camera top` framing.
- [ ] (e) `close_*_top` framing crops the suit; the `dash@0` action alone shows no dash (jet first, as `thruster_e_dash` does); there is no shot at engagement range on a real map.
- [ ] (f) `--distance` drives the third-person dolly, clamped to 20 m (`k_third_dolly_scale_max`), so it cannot frame a whole map from above. The whole-map picture is `--menu map-select`. Done when a high overview camera exists or the option documents the limit.
- [ ] (g) Scene a's light-terrain shots stand inside katabatic_ta's bowl wall and crop the light and heavy at the frame edge; first-person look-down shows forearms, not the ground under the feet; the viewer's far camera stops at ~20 m.
- [ ] (h) The scene viewer has no camera target offset, no below or three-quarter view and the third-person dolly clamps at about 2 m, so close orbit and underside shots are impossible; `look:180` on the side camera gives the left profile.
- [ ] (i) The scene viewer aims at the torso and `--distance` bottoms out near 1.5 m, so `--fov 30` frames the chest, not the head; a look-at or camera-height flag is needed.
