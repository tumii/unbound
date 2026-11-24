# Load-dependent render tests time out in the unit stage

Area: tests, render
Where: `mount_mesh_test`, `weapon_clearance_test`, `suit_mesh_test`, `joint_limits_rigor_test`; `tools/run_tests.sh`

Under machine load (load average 30-60) these four tests hit TIMEOUT in the full `bazel test //...` unit stage and pass when rerun alone. Developer decision: flaky or load-dependent tests move out of the every-step unit stage into the smoke set (`//:smoke`), which runs once before a plan's or a series' merge.
Done when the four tests (and any others found load-dependent) are tagged or grouped so `bazel test //...` skips them and `//:smoke` runs them, and `docs/ORCHESTRATION.md`'s gate text says so.
