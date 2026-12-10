# Make slow and flaky tests cheap and load-independent

Area: build/hygiene
Where: joint_limits_rigor_test (A4); src/unbound/render (mount_mesh_test, suit_mesh_quality_test); tools/arm_layout:layout_search_test; src/unbound/animation/BUILD.bazel (joint_limit_build_test, weapon_clearance_test); src/unbound/app/BUILD.bazel (joint_limits_scenarios_test)

Done when the merge gate is not flaky and the listed tests are cheaper.

- [ ] (b) `joint_limits_rigor_test` (A4) costs about 3,700-3,900 s CPU (16 shards, about 5 min wall) and reruns whenever animation, modelling or the skeleton change. Reduce its cost or its rerun triggers.
- [ ] (c) `layout_search_test` takes about 139 s (size large); it searches the light four times through recursion. Splitting medium/heavy into their own target would cut it.
- [ ] (d) `joint_limit_build_test` (113 s alone), `weapon_clearance_test` (about 160 s alone, up to 430 s in the full parallel run, with the on-foot lean sweep) and `joint_limits_scenarios_test` (81 s, rebakes the light joint-limit table) take 280-410 s under the full parallel run and are sized large to pass; sharding added load without helping. An uncached gate now takes about 12.5 min wall. Share the baked table across them or cut their work.
- [ ] (e) `joint_limits_rigor_test` intermittently fails one shard with Bazel's sharding check ("Sharding requested, but the test runner did not advertise support for it by touching TEST_SHARD_STATUS_FILE"), seen on shard 4 of 16 in a full `tools/run_tests.sh`; an uncached rerun of the target and a second full run pass. Find why a shard sometimes does not touch the status file (a shard that dies early or runs no test) and make the gate deterministic.
- [ ] (f) Beside two coder builds, an uncached `bazel test //:smoke` timed out `mount_mesh_test` and `suit_mesh_quality_test`; both pass alone and the cached gate hides it. `mount_mesh_test` builds each suit's pack shell once per run (about 56 s alone). Make them pass uncached under load (cheaper work or load-independent budgets). (`collision_performance_test` and `knowledge_performance_test` are tagged `exclusive`; `region_test` is sized large.)
