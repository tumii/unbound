# Make slow and flaky tests cheap and load-independent

Area: build/hygiene
Where: src/unbound/physics/collision_performance_test; joint_limits_rigor_test (A4); tools/arm_layout:layout_search_test; src/unbound/animation/BUILD.bazel (joint_limit_build_test, weapon_clearance_test); src/unbound/app/BUILD.bazel (joint_limits_scenarios_test)

Done when the merge gate is not flaky and the listed tests are cheaper.

- [ ] (a) `collision_performance_test` is wall-clock based (10 ms budget) and fails under a parallel `bazel test //...` load (seen at 10.22 ms, 14 ms; about one run in four), always green alone. Make it load-independent (count work instead of time, or measure CPU time with a margin, or tag it exclusive/local) so the merge gate is not flaky.
- [ ] (b) `joint_limits_rigor_test` (A4) costs about 3,700-3,900 s CPU (16 shards, about 5 min wall) and reruns whenever animation, modelling or the skeleton change. Reduce its cost or its rerun triggers.
- [ ] (c) `layout_search_test` takes about 139 s (size large); it searches the light four times through recursion. Splitting medium/heavy into their own target would cut it.
- [ ] (d) `joint_limit_build_test` (113 s alone), `weapon_clearance_test` (about 160 s alone, up to 430 s in the full parallel run, with the on-foot lean sweep) and `joint_limits_scenarios_test` (81 s, rebakes the light joint-limit table) take 280-410 s under the full parallel run and are sized large to pass; sharding added load without helping. An uncached gate now takes about 12.5 min wall. Share the baked table across them or cut their work.
