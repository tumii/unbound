# `anatomy_b_heads.sh` frames the pelvis, not the head

Area: tools, scene viewer
Where: `tools/scene_viewer/scenes/anatomy_b_heads.sh`

`--camera front|side` orbits the capsule centre, so at 1.5 m the head is out of frame on the medium and the heavy. `faction_b_heads.sh` shows the fix: a free body-frame camera at head height.

Done when the script shows every head.
