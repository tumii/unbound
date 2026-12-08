# CTF overtime: browser server-tab row and scene-viewer overtime unchecked

Area: server/modes
Where: the config page's server tab (`ctf_overtime_min` row, `config/game_config.hpp`); `tools/scene_viewer` `--match`

No test asserts the browser server tab's `ctf_overtime_min` row, and the scene viewer's `--match` has no overtime field, so the overtime score row cannot be photographed.
Done when a test asserts the server-tab row and the scene viewer can show a match in overtime.
