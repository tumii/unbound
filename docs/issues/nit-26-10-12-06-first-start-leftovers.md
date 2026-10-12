# First-start setup leftovers

Area: serve, config, render
Where: src/unbound/serve/config_server.cpp (setup writes); src/unbound/serve/first_start.hpp; src/unbound/render/BUILD.bazel (`hud_layout_test`)

- [ ] (a) A wizard-written domain file is a full re-serialization: it gains a header comment and drops the template's comment lines (the `default.hud.cfg` trailer naming issue 26-09-30-26 disappears from personal copies).
- [ ] (b) `k_setup_{min,max}_{width,height}` are public in `first_start.hpp`; the plan placed them file-local. Keep or fold back.
- [ ] (c) `render:hud_layout_test` reads `configs/default.hud.cfg` and depends on `//src/unbound/config`, so editing the shipped HUD file can fail a render unit test.
