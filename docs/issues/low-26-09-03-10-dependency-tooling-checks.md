# Harden structural-deps check and dependency graph rendering

Area: docs
Where: docs/graphs/*.svg; scripts/dependency-graph.sh; scripts/check_structural_deps.sh

Done when failing bazel queries fail the assertions and the SVG graphs are rendered with graphviz.

- [ ] (a) `docs/graphs/*.svg` were rendered by `depgraph.py`'s fallback writer because the box had no `dot`. Install graphviz and rerun `scripts/dependency-graph.sh --out docs/graphs` for legible graphs.
- [ ] (b) Assertions 1-5 still pass vacuously when their `bazel query` errors (`2>/dev/null || true`); assertion 6 does not. Make a failing query fail the assertion (drop the `|| true`, check the exit code).
