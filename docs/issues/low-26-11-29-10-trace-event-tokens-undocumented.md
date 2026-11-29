# Scene trace event lines: tokens and fields not documented

Area: tools/scene_viewer
Where: `tools/scene_viewer/scene_runner.hpp` (`appendTrace`)

`appendTrace`'s Doxygen names the order of the event lines (damage, deaths, fires, ...) but spells out only the buckler_block line. The token and field order of every other event line (for example `event death <killer> <victim>`) are undocumented, so tests of `tools/scene_replay` pin them from the plan instead of from the header.

Done when `appendTrace` documents every event line's token and fields.
