# Mannequin and compact-pod body test/doc nits

Area: build/hygiene
Where: src/unbound/render/entity_visual_tuning_test.cc, src/unbound/animation/body_overlap.cpp, tests/render_sim/mannequin_step_world_test.cc

Done when each item below is fixed.

- [ ] (a) `EyeOrbColorTest` is outside the anonymous namespace (`entity_visual_tuning_test.cc`); A8 (posed hand centre = `palmCenter`) is pinned in one stepWorld scenario only; new BUILD deps were appended unsorted (render, animation tests, `tests/render_sim`); `body_overlap.cpp` `searchPair` has an out-param by non-const reference; a hand-typed pi in `mannequin_step_world_test.cc`; the joint-ball relations have no static_assert.
