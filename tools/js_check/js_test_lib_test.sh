#!/usr/bin/env bash
# Runs the js_test fixtures under qjs exactly as the js_test macro does and checks each exit code
# and the runner's output lines.
# Args: qjs, prelude, lib, fixture directory.
set -uo pipefail
QJS="$1"
PRELUDE="$2"
LIB="$3"
DIR="$4"
failures=0

run() {
  OUT="$("$QJS" --std -I "$PRELUDE" -I "$LIB" -C "$DIR/$1" 2>&1)"
  CODE=$?
}

fail() {
  echo "FAIL $1: $2"
  echo "$OUT" | sed 's/^/    /'
  failures=$((failures + 1))
}

expect_exit() {
  [[ "$CODE" == "$2" ]] || fail "$1" "exit $CODE, expected $2"
}

expect_line() {
  grep -qxF -- "$2" <<<"$OUT" || fail "$1" "no line '$2'"
}

expect_prefix() {
  grep -qF -- "$2" <<<"$(grep -E '^(ok|FAIL) ' <<<"$OUT")" || fail "$1" "no line starting '$2'"
}

expect_last() {
  local last
  last="$(tail -n 1 <<<"$OUT")"
  [[ "$last" == "$2" ]] || fail "$1" "last line '$last', expected '$2'"
}

run two_pass.js
expect_exit two_pass 0
expect_line two_pass "ok sync passes"
expect_line two_pass "ok async passes"
expect_last two_pass "js_test: 2 tests, 0 failed"

run one_fails.js
expect_exit one_fails 1
expect_prefix one_fails "FAIL middle:"
expect_line one_fails "ok first"
expect_line one_fails "ok last"
expect_line one_fails "js_test: 3 tests, 1 failed"

run async_rejects.js
expect_exit async_rejects 1
expect_prefix async_rejects "FAIL rejects:"

run no_tests.js
expect_exit no_tests 1
expect_last no_tests "js_test: 0 tests, 0 failed"

run top_level_throw.js
expect_exit top_level_throw 1

run lib_functions.js
expect_exit lib_functions 0
grep -q '^FAIL ' <<<"$OUT" && fail lib_functions "a library test failed"

if ((failures > 0)); then
  echo "$failures failed"
  exit 1
fi
echo "all js_test fixtures behave"
