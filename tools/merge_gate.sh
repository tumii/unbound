#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# The merge gate in one command, from the repo root: tools/run_tests.sh, then
# scripts/unused_deps.py --check, scripts/dependency-graph.sh --check and
# scripts/check_docs_refs.py --check. Every gate runs to completion whatever the others report;
# the script prints one PASS/FAIL line per gate and the git tree id it judged, and exits 1 when any
# gate failed. Extra arguments go to tools/run_tests.sh (and so to both bazel test invocations).
#
#   tools/merge_gate.sh --config=quiet
#   UNBOUND_SMOKE=1 tools/merge_gate.sh --config=quiet   # also the smoke stage on a feature branch
#
# UNBOUND_GATE_LOGS=DIR copies test.log and test.xml of every test that failed in this run to
# DIR/<package>/<test>/ (the CI workflow uploads that directory).
set -uo pipefail
cd "$(dirname "$0")/.."
start="$(mktemp)"
trap 'rm -f "$start"' EXIT
results=()
failed=0

gate() {
    local name="$1"
    shift
    "$@"
    local rc=$?
    if [ "$rc" -eq 0 ]; then
        results+=("PASS $name")
    else
        results+=("FAIL $name (exit $rc)")
        failed=1
    fi
}

gate run_tests tools/run_tests.sh "$@"
gate unused_deps python3 scripts/unused_deps.py --check
gate dependency-graph scripts/dependency-graph.sh --check
gate check_docs_refs python3 scripts/check_docs_refs.py --check

if [ "$failed" = 1 ] && [ -n "${UNBOUND_GATE_LOGS:-}" ]; then
    testlogs="$(bazel info bazel-testlogs 2>/dev/null)"
    if [ -n "$testlogs" ] && [ -d "$testlogs" ]; then
        mkdir -p "$UNBOUND_GATE_LOGS"
        while IFS= read -r xml; do
            if grep -q '<failure\|<error' "$xml"; then
                dir="$(dirname "$xml")"
                dest="$UNBOUND_GATE_LOGS/${dir#"$testlogs"/}"
                mkdir -p "$dest"
                cp -f "$xml" "$dir/test.log" "$dest/" 2>/dev/null || true
            fi
        done < <(find -L "$testlogs" -name test.xml -newer "$start" 2>/dev/null)
    fi
fi

printf '%s\n' "${results[@]}"
echo "tree $(git rev-parse 'HEAD^{tree}')$(git diff --quiet HEAD 2>/dev/null || echo ' (plus uncommitted changes)')"
exit "$failed"
