# Scene viewer cannot show the Profile window or a chosen Player Debug tab

Area: tools, HUD
Where: `tools/scene_viewer/scene_script.hpp` (`debug_panel`), `tools/scene_viewer/scene_viewer.cpp`; `render/hud.hpp` `drawProfilePanel`, `drawPlayerDebugPanel`

`--debug-panel` opens Player Debug on its first tab and the viewer never sets `HudState::main_profile` or `session_profile`, so neither the Timing tab nor the F3 "Profile" window (drawn only with a non-null profile) can be photographed; both are checked only by a human (PLAYTEST P-PERF). Done when a scene can pick the debug tab and feed a canned live profile (e.g. from a `ThreadProfile` filled by the scene's own run) so the art critic sees both.
