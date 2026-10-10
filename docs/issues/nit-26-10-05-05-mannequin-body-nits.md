# Mannequin and compact-pod body test/doc nits

Area: build/hygiene
Where: entity_visual_tuning_test.cc, body_overlap.cpp, mannequin_step_world_test.cc; judgeConnectorHits, connectorOutsideBallMm, k_socket_sink_mm

Done when each item below is fixed.

- [ ] (a) `EyeOrbColorTest` is outside the anonymous namespace (`entity_visual_tuning_test.cc`); A8 (posed hand centre = `palmCenter`) is pinned in one stepWorld scenario only; new BUILD deps were appended unsorted (render, animation tests, `tests/render_sim`); `body_overlap.cpp` `searchPair` has an out-param by non-const reference; a hand-typed pi in `mannequin_step_world_test.cc`; the joint-ball relations have no static_assert.
- [ ] (b) `judgeConnectorHits` comment still names the old own-connector formula; `connectorOutsideBallMm`'s `\pre` omits `u0 > 0`; a stray line break in `k_socket_sink_mm`'s comment.
