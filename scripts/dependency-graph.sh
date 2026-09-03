#!/usr/bin/env bash
# Thin wrapper: the graph logic lives in scripts/depgraph.py (unit-tested by
# scripts/depgraph_test.py). --check additionally runs
# scripts/check_structural_deps.sh's raw bazel-query assertions (label
# existence, intra-target reachability, specific deps()/rdeps() membership
# -- things a package-level rules file can't express) once depgraph.py's own
# --check passes, so one command runs both. See depgraph.py's module
# docstring for usage.
set -euo pipefail
here="$(cd "$(dirname "$0")" && pwd)"
python3 "$here/depgraph.py" "$@"
for arg in "$@"; do
    if [ "$arg" = "--check" ]; then
        exec "$here/check_structural_deps.sh"
    fi
done
