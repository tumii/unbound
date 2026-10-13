#!/usr/bin/env bash
# ISSUE 26-10-13-01 Carrier-pair scene scripts do not show the poses they name
# The carrier pairs at rest and folded, 1280x720: every suit with its fullest hand-held loadout
# (the small gun in slot 1, the largest small and medium guns), first settled on the melee slot
# (no switch, shot at 100: both members of every pair hold their stowed gun at its two ends), then
# with slot 1 drawn (switch at 0, shot at 300: the small pair folded into a flat stack on the pack's
# side), from the back and the side, mid detail (--suit-model body) and once more in mesh mode.
# Output: <out>/<model>/<suit>_<phase>/<camera>/.
# Correct: thin flat links from the pack's side edges, the small pair below the medium pair, each
# stowed gun held at both ends; drawn, the small pair a flat stack beside the pack.
# Wrong: links through the pack, the orbs, the utility arm or each other; a gun held at one end.
# Run `bazel build //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-generated/sv/carrier-pairs/pairs_a_rest_fold}"
shift || true
V=bazel-bin/tools/scene_viewer/scene_viewer

loadout() {
    case "$1" in
        light) echo "melee,disc_launcher_s,pistol,none,none,railgun" ;;
        medium) echo "melee,disc_launcher_s,disc_launcher_m,pistol,none,railgun" ;;
        heavy) echo "melee,disc_launcher_s,disc_launcher_m,pistol,mortar,railgun" ;;
    esac
}

for model in body mesh; do
    for suit in light medium heavy; do
        for camera in back side; do
            "$V" --out "$out/$model/${suit}_rest/$camera" --suit "$suit" --suit-model "$model" \
                --weapons "$(loadout "$suit")" --camera "$camera" --at 100 --size 1280x720 "$@"
            "$V" --out "$out/$model/${suit}_folded/$camera" --suit "$suit" --suit-model "$model" \
                --weapons "$(loadout "$suit")" --camera "$camera" --do "switch:1@0" --at 300 \
                --size 1280x720 "$@"
        done
    done
done
