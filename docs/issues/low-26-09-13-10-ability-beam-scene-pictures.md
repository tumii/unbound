# Scene pictures missing for beam, tether, shock, disc, aim frame

Area: tools
Where: tether_up scene; shock_behind scene; scene viewer; ego beam; tools/scene_viewer aim point; tools/scene_viewer branch scene

Capture the pictures that are missing or mistimed in the scene viewer; done when each item below is photographed and reviewed.

- [ ] (a) The swing, the hard stop and the cut have no viewer picture of the tension frames; the `tether_up` scene's jet action produced no motion while the same case passes in `grapple_step_test` - a viewer scripting quirk to check.
- [ ] (b) `shock_behind/1200` does not show 'ring gone, overcharge still running' (both have ended by then). Retime the scene.
- [ ] (c) There is no picture of the ego's own beam in first person or straight from behind (the third-person capture is edge-on), of a remote shooter's beam, or of the host/joined picker. Capture and review them.
- [ ] (d) The scene viewer's aim point is always 10 m along the eye ray, so the third-person frame turn toward a near point is never photographed; no picture of a remote peer, the side-view peer, the carried flag or remote thrusters following the aim frame (PLAYTEST EF 720).
- [ ] (e) Omni-to-directional growth was never captured: the branch scene's drop-map light is airborne until 1830 ms. Fix the scene timing. Also an edge-on halo at 30-50 m is unjudged (the arena wall covers the 30 m shot).
