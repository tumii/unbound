# Share duplicated test fixtures and helpers

Area: build/hygiene
Where: testing/map_fixtures.hpp, slice-wars tests; src/unbound/render/visuals_test.cc; tests/render_sim/beam_segment_step_world_test.cc

Done when each fixture/helper below is defined once in a shared testing header.

- [ ] (a) The slice-wars test fixture is duplicated in three test files; move it to `testing/map_fixtures.hpp`.
- [ ] (b) `freshAgent()` is duplicated in `render/visuals_test.cc` and `tests/render_sim/beam_segment_step_world_test.cc`; share one helper.
