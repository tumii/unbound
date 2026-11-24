#!/usr/bin/env bash
# Two-stage test run from the repo root: the unit tests (`bazel test //...`), then, only when they
# pass, the smoke stage (`bazel test //:smoke`: wall-time probes and load-dependent tests, tagged
# `manual` so `//...` skips them). Extra arguments go to both invocations. The exit status is the
# failing stage's: a failing first stage stops the script (set -e), so the smoke stage never runs
# after it.
set -euo pipefail
cd "$(dirname "$0")/.."
bazel test //... "$@"
bazel test //:smoke "$@"
