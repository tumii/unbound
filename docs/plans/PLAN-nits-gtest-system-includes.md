# PLAN-nits-gtest-system-includes: external headers are system headers, so gtest stops warning

Status: ready
Pair: low (one `.bazelrc` line plus its comment; the flag was probed; no code, sim, wire or threading change)
Backlog source: docs/backlog/some-additional-nits.md:
> * build system: see to it that gtest is included as system library (should suppress the external/googletest+/googletest/include/gtest/gtest-printers.h:528:35: warning: implicit conversion from 'char8_t' to 'char32_t' may change the meaning of the represented code unit [-Wcharacter-conversion]
>  etc. warnings, if that does not help, ignore the warning for that package)

Concept sources: none (build hygiene).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

Every test build prints clang-21 warnings from inside gtest's headers. These bury the project's own warnings. Passing external repositories' include directories as system includes silences warnings in third-party headers and keeps the project's own.

## Scope

- In: `build:linux --features=external_include_paths` in `.bazelrc`, with a comment saying why.
- Out:
  - Windows (`build:windows`): its clang-cl arm is unproven (STATUS), so it is left alone.
  - Warnings from compiling third-party `.cc` files themselves, and any warning in first-party code.

## Current state

- `.bazelrc` sets no warning flags. The `@local_config_cc` unix toolchain adds `-Wall` and its defaults; clang-21 reports `-Wcharacter-conversion` in `gtest-printers.h`.
- `@googletest//:gtest` (googletest 1.17.0.bcr.2, `MODULE.bazel:30`) declares `includes = ["googlemock", "googlemock/include", "googletest", "googletest/include"]`.
- Bazel 9.3.0 (`.bazelversion`) passes those as plain `-Iexternal/googletest+/googletest/include`, so their headers are not system headers. Seen in `bazel aquery 'mnemonic("CppCompile", @googletest//:gtest)'`.
- Probe: with `--features=external_include_paths`, `bazel aquery 'mnemonic("CppCompile", //src/unbound/physics:flag_step_test)'` shows `-isystem external/googletest+/googletest/include`. The same holds for every other external repo: mp-units, fmt, SDL3, ImGui.

## Design

- `.bazelrc`, in the `build:linux` block after `--copt=-ffp-contract=off`, add the comment and the flag:

  ```
  # Include paths of external repositories (googletest, mp-units, fmt, SDL3, ImGui) are passed as
  # -isystem, so warnings inside third-party headers are not reported in first-party builds.
  build:linux --features=external_include_paths
  ```

- Fallback, only if `gtest-printers.h` still warns after the change: add `build:linux --per_file_copt=.*_test\.cc@-Wno-character-conversion` under the same comment, extended with "and -Wcharacter-conversion is off in tests". Say in the commit message which of the two landed.
- Changing a feature changes every compile action's key. The first build after this commit recompiles the whole tree once, and the disk cache misses once.

### Public API sketch

None.

### Blast radius

Every compile action (one full rebuild), no source file. Expected size: 1 file, about 10 coder turns, most of them waiting for the full build.

### Derived data

None. Kernel hash, snapshot and replays are untouched: include-path kinds do not change generated code.

## Acceptance criteria

1. `.bazelrc` carries `build:linux --features=external_include_paths` with the comment above.
2. `bazel aquery 'mnemonic("CppCompile", //src/unbound/physics:flag_step_test)'` shows `-isystem external/googletest+/googletest/include` and no `-Iexternal/googletest+/googletest/include`.
3. A fresh compile of `//src/unbound/physics:flag_step_test` (the first build after the change recompiles it) prints no warning located in `external/googletest+`. The coder pastes the grep of the build output into the commit message.
4. `tools/run_tests.sh` and the merge-gate scripts pass.

## Test contract

No new test. The existing suite must stay green; the full run is the check that no first-party header was found by a system path in a different order.

## Playtest steps

None.

## Sequencing

1. The `.bazelrc` edit (plus the fallback, only if needed). Full build and test run. Commit.

Shares no file with any other ready plan. It invalidates the whole build cache once, so the orchestrator runs it alone, ideally right before a plan that rebuilds most of the tree anyway.

## Out of scope / follow-ups

- The same feature for `build:windows` once the Windows arm is verified (P-WIN-05).

## Open questions

None.
