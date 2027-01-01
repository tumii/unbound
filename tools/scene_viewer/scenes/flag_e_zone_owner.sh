#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# A side base's flag on its stand 6 m ahead of a team-1 ego on the flat map, per owner: nobody
# (owner_0), the ego's team (owner_1) and the enemy (owner_2), in third person (3d) and in the 2D
# view (2d). In owner_1_taken a team-2 agent stands within the grab radius, takes the ego team's
# flag on the first tick and carries it.
# Output: <out>/<3d|2d>/owner_<t>/ and <out>/3d/owner_1_taken/.
# Correct: the flag is the MERC model (hexagonal pole and bar, a ball at the T) in every shot;
# its pole, glowing marks and cloth, its compass mark and its marker take MERC's colours for
# owner_0, team 1's for owner_1 and team 2's for owner_2. owner_0 and owner_2 show a CAPTURE marker,
# owner_1 none, owner_1_taken a RETURN marker in team 1's effect colour on the carried flag. In 2D
# the cloth's patch takes the owner's effect colour; that view has neither compass nor marker.
# Wrong: a CORE or DEEP flag model; MERC's colours on an owned flag; a mark, cloth or marker in
# another team's colour than the rest. Extra arguments after the output directory go to the scene
# viewer. Run `bazel build //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="/tmp/unbound_sv/flag_e_zone_owner"
if [[ $# -gt 0 && "$1" != --* ]]; then
    out="$1"
    shift
fi

shot() {
    local name="$1" owner="$2"
    shift 2
    bazel-bin/tools/scene_viewer/scene_viewer \
        --out "$out/$name" \
        --map flat \
        --spawn-xy 0,0 \
        --suit medium \
        --ego-team 1 \
        --hud default \
        --flag-ahead 6000 \
        --zone-owner "$owner" \
        --size 1280x720 \
        --at 300 \
        "$@"
}

for owner in 0 1 2; do
    shot "3d/owner_$owner" "$owner" --camera third "$@"
    shot "2d/owner_$owner" "$owner" --backend 2d "$@"
done
shot 3d/owner_1_taken 1 --camera third \
    --agent suit=medium,arm=grenade,team=2,x=6000,y=1000 "$@"
