#!/usr/bin/env bash
# A single F tap (throw@200, a one-tick press then release: the grapple fires on release with no
# spin-up) at a 2m-cube box 5m straight ahead (--box 5000, the agent's default view_yaw-0 facing)
# draws a bright pink line from the arm's hand to the box's near face and keeps it there -- a
# k_world tether, not a timed dummy line -- until a second F tap (throw@2000) cuts it. Shot from a
# fixed side orbit (--camera side/--distance 12000, not the mouselook third-person camera) so the
# cord's own angle and endpoint read clearly in profile: the camera's ~44 degree horizontal half-FOV
# would not frame a --box 10000 at --distance 8000 (atan(10/8) = 51.3 degrees), while --box 5000 at
# 12m needs only ~23 degrees, so both the box and the cord's own endpoint on its face are in frame.
# 150ms: idle, before the tap. The tap launches the hook once the charge reaches the spin-up; the
# hook then flies a slight arc and holds on the box's face after a few ticks (4 m at about 80 m/s),
# so the line is seen growing from the hand to the face before it holds. Once attached it stays
# until cut (a k_world hook does not count down), and the pre-tensioned rope pulls the agent toward
# the box. 2000ms: the cut tap (throw_held is a
# level, so this same tick's press consumes the cut -- see step()'s cut rule). 2050ms: cord gone.
# Wrong: no box at all in frame, the line ending short of or past the box's face, ending in mid-air
# instead of on it, gone already before 2000ms, still visible at 2050ms, or never appearing at all.
# Run `bazel build //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/arm_d_grapple_line}"
bazel-bin/tools/scene_viewer/scene_viewer \
    --out "$out" \
    --suit light \
    --arm-item grapple \
    --box 5000 \
    --camera side \
    --distance 12000 \
    --size 1280x720 \
    --do throw@200,throw@2000 \
    --at 150,220,500,900,1300,1990,2050
