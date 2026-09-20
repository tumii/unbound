#!/usr/bin/env bash
# PLAN-night2-color-redesign: every drawn k_grenade projectile (body, trail, explosion flash)
# takes its payload's hue instead of a flat orange. The ego (heavy, team 1) fires a launcher round
# (kinetic, orange -- night1 made every fired grenade round kinetic) at 100ms; agent 1 throws an
# impact/kinetic grenade (orange), agent 2 an impact/shock grenade (cyan) -- both held past their
# own arm spinup (throw_hold:600) so they leave the hand at 0ms. side, distance 9000, --at
# 150,700,740,800 (art-critic fix round 1: `--camera back` hides the thrown/fired grenades behind
# the ego's own body, so both variants now use side, only the frame size differs): 150ms, the
# fired launcher round in flight (orange); 700/740/800ms, the two thrown grenades in flight and
# their explosions (kinetic orange, shock cyan) close enough together in time to land in the same
# handful of frames. Wrong: any grenade body/trail/blast reading the old flat orange regardless of
# payload; the shock grenade/blast not reading cyan; the kinetic grenade/blast not reading orange.
# Run `bazel build //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/color_b_grenade_payloads}"
V=bazel-bin/tools/scene_viewer/scene_viewer

for cs in "side 1280x720" "side 1920x1080"; do
    set -- $cs
    "$V" \
        --out "$out/$1_$2" \
        --hud default --match \
        --suit heavy --ego-team 1 \
        --weapons melee,pistol,chaingun_s,disc_launcher_m,grenade_launcher_l \
        --agent "suit=light,team=1,x=-3000,grenade=impact:kinetic" \
        --agent "suit=light,team=1,x=3000,grenade=impact:shock" \
        --camera "$1" \
        --distance 9000 \
        --size "$2" \
        --do "0:switch:4@0,0:fire@100,0:throw_hold:600@0,1:throw_hold:600@0,2:throw_hold:600@0" \
        --at 150,700,740,800
done
