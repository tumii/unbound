#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# Shot B: the settings menu's graphics tab on its dim backdrop, at 1280x720 and 1920x1080. UNBOUND_CONFIG_DIR points at a fresh scratch
# directory so the menu's per-domain load/save-as combos are identical across machines
# (openConfigMenu lists that directory's files). Run `bazel build
# //tools/scene_viewer` first; this only runs the already-built binary (never builds it itself; run
# it outside the sandbox).
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/ui_b_config_menu}"
export UNBOUND_CONFIG_DIR
UNBOUND_CONFIG_DIR="$(mktemp -d)"
for size in 1280x720 1920x1080; do
    bazel-bin/tools/scene_viewer/scene_viewer \
        --out "${out}_${size}" \
        --hud default \
        --menu config \
        --menu-tab graphics \
        --size "$size" \
        --at 0
done
