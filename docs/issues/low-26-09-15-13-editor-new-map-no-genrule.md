# Map created in the editor cannot be baked until BUILD edited by hand

Area: tools
Where: maps/BUILD.bazel, maps/tools/map_editor_server.py

A map created with New in the browser editor and saved gets its `maps/<name>_source/` but no genrule, so Bake fails with Bazel's 'no such target'. Registering it is a manual `maps/BUILD.bazel` edit. Add a glob-driven `maps_sources()` macro so new sources are picked up. Done when New, Save, Bake works without a manual BUILD edit.
