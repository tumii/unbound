#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# The test main of scene_trace_test (scene_test.bzl): runs the scene script SCENE_SCRIPT with
# SCENE_TRACE pointing at scene_trace, after checking that it states and checks expectations.
set -euo pipefail
scene="${SCENE_SCRIPT:?SCENE_SCRIPT is not set}"
if ! grep -Eq '^# expect(\[[a-z0-9_]+\])?: ' "$scene"; then
    echo "run_scene_test: $scene has no '# expect:' line" >&2
    exit 1
fi
# ISSUE 26-12-11-87 the --expect check also matches a comment line
if ! grep -q -e '--expect ' "$scene"; then
    echo "run_scene_test: $scene never passes --expect to scene_trace" >&2
    exit 1
fi
exec bash "$scene"
