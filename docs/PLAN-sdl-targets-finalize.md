# Plan — Finalize the SDL-dependent targets

Status: **Phase 0/1/3 remaining**. Owner: _next worker_. Phases 2, 4, and 5
are done (this machine has SDL3 + glslc installed, so they could be
link-checked); their outcomes live in [STATUS.md](STATUS.md) and
[ISSUES.md](ISSUES.md) now, not here.

This plan finishes the architecture refactor for the parts that could **not**
be compiled in the Ubuntu dev container, because SDL3 (and the `glslc` shader
compiler) are not installed there.

Everything here must end **green** with `bazel test //...` on a machine (or
container) where the SDL/shader toolchain is available — ideally made hermetic
in Phase 0 so *no* machine setup is needed.

---

## Already done (do not redo)

- `physics` split into [`:types`](../src/fpsz/physics/BUILD.bazel) (data /
  interface headers, deps `core` + `world`) and `:sim` (the 8 `.cpp` kernel,
  deps `:types`). `:physics` is a back-compat **alias → `:sim`**.
- Logic-layer consumers repointed to the minimal target (`:types` for
  data-only, `:sim` for kernel users). Verified with `bazel test` on the
  SDL-free packages.
- [`render_api`](../src/fpsz/render_api/BUILD.bazel) package created: the
  SDL-free **view contract** (`view_state.hpp`: `AppMode`,
  `PhysicsTickTiming`, `NetworkPing`, `HudState`). `app:session` and the whole
  sim/session layer now depend on this instead of the concrete `render`
  package, and build SDL-free.
- Orphan `src/fpsz/util` removed.
- Dependency-graph generator committed at
  [`scripts/dependency-graph.sh`](../scripts/dependency-graph.sh) (writes its
  artifacts to the git-ignored `generated/` directory).
- **Physics split finished on the SDL targets** (`render`, `input`, and the
  `app` HUD/suit/entity/view targets tightened to `:types`; `render` and
  `audio:sound` stayed on `:sim` — see STATUS.md for why). All previously-SDL-
  gated targets build and link on this machine.
- **`layering_check` prep**: every `cc_test` including `gtest/gtest.h` now
  declares `@googletest//:gtest`. The feature itself is still off in
  `.bazelrc` — blocked on `fmt`'s own module layering (ISSUES.md "Hygiene").

### Targets still gated on the SDL toolchain (Phase 0/1 only — build fine here)
`//src/fpsz/render`, `//src/fpsz/render3d/...`, `//src/fpsz/input`,
`//src/fpsz/audio:sound_player`, and everything under `//src/fpsz/app` except
`:session` / `:session_test` still need SDL3 + `glslc` installed on the build
machine; Phase 0 below makes that hermetic.

---

## Phase 0 — Make the SDL + shader toolchain hermetic (prerequisite)

Goal: `bazel build //...` works on a clean checkout with **no** system
packages installed, the same way `imgui` and `mp-units` already do.

### 0a. SDL3 as a Bazel module from source
Today [`third_party/sdl3/BUILD.bazel`](../third_party/sdl3/BUILD.bazel) is a
stub that just links the **system** `-lSDL3` and relies on system headers.
Replace that with a fetched-from-source SDL3, mirroring the existing
`http_archive` overlays in [`MODULE.bazel`](../MODULE.bazel).

Recommended approach:
- Add an `http_archive` for the SDL3 release tarball
  (`https://github.com/libsdl-org/SDL/releases/...`, pin `sha256` +
  `strip_prefix`).
- SDL ships CMake, not Bazel. Two options:
  1. **`rules_foreign_cc` + `cmake`** (robust, least maintenance) — add
     `bazel_dep(name = "rules_foreign_cc", ...)`, wrap SDL's CMake build,
     expose a `cc_library` with the headers + built archive.
  2. A hand-written `BUILD.sdl3.bazel` overlay compiling the SDL sources
     (higher maintenance; only if `rules_foreign_cc` is unacceptable).
- **Keep the label `//third_party/sdl3` working**: make it an `alias` to the
  new module target so none of the existing `deps = ["//third_party/sdl3"]`
  (in `render`, `render3d`, `input`, `audio:sound_player`, `app`, and the
  `imgui` SDL backends at `@@//third_party/sdl3`) need to change.

Acceptance: `bazel build //third_party/sdl3` succeeds with SDL uninstalled;
a trivial `#include <SDL3/SDL.h>` TU compiles and links.

### 0b. Hermetic `glslc` for the shader rule
[`tools/shaders/shader.bzl`](../tools/shaders/shader.bzl)'s `glsl_shader`
genrule calls `glslc` from `$PATH`. Make it hermetic:
- Fetch a pinned `glslc` (shaderc release, or the Vulkan SDK's binary) via
  `http_archive` and reference it as the genrule `tool`, instead of PATH.
- Or register a proper toolchain if you want cross-platform selection.

Acceptance: `bazel build //src/fpsz/render3d:terrain_vert` emits SPIR-V with
`glslc` **not** on `$PATH`.

> If hermeticity is deferred, the fallback is documenting the system installs
> (`libsdl3-dev` from source + `shaderc`/Vulkan SDK) in `docs/STATUS.md` and
> gating these targets behind a `--define` — but hermetic is strongly
> preferred so CI and every dev/agent get an identical build.

---

## Phase 1 — Get the SDL targets compiling again

With Phase 0 in place, build the previously-ungated targets and fix fallout:
```
bazel build //src/fpsz/render/... //src/fpsz/render3d/... \
            //src/fpsz/input/... //src/fpsz/audio:sound_player //src/fpsz/app/...
```
Expected fixups are minor (these compiled before the refactor): the only
structural change that touched them is the `render_api` extraction — verify
`render/hud.hpp` consumers still resolve `HudState`/`AppMode`/etc. (they now
come transitively via `render_api`).

Acceptance: `bazel build //...` and `bazel test //...` are green
(`--test_tag_filters=-requires-network` in a sandbox without networking).

---

## Phase 3 — Complete the `render_api` abstract seam (make `app:main` renderer-agnostic)

Today [`app:main`](../src/fpsz/app/BUILD.bazel) hard-wires **both** the 2D
`render` and the 3D `render3d` (+ its seven sub-passes). Turn `render_api`
into a real behavioural seam so `main` depends on the *interface*, and the
concrete backend is a build-time choice.

1. In `render_api`, add an abstract `Renderer` interface (SDL-free header)
   expressed purely in terms of `view_state.hpp` + `physics:types` + `world`:
   frame lifecycle (`beginFrame`/`drawWorld`/`drawHud`/`present`),
   `onResize`, camera hand-off, spawn-picker view. Derive the exact surface
   from what `main.cpp`'s render loop calls today.
2. Make `render` (2D) and `render3d` each provide an implementation
   (`create2dRenderer()` / `create3dRenderer()` returning
   `std::unique_ptr<Renderer>`).
3. Introduce a `config_setting` + `select()` (e.g.
   `--//src/fpsz/render_api:backend=2d|3d`) so `app:main` links exactly one
   backend through the interface, instead of both concretes.

Acceptance:
- `app:main` `deps` no longer name concrete renderer internals — only
  `render_api` + the selected backend via `select()`.
- `bazel build //src/fpsz/app:main --//src/fpsz/render_api:backend=2d` and
  `...=3d` both succeed.
- Deleting/replacing one renderer package does not break compilation of the
  other backend path — the "rendering is replaceable" invariant is enforced
  by the build graph.

---

## Remaining cleanup (once Phase 0/1/3 land)

- Regenerate the graph: `./scripts/dependency-graph.sh` (writes
  `generated/packages.dot` + `generated/packages.svg`; both are git-ignored).
- Turning on `layering_check` (`.bazelrc`) is blocked on `fmt`'s own module
  layering — see ISSUES.md "Hygiene". Retry once that's fixed.
- Consider dropping the `//src/fpsz/physics` **alias** once
  `bazel query 'rdeps(//..., //src/fpsz/physics)'` shows no remaining users —
  forcing every consumer to name `:types` or `:sim` explicitly. (Optional; the
  alias is otherwise a harmless convenience.)

---

## Validation checklist (run at the end)

```sh
# 1. Everything builds hermetically, no system SDL / glslc:
bazel build //...

# 2. All tests pass (drop the network filter if the runner has loopback):
bazel test //... --test_tag_filters=-requires-network

# 3. Both renderer backends link through the interface:
bazel build //src/fpsz/app:main --//src/fpsz/render_api:backend=2d
bazel build //src/fpsz/app:main --//src/fpsz/render_api:backend=3d
```

## Notes / gotchas
- `collision_performance_test` is a wall-clock timing probe (O(n^2) sweep,
  ~10 ms budget) — it can flake under load and is **not** a correctness
  signal. Don't chase it.
- The dev container's zsh does **not** word-split unquoted `$var`; the graph
  script already uses `while read` loops — keep that pattern if you extend it.
- Building SDL3 from source is the long pole; cache it (`--disk_cache`) so CI
  and local rebuilds stay fast.
