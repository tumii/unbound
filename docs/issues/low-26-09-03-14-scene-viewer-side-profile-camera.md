# Scene viewer: real side, back and profile cameras

Area: tools
Where: tools/scene_viewer camera; tools/scene_viewer --camera side; tools/scene_viewer camera modes; tools/scene_viewer; scene viewer front/side camera

Make `--camera side` / `back` true profile views (today a rear three-quarter orbit; `look:` does not turn the suit); done when a profile shot shows the suit side-on and the slice view/`ViewMode::k_side` can be photographed.

- [ ] (a) `--camera side` and `--camera back` produce frames indistinguishable from `front` (same capsule silhouette, same boxes on the chest): either the camera does not orbit or the agent's facing follows the camera yaw. Make side/back real side/back views.
- [ ] (b) The viewer's `--camera side` is a third-person orbit, not `ViewMode::k_side`, so no picture shows the single tick in the slice view, fly camera, followed remote, map-select or 2D (PLAYTEST 603).
- [ ] (c) `--camera side` is a three-quarter rear view, so weapon length is foreshortened; there is no true profile camera. Done when a true side-profile camera exists.
- [ ] (d) `--camera side` gives a rear three-quarter view, not a profile, and `look:` does not turn the suit for the camera.
- [ ] (e) The forward bend hinges at the waist only (hips and legs stay vertical) - a taste item. Viewer: `--distance` has no effect on the front camera and the side camera is a rear three-quarter view.
