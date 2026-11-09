# PLAN-py-init-warning: no "implicit __init__.py creation" warning in the build

Status: ready
Pair: low
Backlog source: docs/backlog/MINOR0-housekeeping-pre-playtest.md
Concept sources: none (build hygiene; no guidance row, deviation or under-playtest file applies)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

`bazel build //...` prints five copies of a rules_python deprecation banner, which buries real warnings.
One Bazel flag removes all of them, including the one from a third-party target this repo cannot edit.

Draft line covered:

> * fix warning during build (here is one example, multiple libs throw it): `WARNING: Target @@//src/unbound/serve:make_info_page is using implicit __init__.py creation.`

## Scope

- In: the build analyses `//...` without any "is using implicit __init__.py creation" warning, on every host OS.
- Out (non-goals and follow-ups):
  - Do not add `legacy_create_init` to the two `py_binary` targets and do not remove it from the eleven `py_test` targets that carry `legacy_create_init = False`; the flag makes both redundant, and removing them is a separate cleanup.
  - Do not use the `MODULE.bazel` route (`rules_python_config.explicit_init_py(default = True)`): it only covers this module's own targets (see Current state).
  - Do not add any `__init__.py` file; none is needed.
  - No rules_python or rules_pkg version change.

## Current state

- Bazel 9.3.0 (`.bazelversion`), `rules_python` 2.3.2 and `rules_pkg` 1.1.0 (`MODULE.bazel`).
- Three targets warn (probe `generated/probe/py-init-1/`, `BASE` e9fa298, run A, `bazel build --nobuild //...`):
  - `//src/unbound/serve:make_info_page` and `//src/unbound/serve:embed_html` (twice each: target and exec configuration). They are the only first-party `py_binary` targets (`src/unbound/serve/BUILD.bazel`); neither sets `legacy_create_init`. Both scripts import the standard library only.
  - `@rules_pkg//pkg/private/zip:build_zip` (once), the tool behind `dist/BUILD.bazel`'s `pkg_zip` targets. It is an external target.
- How rules_python decides (`python/private/py_executable.bzl`, `_should_create_init_files`): the target's `legacy_create_init` first; then the `explicit_init_py` tag of the module the target belongs to; then the flag `--incompatible_default_to_explicit_init_py` (read through `python/private/flags.bzl` `read_possibly_native_flag`). The root module's tag does not reach `rules_pkg`'s targets, so only the flag silences all three.
- `rules_pkg` ships its own `pkg/__init__.py`, `pkg/private/__init__.py` and `pkg/private/zip/__init__.py`, and `build_zip.py` imports `pkg.private` modules only.
- `.bazelrc` starts with `common --enable_platform_specific_config`; every other line is `build:linux` or `build:windows`; it ends with `try-import %workspace%/.bazelrc.local`.

## Design

One line in `.bazelrc`, in a block of its own directly below the first line (`common --enable_platform_specific_config`), not under an OS config:

```
# rules_python: no implicit __init__.py in a py_binary's or py_test's runfiles. No Python target
# here needs one, and the default prints a deprecation warning per target, third-party tools
# (rules_pkg's zip builder) included, which only this flag reaches.
build --incompatible_default_to_explicit_init_py
```

`build` (not `common`): `test`, `run` and `coverage` inherit it, and `query` does not know the option.

Probe result (`generated/probe/py-init-1/`, `BASE` e9fa298; sanity line passed, no fixes; `output.txt` is a condensed copy of the run, not the raw logs):
- With the flag, `bazel build --nobuild //...` prints 0 such warnings (run B).
- With the flag, `//dist:data_zip`, `//src/unbound/serve:info_page` and `//src/unbound/serve:config_page` build, and `//dist:layout_test`, `//src/unbound/serve:make_info_page_test`, `:info_page_table_test`, `:info_page_shape_test` pass (run C).

Not established: the Windows build (`//dist:unbound_windows_zip` runs `build_zip` there). The imports involved do not depend on generated `__init__.py` files (see Current state), so no failure is expected; the Windows playtest step below confirms it.

### Public API sketch

None.

### Blast radius

`.bazelrc` is not a target. The flag changes the configuration of the Python rules only; the first build after it re-runs analysis and the actions of the three Python tools and what they generate (info page, config page header, data zip). No header changes. Size: 1 file, 0 modules, about 10 coder turns.

### Derived data

None. `info.html`, `config_page_html.hpp` and the data zip are rebuilt with identical content.

## Acceptance criteria

- `.bazelrc` contains the line `build --incompatible_default_to_explicit_init_py` outside any `build:linux` / `build:windows` block, with a comment that states what it does and why (no history).
- `bazel build --nobuild //... 2>&1 | grep -c "implicit __init__"` prints `0`.
- `bazel build //dist:data_zip //src/unbound/serve:info_page //src/unbound/serve:config_page` succeeds.
- `tools/run_tests.sh` passes.
- `git diff --stat` names `.bazelrc` only.

## Test contract

No new test: there is no function. The existing `//dist:layout_test` and the three info-page `py_test`s exercise the three Python tools end to end and must stay green.
Must not be tested: the presence of the flag line, the warning text.

## Playtest steps

- P-WIN-07 Windows build with explicit init files (Windows build PC, after pulling): `bazel build //dist:unbound_windows_zip`. Correct: the zip is built and no "implicit __init__.py creation" warning is printed. Wrong: `build_zip`, `make_info_page` or `embed_html` fails with an import error; then report the first error line.

## Sequencing

1. Add the block to `.bazelrc`; run the acceptance commands.

Can run in parallel with every other plan (no shared file).

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real. (No API.)
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises carry a probe result with a passed sanity line; derived data is listed.
- [x] Playtest and issue IDs are free or exist; scene shot times are 10 ms multiples; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (no sim code touched).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
