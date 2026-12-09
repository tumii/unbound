#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# Thin wrapper: the graph logic lives in scripts/depgraph.py (unit-tested by
# scripts/depgraph_test.py). See depgraph.py's module docstring for usage.
# Limit: the graph holds only this repo's cc_library/cc_binary targets, so
# external repos (@repo//...) and aliases are invisible to it and to --check;
# it cannot count or verify third-party edges.
# With --check it runs three checks, each to completion whatever the others
# report: depgraph.py --check (the rules file), scripts/check_structural_deps.sh
# (raw bazel-query assertions: label existence, intra-target reachability,
# specific deps()/rdeps() membership -- things a package-level rules file can't
# express) and scripts/unused_deps.py --check (every direct first-party dep is
# backed by an include, or allowlisted). It prints a PASS/FAIL line per check
# and exits non-zero if any of them failed.
set -uo pipefail
here="$(cd "$(dirname "$0")" && pwd)"
check=0
for arg in "$@"; do
    if [ "$arg" = "--check" ]; then
        check=1
    fi
done
if [ "$check" -eq 0 ]; then
    exec python3 "$here/depgraph.py" "$@"
fi
failed=0
run_check() {
    local name="$1"
    shift
    if "$@"; then
        echo "dependency-graph.sh: PASS $name"
    else
        echo "dependency-graph.sh: FAIL $name" >&2
        failed=1
    fi
}
run_check "depgraph.py --check" python3 "$here/depgraph.py" "$@"
run_check "check_structural_deps.sh" "$here/check_structural_deps.sh"
run_check "unused_deps.py --check" python3 "$here/unused_deps.py" --check
exit "$failed"
