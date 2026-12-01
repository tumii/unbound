#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# Selects a C/C++ compiler for the unbound Bazel build and writes the choice
# to .bazelrc.local (git-ignored, try-import'd by .bazelrc).
#
# Preference order:
#   1. clang-21  -- the project's reference toolchain. clang-22 has an open
#      regression breaking mp-units (llvm/llvm-project#175831), so it is
#      deliberately skipped; only an explicitly-numbered clang-22+ that a
#      user points at via CC would be used.
#   2. any older numbered clang (21 -> 17), newest first.
#   3. the plain `clang` / `cc` on PATH, as a last resort.
#
# Run once after cloning on machines that don't have clang-21 at the
# default Arch path baked into .bazelrc:
#     ./tools/toolchain/select-compiler.sh
set -euo pipefail

# Move to the repo root (this script lives in tools/toolchain/).
cd "$(dirname "$0")/../.."

# Absolute paths checked first (distro-specific layouts), then PATH names.
abs_candidates=(
  /usr/lib/llvm21/bin/clang-21   # Arch/Manjaro `extra` llvm21 package
  /usr/lib/llvm-21/bin/clang     # Debian/Ubuntu llvm-21 apt package
)
name_candidates=(
  clang-21
  clang-20 clang-19 clang-18 clang-17
  clang cc
)

cc=""
for c in "${abs_candidates[@]}"; do
  if [[ -x "$c" ]]; then
    cc="$c"
    break
  fi
done
if [[ -z "$cc" ]]; then
  for c in "${name_candidates[@]}"; do
    if p="$(command -v "$c" 2>/dev/null)"; then
      cc="$p"
      break
    fi
  done
fi

if [[ -z "$cc" ]]; then
  echo "select-compiler: no clang or cc found on this system" >&2
  exit 1
fi

echo "build --repo_env=CC=$cc" > .bazelrc.local
echo "select-compiler: using $cc"
echo "select-compiler: wrote .bazelrc.local (overrides the default in .bazelrc)"
