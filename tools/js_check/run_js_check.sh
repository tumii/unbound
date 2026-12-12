#!/usr/bin/env bash
# Runs its arguments as a command; js_check_test passes the js_check binary and the files to check.
set -euo pipefail
exec "$@"
