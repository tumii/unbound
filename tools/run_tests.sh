#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# Three-stage test run from the repo root. First the SPIR-V gate: `tools/shaders/recompile.sh
# --check` fails the run when a checked-in .spv no longer matches its GLSL source (glslc output is
# byte-stable); it is skipped with a note when glslc is not on PATH. Then the unit tests
# (`bazel test //...`), then, only when they pass, the smoke stage (`bazel test //:smoke`: wall-time
# probes and load-dependent tests, tagged `manual` so `//...` skips them). Extra arguments go to
# both bazel invocations. The exit status is the failing stage's: a failing stage stops the script
# (set -e), so no later stage runs after it.
set -euo pipefail
cd "$(dirname "$0")/.."
if command -v glslc >/dev/null 2>&1; then
    tools/shaders/recompile.sh --check
else
    echo "run_tests.sh: glslc not found on PATH, skipping the SPIR-V staleness check" >&2
fi
bazel test //... "$@"
bazel test //:smoke "$@"
