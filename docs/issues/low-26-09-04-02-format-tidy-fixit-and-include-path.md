# Fix clang-tidy fix-it naming and mp-units include path

Area: build/hygiene
Where: tools/format_and_tidy.sh; .clang-tidy; docs/GUIDELINES.md; `unbound/common/units.hpp`, tools/format_and_tidy.sh

Done when `tools/format_and_tidy.sh` neither emits `k_k_n`/shadowing renames nor reports a missing mp-units header.

- [ ] (a) The readability-identifier-naming fix-it splits a `kCamelCase` local like `kN` into `k_n` then prepends `k_`, giving `k_k_n`. Write `k_snake_case` names directly; add that line to GUIDELINES (developer-owned wording). Also, the fix-it renamed a lambda-local `static const page` to `k_page`, shadowing the file-scope `k_page` it was initialised from (UB); any nested constant promoted to `k_<name>` can shadow a file-scope one, and `-Wshadow` is not in the tidy set. Consider adding `-Wshadow`. Decided: add a GUIDELINES line to write `k_snake_case` constants directly (drafted wording, the developer edits it) and enable `-Wshadow` in the tidy set.
- [ ] (b) The pre-commit clang-tidy reports "'mp-units/framework.h' file not found" for `unbound/common/units.hpp` (also for `src/unbound/testing/snapshot_receiver.hpp` and `tests/stress/stress_client.cpp`) (no compile-db flags for it; non-blocking). Likewise "'imgui_impl_sdl3.h' file not found" for files that include the ImGui SDL3 backend directly or through a header (`app/main.cpp`, `render/renderer2d_impl.cpp`, `tools/scene_viewer/scene_viewer.cpp` among them). Done when both include paths reach tidy and the reports disappear.
