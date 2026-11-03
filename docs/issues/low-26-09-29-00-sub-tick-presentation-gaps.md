# Feed grapple and projectile heads through sub-tick hold

Area: render-3d
Where: src/unbound/animation/grapple_pose.hpp (grappleRopeGeometry); subTickPoseState; renderer3d_impl.cpp:drawProjectiles (~1926); FrameScene

Sub-tick presentation state must cover the grapple cord and projectile heads. Done when each item below is fixed and slow motion shows no per-tick stepping or step-back.

- [ ] (a) [animation/grapple_pose.hpp grappleRopeGeometry; subTickPoseState] The grapple hook's retract (from `grapple.remaining_ns`) is not in `subTickPoseState`, so the retracting cord steps per tick in slow motion. Add it to the sub-tick pose state.
- [ ] (b) [renderer3d_impl.cpp:drawProjectiles (~1926); FrameScene] The 3D projectile head in `drawProjectiles` computes its own sub-tick fraction from `s.tick_wall_ns` and bypasses the per-snapshot hold, so after a mid-tick drop in time scale it can step back up to one tick. Pass the held fraction through `FrameScene`.
