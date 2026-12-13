#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# Runs a profiler around a canned bench scenario or the client, built with --config=profile
# (symbols, frame pointers, the default -O2).
# usage: tools/profile.sh <perf|callgrind> <out_dir> <scenario-name|play> [args...]
#   perf      perf record -e cycles:u --user-callchains -F 999 --call-graph fp (user-space events and
#             callchains only, which perf_event_paranoid 2 allows); writes <out>/perf.data, <out>/perf_report.txt and
#             <out>/perf.script (open at https://profiler.firefox.com, or `perf report -i`).
#   callgrind valgrind --tool=callgrind around the bench only; writes <out>/callgrind.out and
#             <out>/callgrind_report.txt (open with kcachegrind).
#   A scenario is tools/bench/scenarios/<name>.sh, run with its output in <out>/bench; `play` runs
#   bazel-bin/src/unbound/app/main. [args...] go to the scenario script or the client.
# The profile build replaces Bazel's analysis cache for this checkout, so it warns first: a build
# or test running in parallel in the same checkout may be disturbed.
# Exit 2 on a bad argument (including `callgrind ... play`), 3 when the tool is missing.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

usage() {
    echo "usage: tools/profile.sh <perf|callgrind> <out_dir> <scenario-name|play> [args...]" >&2
    exit 2
}

(($# >= 3)) || usage
tool=$1 out=$2 target=$3
shift 3

case "$tool" in
    perf | callgrind) ;;
    *) usage ;;
esac
if [[ $tool == callgrind && $target == play ]]; then
    echo "callgrind runs the bench only" >&2
    exit 2
fi
if [[ $target != play && ! -f tools/bench/scenarios/${target}.sh ]]; then
    echo "unknown scenario '${target}' (tools/bench/scenarios/<name>.sh)" >&2
    exit 2
fi
if [[ $tool == perf ]] && ! command -v perf > /dev/null; then
    echo "perf not found; install: sudo pacman -S perf" >&2
    exit 3
fi
if [[ $tool == callgrind ]] && ! command -v valgrind > /dev/null; then
    echo "valgrind not found; install: sudo pacman -S valgrind kcachegrind" >&2
    exit 3
fi

echo "warning: the --config=profile build replaces this checkout's Bazel analysis cache and can disturb a build or test running in parallel here" >&2
if [[ $target == play ]]; then
    bazel build --config=profile //src/unbound/app:main
else
    bazel build --config=profile //tools/bench:bench
fi
mkdir -p "$out"

if [[ $tool == perf ]]; then
    prefix="perf record -e cycles:u --user-callchains -F 999 --call-graph fp -o $out/perf.data --"
else
    prefix="valgrind --tool=callgrind --callgrind-out-file=$out/callgrind.out"
fi

if [[ $target == play ]]; then
    # The prefix is word-split on purpose.
    # shellcheck disable=SC2086
    $prefix bazel-bin/src/unbound/app/main "$@"
else
    BENCH_WRAP="$prefix" "tools/bench/scenarios/${target}.sh" "$out/bench" "$@"
fi

if [[ $tool == perf ]]; then
    perf report -i "$out/perf.data" --stdio --no-children --percent-limit 0.5 > "$out/perf_report.txt"
    perf script -i "$out/perf.data" > "$out/perf.script"
    echo "open $out/perf.script at https://profiler.firefox.com (Load a profile from file), or browse with: perf report -i $out/perf.data"
else
    callgrind_annotate "$out/callgrind.out" > "$out/callgrind_report.txt"
    echo "open with: kcachegrind $out/callgrind.out"
fi
