#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# Three-stage test run from the repo root. First the SPIR-V gate: `tools/shaders/recompile.sh
# --check` fails the run when a checked-in .spv no longer matches its GLSL source (a byte
# comparison, so it holds for the glslc version that wrote the .spv); it is skipped with a note when
# UNBOUND_SKIP_SHADER_CHECK=1 is set (CI, whose image has its own glslc) or glslc is not on PATH.
# Then the unit tests
# (`bazel test //...`), then, only when they pass, the smoke stage (`bazel test //:smoke`: wall-time
# probes and load-dependent tests, tagged `manual` so `//...` skips them). Extra arguments go to
# both bazel invocations. The exit status is the failing stage's: a failing stage stops the script
# (set -e), so no later stage runs after it.
#
# Feature branches defer the smoke stage to the branch end (docs/ORCHESTRATION.md, "Feature
# branches"): while a `.smoke-deferred` file sits in the repo root, the smoke stage is skipped with
# a note, unless UNBOUND_SMOKE=1 is set (the branch-end run and CI set it). On `main` the file is
# an error: it must be deleted on the branch before the branch merges.
set -euo pipefail
cd "$(dirname "$0")/.."
smoke=1
if [ -e .smoke-deferred ]; then
    if [ "$(git rev-parse --abbrev-ref HEAD 2>/dev/null)" = main ]; then
        echo "run_tests.sh: .smoke-deferred is on main; delete it (it belongs to a feature branch only)" >&2
        exit 1
    fi
    if [ "${UNBOUND_SMOKE:-}" != 1 ]; then
        smoke=0
    fi
fi
if [ "${UNBOUND_SKIP_SHADER_CHECK:-}" = 1 ]; then
    echo "run_tests.sh: UNBOUND_SKIP_SHADER_CHECK=1, skipping the SPIR-V staleness check" >&2
elif command -v glslc >/dev/null 2>&1; then
    tools/shaders/recompile.sh --check
else
    echo "run_tests.sh: glslc not found on PATH, skipping the SPIR-V staleness check" >&2
fi
bazel test //... "$@"
if [ "$smoke" = 1 ]; then
    bazel test //:smoke "$@"
else
    echo "run_tests.sh: smoke stage deferred to the branch end (.smoke-deferred); run a smoke test you touched by its label, or set UNBOUND_SMOKE=1" >&2
fi
