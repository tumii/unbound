# The frame assembly's interim shape

Area: shell / frame assembly (phase 9 aggregate)
Where: src/unbound/shell/frame_assembly.hpp; src/unbound/app/main.cpp (HUD pieces still assembled there)

- [ ] (a) The plan's single `assembleFrame(state, in, shell, reload)` is `beginAssemblyFrame`, `updateHudPointer`, `endHudDrags`, `advanceSubTick`, `displayName`, `replayLabelFor`, `assembleFrame` and `buildAssembledScene` at their old points in the frame; the assembly still runs after the panels, so the plan's accepted shift (settings-menu edits shown one frame later) has not happened.
- [ ] (b) Still assembled in main: the match HUD view (banners and team colours from SDL-bound `render/visuals.hpp`), the K/M death prompt (SDL key labels, ImGui spawn-button rect), the hit marker (ImGui-bound tuning target), the chat overlay, the loadout-notice ageing. AC2 allows only `buildHudState`/`buildFrameScene`/`drawFrame` plus panels in main.
- [ ] (c) The death-zoom pose is computed in the assembly, while the plan has the cameras own every camera override (see 26-10-17-13).
- [ ] (d) `AssemblyContext` holds always-non-null inputs as raw pointers (`map`, `overview_terrain`, `overview_structures`, `flag_stands`, `match`).
- [ ] (e) `frame_assembly_test` gaps: spectator row order and follow mark, overview agents and frame, follow announcement, spawn-zone/marker/checkpoint/live-pick overlays, the 1 px display clamp; `buildAssembledScene` checks 2 of its 17 fields.
