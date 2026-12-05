#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# Formats and lints C++ files with clang-format/clang-tidy, then
# re-stages any files clang-tidy --fix modified. Run with explicit file
# paths for an ad-hoc pass, or with no arguments to operate on whatever
# is currently staged (the mode the pre-commit hook uses -- see
# install_git_hooks.sh).
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

if [ "$#" -gt 0 ]; then
    files=("$@")
else
    mapfile -t files < <(git diff --cached --name-only --diff-filter=ACMR -- '*.cpp' '*.hpp' '*.cc' '*.h')
fi

# Vendored single-header libraries under third_party/stb (stb_image.h,
# stb_image_write.h, ...) are kept byte-identical to upstream; clang-format's
# style disagrees with upstream's own formatting, so both the header and its
# reformatting are excluded here rather than ever being rewritten.
filtered=()
for f in "${files[@]}"; do
    case "$f" in
        third_party/stb/stb_image*.h) continue ;;
    esac
    filtered+=("$f")
done
files=("${filtered[@]}")

if [ "${#files[@]}" -eq 0 ]; then
    exit 0
fi

clang-format -i "${files[@]}"

python3 tools/gen_compile_commands.py >/dev/null
# Non-fatal: a file clang-tidy can't find compile flags for (e.g. just
# added and not yet in compile_commands.json) shouldn't block the
# commit, just skip auto-fixing that file.
# ISSUE 26-09-04-02 Fix clang-tidy fix-it naming and mp-units include path
clang-tidy -p . --config-file=.clang-tidy --fix "${files[@]}" || true

if [ "$#" -eq 0 ]; then
    git add "${files[@]}"
fi
