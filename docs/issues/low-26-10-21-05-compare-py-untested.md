# tools/bench/compare.py has no tests

Area: tools, tests
Where: `tools/bench/compare.py`, `tools/bench/BUILD.bazel` (no `:compare_test`)

The profile summary comparison is checked only by hand. Owed cases: identical files exit 0; p99 doubling above the floor exits 1 with REGRESSED; doubling below the floor exits 0; a mean-only regression exits 1; new-only and gone-only rows are marked, not flagged; a missing file exits 2; a directory and a file path are both accepted. Done when `tools/bench/compare_test.py` and a `py_test` cover these cases.
