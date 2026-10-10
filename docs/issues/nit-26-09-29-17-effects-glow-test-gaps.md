# Debris, disc glow and bloom test/doc gaps

Area: build/hygiene
Where: gpu_context, bloom_renderer.cpp, glow.cpp ceilHalf, BloomRenderer constructor; debris tests; render headers; disc glow tests

Done when each item below is fixed.

- [ ] (a) `gpu_context -> glow_tuning` edge only for `k_bloom_intensity`; bloom_renderer.cpp anonymous helpers and glow.cpp's `ceilHalf` lack Doxygen; `BloomRenderer`'s constructor leaks created objects if a later step throws (same as skybox_renderer); the GPU passes, the rim falloff and `begin(emissive)` have no unit seam.
- [ ] (b) No test sits exactly at 45 degrees; mp-units constants appear in a render header (as in visuals.hpp).
- [ ] (c) Omni-to-directional rotates the circle's arbitrary axis (reads as a clean rotation); the re-armed test depends on tau < ~216 ms; no tests for the omni target, directional-to-omni, or the held-path blend.
