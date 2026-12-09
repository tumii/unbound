#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# High detail on the mannequin skeleton (artifacts expected) -- mannequin_a_lineup.sh with
# `--suit-model mesh`. Output: as mannequin_a_lineup.sh. Correct: the plate armour, helmet and pack
# of the mesh model on the slimmer mannequin frame; the jaw, yoke, pelvis, hands and ankles as plain
# undersuit mannequin shapes; the four glowing eye orbs on the helmet. Known and accepted: plates
# standing off or sinking into the limbs, a helmet larger than the mannequin's head. Wrong: missing
# parts, parts at the origin. Run `bazel build //tools/scene_viewer` first; this only runs the
# already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="/tmp/unbound_sv/mannequin/mannequin_f_mesh_mode"
if [[ $# -gt 0 && "$1" != --* ]]; then
    out="${1:-$out}"
    shift
fi
tools/scene_viewer/scenes/mannequin_a_lineup.sh "$out" --suit-model mesh "$@"
