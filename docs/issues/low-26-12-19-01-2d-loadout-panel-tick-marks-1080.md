# 2D backend: stray tick marks in the loadout panel at 1920x1080

Severity: low (visual artifact, menu, 2D backend only)

Observed (art critic, scene viewer, `--backend 2d --size 1920x1080`, `--menu map-select --funnel-stage loadout`, map `ubd_drop`): small tick marks just right of the number boxes on loadout rows 2 to 9, and a faint dotted line under the panel border below EDIT LOADOUTS. The 3D backend at 1920x1080 and the 2D backend at 1280x720 do not show them. Script: `generated/sv/own-team-spawn-zones/shots.sh` (`loadout_2d_1080`).

The Tab scoreboard shows the same: a faint dotted line along its lower edge and stray dots in the key boxes (`tools/scene_viewer/scenes/match_d_scoreboard_spectators.sh <out> --backend 2d`, 1920x1080).

Likely in the 2D backend's ImGui draw path at the larger size (`render/renderer.cpp`); the panel itself is `app/shell_panels.cpp` (`drawFunnelColumn`). Not confirmed on a build before the spawn-zone change, but that change touches no menu code.

Done when the 2D loadout panel at 1920x1080 shows no marks the 3D backend does not.
