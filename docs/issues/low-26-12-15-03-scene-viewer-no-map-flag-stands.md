# Scene viewer cannot show a map's flag stands

Area: tools (scene viewer), shell
Where: `src/unbound/shell/frame_scene.cpp` (`standsWithFlags`), `tools/scene_viewer/`

`standsWithFlags` drops every map stand that has no flag in the world, and the scene viewer seeds no map flags, so no scene batch shows where a map's flags stand.
A map plan that moves a flag (for example onto an exact floor) cannot be judged in pictures; only `ClassicFlagReachTest` and a playtest check it.

Done when a scene viewer run can show a map's own flags or bare stands (a flag-seeding option or a draw-bare-stands switch).
