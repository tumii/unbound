# Run scripts/*_test.py under bazel test

Area: build/hygiene
Where: scripts/depgraph_test.py; scripts/unused_deps_test.py; scripts/depgraph_test.py

Done when `bazel test //...` runs both python script tests.

- [ ] (a) `scripts/depgraph_test.py` is not a Bazel target, so `bazel test //...` never runs it. Add a py_test (as for `unused_deps_test.py` if that is wired) or call it from `tools/run_tests.sh`.
- [ ] (b) `unused_deps_test.py` and `depgraph_test.py` are not bazel targets; nothing runs them automatically. Wrap them as `py_test` targets.
