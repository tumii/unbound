# Hurt ring, minimap and scene_viewer feed test nits

Area: docs
Where: resolveMeleeHits (physics_world.hpp ~L359), hurtRingRadialFactor; scene_viewer --match, eventLogLineFor; minimap_layout_test.cc ~L313, minimap_layout.hpp; hurtRingVertexAlpha, hurt_ring_test.cc, minimap_layout_test.cc, parseSceneArgs

Done when each item below is fixed.

- [ ] (a) A broken line in `resolveMeleeHits`' Doxygen (`physics_world.hpp` ~L359); `hurtRingRadialFactor` says nothing about t outside [0,1] (no caller produces it); 'several sources in one tick: last hit wins' is undocumented.
- [ ] (b) scene_viewer's `--match` feed and announce lines are hand-written literals that can drift from `eventLogLineFor`; `ThrowingTheFlagFires...` drives the throw with `k_arm_spinup_ns` / `k_arm_throw_swing_ns`; the palette tests depend on the float-to-byte truncation.
- [ ] (c) A test comment says radius 10 where the code uses 8 (`minimap_layout_test.cc` ~L313); the 'Art round 1' block in `minimap_layout.hpp` still says the dot is 'legible at any size' (corrected three lines below).
- [ ] (d) Inline comment in `hurt_ring_test.cc` and `minimap_layout_test.cc`, a hand-written `k_pi`, hand-written max/clamp in `hurtRingVertexAlpha`, and `parseSceneArgs`'s error list does not name the `--fov` error.
