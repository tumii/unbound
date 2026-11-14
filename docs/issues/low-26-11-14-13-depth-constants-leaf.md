# Depth convention constants pull gpu_context into five renderers

Area: render, build
Where: `src/unbound/render/gpu_context.hpp` (`k_depth_compare_op`, `k_depth_clear`), `src/unbound/render/BUILD.bazel` (bounds_grid, entity, star, structure, terrain renderers), `scripts/dependency_rules.txt`

To read two compile-time constants, five renderer libraries and their tests link all of `:gpu_context` (bloom, glow tuning, thread profile, three imgui targets). The renderers otherwise get `k_depth_format` as a constructor argument. A leaf header for the depth convention (`k_depth_format`, the compare op, the clear value), shared by `gpu_context` and the renderers, would drop those edges and let a test `static_assert` the constants, as `:present_mode` was split out.

Also: `shaders/skybox.vert`'s comment still says "depth [0, 1], far -> 1" and "at the far plane"; under reversed Z its `0.9999 * w` sits next to the near plane (harmless while the skybox neither tests nor writes depth). `camera3d_test.cc`'s two near/far tests duplicate `ReversedDepthTest.NearIsOneAndFarIsZeroForEveryPlanePair`.

Done when the constants live in a leaf and the skybox comment is true.
