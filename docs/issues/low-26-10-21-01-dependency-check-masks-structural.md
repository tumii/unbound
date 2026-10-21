# dependency-graph.sh --check skips the structural assertions while depgraph.py is red

Area: build, architecture
Where: `scripts/dependency-graph.sh`, `scripts/check_structural_deps.sh`

`scripts/dependency-graph.sh` runs under `set -e`, so when `depgraph.py --check` fails (today on the three edges of ISSUE 26-10-20-01) the script exits before `check_structural_deps.sh` and `unused_deps.py --check` run. A failing structural assertion stays invisible behind a known red edge. Until this is fixed the merge gate also runs `scripts/check_structural_deps.sh` directly. Done when `--check` runs all three checks and fails if any of them fails, reporting each.
