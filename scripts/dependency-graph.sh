#!/usr/bin/env bash
# ISSUE 26-09-21-09 dependency-graph.sh cannot see third-party edges
# ISSUE 26-10-21-01 dependency-graph.sh --check skips the structural assertions while depgraph.py is red
# Thin wrapper: the graph logic lives in scripts/depgraph.py (unit-tested by
# scripts/depgraph_test.py). --check additionally runs
# scripts/check_structural_deps.sh's raw bazel-query assertions (label
# existence, intra-target reachability, specific deps()/rdeps() membership
# -- things a package-level rules file can't express) once depgraph.py's own
# --check passes, so one command runs both. See depgraph.py's module
# docstring for usage. After those, --check runs scripts/unused_deps.py --check
# (every direct first-party dep is backed by an include, or allowlisted).
set -euo pipefail
here="$(cd "$(dirname "$0")" && pwd)"
python3 "$here/depgraph.py" "$@"
for arg in "$@"; do
    if [ "$arg" = "--check" ]; then
        "$here/check_structural_deps.sh"
        exec python3 "$here/unused_deps.py" --check
    fi
done
