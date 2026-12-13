#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# Builds the footage of advent video 08 point 4 (the grapple arm: wind up, fire on release, visual
# guidance, tap to sever): two scene_replay scenes in ctf on ubd_tutorial and two captures under
# generated/advent/08/.
# - s4: a light on pillar D holds the arm key aimed 4 degrees beside the leg-E orb (the aim help shows
#   the red X), turns onto the orb (the aim help shows the orb) and releases. The hook attaches and the
#   light swings north; a second tap cuts the rope at the swing's peak and the light lands on the
#   East roof.
# - s4_miss: a check scene only; the same pose and cast as s4's first aim, which does not attach.
#
# All scenes and checks run before the first capture: each scene's trace must hold the listed lines.
# A moved scene stops the script with "grapple: scene <name>: expected '<line>'" or
# "grapple: scene s4_miss: last line is not '<line>'".
#
# The captures: c4_pov (keys HUD) and c4_tp (no HUD), both 1536x1080 under the default bindings.
# With GRAPPLE_CHECKS_ONLY=1 the script stops after the checks and captures nothing.
# SCENES.md lists the scenes, checks, captures and their measured lengths. Each capture opens a hidden
# window and needs a display. Everything is written under generated/advent/08/ of the checkout this
# runs in.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"
source tools/capture/advent/08/scene_lib.sh
scene08_setup grapple
scene08_map=ubd_tutorial

scene08_run s4 --mode ctf --suit light --arm-item grapple --spawn-xy 158000,-70000 --until 8000 \
    --do look:102.28,49.46@0 --do throw_hold:1800@200 --do look:98.28,49.46@1100 \
    --do move:f:3000@2800 --do throw_hold:150@4900

scene08_run s4_miss --mode ctf --suit light --arm-item grapple --spawn-xy 158000,-70000 --until 3000 \
    --do look:102.28,49.46@0 --do throw_hold:150@200

scene08_expect_trace s4 "agent 0 1 147429 -5246 36000 0 0 39 496 500 1000 2 disc_launcher_s 2 grapple 0 0 0 0 0 0 0"

miss_line="agent 0 1 158000 -70000 36000 0 0 0 500 500 1000 2 disc_launcher_s 2 grapple 0 0 0 0 0 0 0"
if [[ "$(grep '^agent 0 ' "$scene08_out/s4_miss.trace" | tail -n 1)" != "$miss_line" ]]; then
    echo "grapple: scene s4_miss: last line is not '$miss_line'" >&2
    exit 1
fi
echo "grapple: all checks pass"

if [[ "${GRAPPLE_CHECKS_ONLY:-0}" == 1 ]]; then
    exit 0
fi

scene08_capture c4_pov s4 s4_pov 0 5950 keys 1536x1080 config
scene08_capture c4_tp s4 s4_tp 1500 7000 no 1536x1080 config
