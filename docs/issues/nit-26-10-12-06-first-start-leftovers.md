# First-start setup leftovers

Area: serve, config, render
Where: src/unbound/serve/config_server.cpp (setup writes); src/unbound/serve/first_start.hpp; src/unbound/render/BUILD.bazel (`hud_layout_test`)

- [ ] (c) `render:hud_layout_test` reads `configs/default.hud.cfg` and depends on `//src/unbound/config`, so editing the shipped HUD file can fail a render unit test. Decided: move the shipped-file checks into a config- or configs-side test target.
