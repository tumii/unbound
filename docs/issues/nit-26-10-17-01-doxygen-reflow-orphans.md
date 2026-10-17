# Doxygen orphan lines from clang-format reflow

Area: code docs
Where: src/unbound/animation/arm_pose.hpp:107, src/unbound/physics/physics_world.hpp:534 and :740, src/unbound/render/ski_dish.hpp:71, src/unbound/render/visuals.hpp:81 and :492, src/unbound/render/renderer3d_impl.cpp:760

Doxygen blocks where clang-format wrapped a single word (`/// (presentation only,`, `/// updates`, `/// implies`, `/// shown +`, `/// melee`, `/// second`, `/// in`) onto its own line, so the continuation reads as a broken sentence.

- [ ] Rejoin each block so every line carries a full clause (shorten the first line or move the break), then let the hook reformat.
