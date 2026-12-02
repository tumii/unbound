#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# One-time setup: symlinks tools/hooks/* into .git/hooks/, since
# .git/hooks isn't itself version-controlled. Re-run after adding a new
# hook file.
set -euo pipefail
repo_root="$(git rev-parse --show-toplevel)"
cd "$repo_root"

for hook in tools/hooks/*; do
    name="$(basename "$hook")"
    ln -sf "../../$hook" ".git/hooks/$name"
    chmod +x "$hook"
    echo "installed $name hook"
done
