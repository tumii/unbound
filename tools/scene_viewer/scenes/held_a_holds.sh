#!/usr/bin/env bash
# The settled hand-held holds per suit, mid detail (--suit-model body), 1280x720: the pistol, the
# largest small gun (impaler S) and, on the medium and the heavy, the largest medium gun (impaler
# M), each alone in slot 1 (switch to slot 1 at 0), looking to pitch <p> at 0 and shot at 300, for
# <p> in -89, -45, 0, 45, 89, from the side and the front; once more at pitch 0 with the wrist laser
# on (--laser). Output: <out>/<suit>/<gun>/pitch<p>[_laser]/<camera>/.
# Correct: below the exemption pitch the right hand on the grip with the arm bent, never locked
# straight; from it up (40 / 60 / 55 degrees on the light / medium / heavy) the right hand may ease
# off the grip toward its resting pose, by design; the left hand
# steadies under the fore-end only inside the gun's steady interval (k_steady_pitch_intervals) and
# otherwise rests at the side; no forearm through the gun, the chest or the other arm; with the
# laser the left arm points along the aim.
# Wrong: the right hand off the grip below the exemption pitch; a forearm through the gun or the
# helmet; an elbow bent backwards; the left hand half inside the gun.
# Run `bazel build //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-generated/sv/held-arm-reach/held_a_holds}"
shift || true
V=bazel-bin/tools/scene_viewer/scene_viewer

guns() {
    case "$1" in
        light) echo "pistol impaler_s" ;;
        *) echo "pistol impaler_s impaler_m" ;;
    esac
}

for suit in light medium heavy; do
    for gun in $(guns "$suit"); do
        for pitch in -89 -45 0 45 89; do
            for camera in side front; do
                "$V" --out "$out/$suit/$gun/pitch$pitch/$camera" --suit "$suit" \
                    --suit-model body --weapons "melee,$gun" --camera "$camera" \
                    --do "switch:1@0,look:0,$pitch@0" --at 300 --size 1280x720 "$@"
            done
        done
        for camera in side front; do
            "$V" --out "$out/$suit/$gun/pitch0_laser/$camera" --suit "$suit" \
                --suit-model body --weapons "melee,$gun" --camera "$camera" --laser \
                --do "switch:1@0,look:0,0@0" --at 300 --size 1280x720 "$@"
        done
    done
done
