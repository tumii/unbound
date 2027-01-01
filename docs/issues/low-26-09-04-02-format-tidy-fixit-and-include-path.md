# Fix clang-tidy fix-it naming and mp-units include path

Area: build/hygiene
Where: tools/format_and_tidy.sh; tools/gen_compile_commands.py; `unbound/common/units.hpp`

Done when `tools/format_and_tidy.sh` reports no missing mp-units or ImGui header.

- [ ] (b) The pre-commit clang-tidy reports "'mp-units/framework.h' file not found" for `unbound/common/units.hpp` (also for `src/unbound/testing/snapshot_receiver.hpp`, `src/unbound/testing/launch_relative.hpp` and `tests/stress/stress_client.cpp`) (no compile-db flags for it: `compile_commands.json` has no entry for any `.hpp`; non-blocking). Likewise "'imgui_impl_sdl3.h' file not found" for files that include the ImGui SDL3 backend directly or through a header (`app/main.cpp`, `render/renderer2d_impl.cpp`, `tools/scene_viewer/scene_viewer.cpp` among them). Done when both include paths reach tidy and the reports disappear.
- [ ] (c) The pre-commit clang-tidy reports "'imgui_impl_sdl3.h' file not found" for `src/unbound/app/main.cpp` (`compile_commands.json` lacks the ImGui backend include path). The error stops the pass, so `main.cpp` gets no lint results at all.
- [ ] (d) In a fresh worktree clang-tidy finds no `SDL3/SDL.h` until Bazel has built SDL3 (`bazel-out/.../third_party/sdl3/sdl3_linux/include`). One file it cannot parse makes it withhold the fixes of the whole commit, and the hook passes (`|| true`), so the commit looks linted. Done when the hook names the files it could not check.
