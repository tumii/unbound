# First-start setup leftovers

Area: serve, config, render
Where: src/unbound/serve/config_server.cpp (`activePlayerSet`); src/unbound/serve/first_start.hpp; src/unbound/config/player_set_test.cc, src/unbound/serve/first_start_test.cc, src/unbound/serve/config_server_test.cc; src/unbound/render/BUILD.bazel (`hud_layout_test`)

- [ ] (a) `activePlayerSet` accepts a valid non-protected slug whose `player.cfg` is missing: the nameplate shows "no player" while `/setup/display`, `/setup/keys` and `/setup/finish` still write graphics, hud or player files for it. Use `isKnownPlayer` there too.
- [ ] (b) Comment lines inside test bodies ("A directory in active.cfg's place cannot be written, even by root.") in the unwritable-file tests of the three test files; `SimplifiedAppliesExactlyTheListedOverrides` aliases `out` by reference under the name `out_with_overrides_undone`.
- [ ] (c) A wizard-written domain file is a full re-serialization: it gains a header comment and drops the template's comment lines (the `default.hud.cfg` trailer naming issue 26-09-30-26 disappears from personal copies).
- [ ] (d) `k_setup_{min,max}_{width,height}` are public in `first_start.hpp`; the plan placed them file-local. Keep or fold back.
- [ ] (e) `render:hud_layout_test` reads `configs/default.hud.cfg` and depends on `//src/unbound/config`, so editing the shipped HUD file can fail a render unit test.
