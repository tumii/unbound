#!/usr/bin/env bash
# Thin wrapper: the graph logic lives in scripts/depgraph.py (unit-tested by
# scripts/depgraph_test.py). See that file's module docstring for usage.
set -euo pipefail
here="$(cd "$(dirname "$0")" && pwd)"
exec python3 "$here/depgraph.py" "$@"
