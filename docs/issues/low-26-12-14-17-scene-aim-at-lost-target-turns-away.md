# A scripted agent whose aim_at target dies turns away and keeps firing

Area: tools
Where: `tools/scene_viewer/scene_script.hpp` `k_aim_at`/`k_aim_lead`

When the target of `aim_at`/`aim_lead` dies or leaves, the shooter turns (toward the camera in video 10) and keeps firing, landing rounds at its own feet (video 10 `c2_*` after the kill, `c3_disc_launcher_*` self-damage 1299–1549, `c3_thumper`; video 10 `c1c` camera swing). Capture spans are cut around it today.
Done when an agent whose aim target is gone holds its last aim (or stops firing, as the script chooses), shown on a rerun of `lines.sh` with full played spans.
