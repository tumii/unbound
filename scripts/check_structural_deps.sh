#!/bin/sh
# Structural dependency assertions for PLAN-housekeep-architecture that a
# package-level rules file (scripts/dependency_rules.txt) can't express:
# label existence, intra-target reachability, and specific deps()/rdeps()
# membership. Run by scripts/dependency-graph.sh --check (chained after
# depgraph.py's own --check), or by hand. Each assertion is one `bazel
# query`; the first that fails prints its name and the query's own output,
# then exits 1. Exits 0 when every assertion holds.
#
# usage: scripts/check_structural_deps.sh
set -eu

repo_root=$(cd "$(dirname "$0")/.." && pwd)
cd "$repo_root"

fail() {
    name="$1"
    output="$2"
    echo "check_structural_deps.sh: FAILED: $name" >&2
    if [ -n "$output" ]; then
        echo "$output" >&2
    fi
    exit 1
}

# 1. render3d/render_api no longer exist as packages -- every label that
# used to live under them moved into //src/unbound/render (housekeep step
# 4-5).
out=$(bazel query 'kind(rule, //src/unbound/render3d/... + //src/unbound/render_api/...)' 2>/dev/null || true)
if [ -n "$out" ]; then
    fail "no label under //src/unbound/render3d or //src/unbound/render_api" "$out"
fi

# 2. nothing under render depends on app ("app has no in-edges").
out=$(bazel query 'somepath(//src/unbound/render:all, //src/unbound/app:all)' 2>/dev/null || true)
if [ -n "$out" ]; then
    fail "somepath(//src/unbound/render:all, //src/unbound/app:all) is empty" "$out"
fi

# 3. the 2D and 3D backends never depend on each other.
out=$(bazel query 'somepath(//src/unbound/render:backend_2d, //src/unbound/render:backend_3d)' 2>/dev/null || true)
if [ -n "$out" ]; then
    fail "backend_2d does not reach backend_3d" "$out"
fi
out=$(bazel query 'somepath(//src/unbound/render:backend_3d, //src/unbound/render:backend_2d)' 2>/dev/null || true)
if [ -n "$out" ]; then
    fail "backend_3d does not reach backend_2d" "$out"
fi

# 4. input:keymap stays config- and SDL-free (input_sampler.hpp/:input is
# the only SDL-touching target in this package).
out=$(bazel query 'deps(//src/unbound/input:keymap)' 2>/dev/null | grep -E '^//src/unbound/config|third_party/sdl3' || true)
if [ -n "$out" ]; then
    fail "deps(//src/unbound/input:keymap) is free of config and sdl3" "$out"
fi

# 5. only physics's own targets (and the packages the plan's rules file
# already allows, e.g. server/client/net/app/testing) may depend on the
# simulation kernel -- audio, render and ui only ever need physics:types
# (the housekeep plan's whole point for the projectile-properties split).
out=$(bazel query 'rdeps(//src/..., //src/unbound/physics:sim)' 2>/dev/null | grep -v '^//src/unbound/physics' | grep -E '^//src/unbound/(audio|render|ui)[:/]' || true)
if [ -n "$out" ]; then
    fail "rdeps(//src/..., //src/unbound/physics:sim) outside physics/ has no audio/render/ui member" "$out"
fi

# 6. //unbound/common is the leaf of pure types and definitions: nothing
# under it may depend on anything in //src. Fails (never passes vacuously)
# when the query errors or //unbound/common/... matches no target.
if ! targets=$(bazel query '//unbound/common/...' 2>&1); then
    fail "bazel query //unbound/common/... succeeds" "$targets"
fi
if [ -z "$(printf '%s\n' "$targets" | grep '^//unbound/common' || true)" ]; then
    fail "//unbound/common/... matches at least one target" "$targets"
fi
if ! out=$(bazel query 'deps(//unbound/common/...) intersect //src/...' 2>/dev/null); then
    fail "bazel query 'deps(//unbound/common/...) intersect //src/...' succeeds" "$out"
fi
if [ -n "$out" ]; then
    fail "deps(//unbound/common/...) contains no //src/... label" "$out"
fi

# 7. //unbound/game holds the game rules over the //unbound/common tables:
# like common, nothing under it may depend on anything in //src. Fails (never
# passes vacuously) when the query errors or //unbound/game/... matches no
# target.
if ! targets=$(bazel query '//unbound/game/...' 2>&1); then
    fail "bazel query //unbound/game/... succeeds" "$targets"
fi
if [ -z "$(printf '%s\n' "$targets" | grep '^//unbound/game' || true)" ]; then
    fail "//unbound/game/... matches at least one target" "$targets"
fi
if ! out=$(bazel query 'deps(//unbound/game/...) intersect //src/...' 2>/dev/null); then
    fail "bazel query 'deps(//unbound/game/...) intersect //src/...' succeeds" "$out"
fi
if [ -n "$out" ]; then
    fail "deps(//unbound/game/...) contains no //src/... label" "$out"
fi

# 8. //unbound/modelling holds the geometric facts of suits and weapons as integer data: it
# depends on //unbound/common only, so nothing under it may depend on anything in //src or
# //unbound/game. Fails (never passes vacuously) when the query errors or
# //unbound/modelling/... matches no target.
if ! targets=$(bazel query '//unbound/modelling/...' 2>&1); then
    fail "bazel query //unbound/modelling/... succeeds" "$targets"
fi
if [ -z "$(printf '%s\n' "$targets" | grep '^//unbound/modelling' || true)" ]; then
    fail "//unbound/modelling/... matches at least one target" "$targets"
fi
if ! out=$(bazel query 'deps(//unbound/modelling/...) intersect (//src/... + //unbound/game/...)' 2>/dev/null); then
    fail "bazel query 'deps(//unbound/modelling/...) intersect (//src/... + //unbound/game/...)' succeeds" "$out"
fi
if [ -n "$out" ]; then
    fail "deps(//unbound/modelling/...) contains no //src/... or //unbound/game/... label" "$out"
fi

echo "check_structural_deps.sh: all structural assertions pass"
exit 0
