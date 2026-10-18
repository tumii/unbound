# Scene viewer: top camera, distance clamp, camera offset

Area: tools
Where: tools/scene_viewer camera; FrameScene; tools/scene_viewer, src/unbound/render/view_tuning.hpp:k_chase_distance_max_mm, render/renderer3d_impl.cpp; tools/scene_viewer --camera top; tools/scene_viewer; tools/scene_viewer, `k_third_dolly_scale_max`; tools/scene_viewer scenes; tools/scene_viewer cameras; tools/scene_viewer --distance --fov

Fix the scene viewer's orbit cameras (top camera crops the suit, third-person dolly clamps at about 20 m); `--camera free` places a camera anywhere, so what remains is the canned orbit cameras' framing; done when top/close orbit shots show the full suit and the clamp is raised or documented.

- [ ] (a) `--camera top` is the third-person camera at its pitch limit, not a true overhead; it shows the slab and its dark circular spawn hole but no suit. A real top view needs a camera path exposed through `FrameScene`.
- [ ] (c) `--camera top` frames the suit half off the bottom edge with the arm out of frame - a viewer defect (also the top camera cuts off the heavy's back).
- [ ] (d) The viewer's older gaps stand: the ego is placed at the map origin (a `--spawn-xy` now exists - use it to frame a real base), one `--box`, `--camera top` framing.
- [ ] (e) `close_*_top` framing crops the suit; the `dash@0` action alone shows no dash (jet first, as `thruster_e_dash` does); there is no shot at engagement range on a real map.
- [ ] (f) `--distance` drives the third-person dolly, clamped to 20 m (`k_third_dolly_scale_max`), so it cannot frame a whole map from above. The whole-map picture is `--menu map-select`. Done when a high overview camera exists or the option documents the limit.
- [ ] (g) Scene a's light-terrain shots stand inside katabatic_ta's bowl wall and crop the light and heavy at the frame edge; first-person look-down shows forearms, not the ground under the feet; the viewer's far camera stops at ~20 m.
