# Share duplicated test fixtures and helpers

Area: build/hygiene
Where: testing/map_fixtures.hpp, slice-wars tests; tests/render_sim/beam_segment_step_world_test.cc; src/unbound/physics/*_test.cc

Done when each fixture/helper below is defined once in a shared testing header.

- [ ] (a) The slice-wars test fixture is duplicated in three test files; move it to `testing/map_fixtures.hpp`.
- [ ] (b) `freshAgent()` is defined separately in `tests/render_sim/beam_segment_step_world_test.cc`, eight `physics/*_test.cc` files, `app/session_test.cc` and `tutorial/course_test.cc`; share one helper.
