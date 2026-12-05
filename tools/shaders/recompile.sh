#!/bin/sh
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# ISSUE 26-12-01-16 Checked-in SPIR-V can go stale without failing any gate
# Regenerates the checked-in .spv files under src/unbound/render/shaders
# from their .vert/.frag sources. Run this after editing any GLSL shader --
# the Bazel build never compiles GLSL itself; it only embeds the committed
# .spv as a C++ header (see tools/shaders/shader.bzl).
#
# usage: tools/shaders/recompile.sh [--check]
#   (no flag)  recompiles every .vert/.frag under src/unbound/render/shaders
#              to <src>.spv with glslc
#   --check    compiles to a temp dir under ${TMPDIR:-/tmp} and cmp's against
#              the checked-in .spv; exits 1 and names the stale file(s)
#   exit 2     glslc not found on PATH

set -eu

repo_root=$(cd "$(dirname "$0")/../.." && pwd)
shader_dir="$repo_root/src/unbound/render/shaders"

if ! command -v glslc >/dev/null 2>&1; then
    echo "recompile.sh: glslc not found on PATH" >&2
    exit 2
fi

check_mode=0
if [ "${1:-}" = "--check" ]; then
    check_mode=1
fi

stale=""
work_dir=""
cleanup() {
    if [ -n "$work_dir" ]; then
        rm -rf "$work_dir"
    fi
}
trap cleanup EXIT

for src in "$shader_dir"/*.vert "$shader_dir"/*.frag; do
    [ -e "$src" ] || continue
    if [ "$check_mode" -eq 1 ]; then
        work_dir=$(mktemp -d "${TMPDIR:-/tmp}/recompile_check.XXXXXX")
        tmp_spv="$work_dir/$(basename "$src").spv"
        glslc -o "$tmp_spv" "$src"
        if ! cmp -s "$tmp_spv" "$src.spv"; then
            stale="$stale $src.spv"
        fi
        rm -rf "$work_dir"
        work_dir=""
    else
        glslc -o "$src.spv" "$src"
    fi
done

if [ "$check_mode" -eq 1 ] && [ -n "$stale" ]; then
    echo "recompile.sh --check: stale .spv file(s):$stale" >&2
    exit 1
fi

exit 0
