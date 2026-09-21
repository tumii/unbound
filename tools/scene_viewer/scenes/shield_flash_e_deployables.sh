#!/usr/bin/env bash
# PLAN-night9-shield-flash's "deployables unchanged" acceptance criterion: the plan's scope is
# suits only -- a deployable's own shield shell must keep its old always-on-while-holding,
# blinking-while-regenerating look. --deployables places a protector turret (full shield, never
# damaged, so shieldRegenerating is false the whole scene) and a mine near the agent; neither is
# ever stepped through stepWorld, so nothing here changes across ticks on its own. 200/1500/3000ms:
# the protector's blue shield shell must be there and look identical in shape/alpha at all three
# times (SOLID, since it is always at max shield and never damaged) -- unlike a suit's own shell
# (shield_flash_a/b/c/d.sh), which would have faded to nothing well before 1500ms. Wrong: the
# protector's shell fading, flashing, or disappearing at any of the three sampled times; no shell
# at all. Run `bazel build //tools/scene_viewer` first; this only runs the already-built binary
# (never builds it itself -- see STATUS.md "Scene viewer" for why it must run outside the sandbox).
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/shield_flash_e_deployables}"
bazel-bin/tools/scene_viewer/scene_viewer \
    --out "$out" \
    --suit light --ego-team 1 \
    --deployables \
    --camera side \
    --distance 6000 \
    --size 1280x720 \
    --at 200,1500,3000
