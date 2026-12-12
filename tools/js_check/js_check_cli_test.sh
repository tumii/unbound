#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.
#
# The js_check command-line contract: exit codes, error-line prefix with file line, summary line.
# Usage: js_check_cli_test.sh JS_CHECK TESTDATA_DIR
set -uo pipefail

tool="$1"
data="$2"
failures=0
out=""
code=0

run() {
    out="$("$tool" "$@" 2>/dev/null)"
    code=$?
}

fail() {
    echo "FAIL: $*"
    echo "  exit ${code}, stdout:"
    printf '%s\n' "${out}" | sed 's/^/    /'
    failures=$((failures + 1))
}

expect_exit() {
    local want="$1" name="$2"
    [[ "${code}" == "${want}" ]] || fail "${name}: want exit ${want}"
}

last_line() { printf '%s\n' "${out}" | tail -n 1; }

# good.js (1 script) + good.html (classic + JSON; the src script is not inline) = 3 scripts.
run "${data}/good.js" "${data}/good.html"
expect_exit 0 "good files"
[[ "$(last_line)" == "js_check: 3 scripts, 0 failed" ]] || fail "good files: summary"

# bad.js: `let let` on line 3.
run "${data}/bad.js"
expect_exit 1 "bad.js"
grep -q "^${data}/bad.js:3:" <<<"${out}" || fail "bad.js: error line at file line 3"

# bad.html: `let let` in the second inline script, on file line 10 (line 3 of that script).
run "${data}/bad.html"
expect_exit 1 "bad.html"
grep -q "^${data}/bad.html:10:" <<<"${out}" || fail "bad.html: error line at file line 10"

run "${data}/bad_json.html"
expect_exit 1 "bad_json.html"

run "${data}/does_not_exist.js"
expect_exit 2 "missing file"
[[ "${out}" != *"js_check: "*" scripts, "* ]] || fail "missing file: no summary"

run "${data}/notes.txt"
expect_exit 2 "other extension"
[[ "${out}" != *"js_check: "*" scripts, "* ]] || fail "other extension: no summary"

run
expect_exit 2 "no arguments"

# A failing file does not stop the run.
run "${data}/good.js" "${data}/bad.js"
expect_exit 1 "good then bad"
[[ "$(last_line)" == "js_check: 2 scripts, 1 failed" ]] || fail "good then bad: summary"

if ((failures > 0)); then
    echo "${failures} case(s) failed"
    exit 1
fi
echo "all js_check cases passed"
