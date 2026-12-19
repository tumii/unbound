# PLAN-<slug>: <title>

Status: draft | ready | in-progress | done
Branch: feature/<slug> (only for a plan of a series that runs on a feature branch; see its runway and docs/ORCHESTRATION.md "Feature branches". Without this line the plan runs on `main`)
Pair: normal | low | high | art-ultra (optional, default normal; `low` runs coder_low and reviewer_low for a small, fully specified plan, `high` runs coder_high and reviewer_high, `art-ultra` runs art-coder-ultra and art-critic-ultra with the normal reviewer for a plan judged mainly by how it looks, see docs/ORCHESTRATION.md)
Backlog source: docs/backlog/<file>.md
Concept sources: guidance/<file>.csv rows "<quoted row>", ... (and any guidance/deviation-*.md touching them)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

Two or three sentences: what the player or developer gets, and why it matters for TARGET.md. Give the reason, not just the request.

## Scope

- In: the concrete behaviours this plan delivers.
- Out (non-goals and follow-ups): what a coder might be tempted to add and must not.

## Current state

What exists today that this plan builds on or changes: modules, headers, key types and functions by path (from MAP.md and from reading the code), the STATUS.md section that describes it, the `docs/issues/` files it touches or closes (the coder deletes a closed issue file and its code links).

## Design

- Modules touched, files added, data/algorithm split (leaf data headers vs. algorithm headers), dependency direction (must respect MAP.md; name any new edge explicitly).
- Threads and ownership if the sim, render or net threads are involved.
- Config keys, bindings (KEYS.md impact), wire-format or map-format changes (version bump, no back-compat readers).
- Numbers: every constant with its source (concept CSV row or a stated engineering choice) and where it lives.

### Public API sketch

Each new or changed public declaration, with the Doxygen it will carry. The tester writes tests from this and the final headers only, so `\brief`, `\pre` and `\detail` here must already describe behaviour per input class and what happens on a violated precondition.

```cpp
/// \brief ...
/// \pre ...
/// \detail ...
ReturnType functionName(ArgType arg);
```

### Blast radius

Per changed header: its Bazel target and the number of targets that depend on it (`bazel query 'rdeps(//..., <target>)' | wc -l`). Name the headers the whole tree includes and say how the plan keeps edits to them in one small step of their own. State the expected size: changed files, modules touched, rough coder turns. A plan over about a dozen files, three modules or 150 turns is split before it is ready.

### Derived data

What this change invalidates and whether the plan updates it: hold tables, layouts, baked maps, the kernel hash, the snapshot version, the relation tests whose margins the new numbers touch (with current margins). "None" is a valid answer once checked.

## Acceptance criteria

Checkable statements, one per line. A reviewer compares the diff against these one by one. Each follows from the numbers above and holds for every variant it quantifies over; none needs the coder's hand-off to be checked.

## Test contract

For each public function: equivalence classes of inputs, boundaries, precondition violations and their documented outcome, and the observable effect to assert (return value, public state, event, error). One smoke scenario that exercises the feature through the entry points the app uses. State explicitly what must not be tested: tuning constants, internals, exact values the contract does not promise.

## Playtest steps

What only a human can confirm (feel, taste, motion at frame rate, real hardware, a real link, sound), with exact settings that run on a fresh checkout and what correct, wrong and over-corrected each look like in absolute terms, never relative to the build before this plan. Nothing the test contract asserts, a `scene_trace` run checks or the art critic judges on a scene batch; no questions for the developer (those are Open questions). List the existing `P-<AREA>-<NN>` steps this plan supersedes. The orchestrator copies these into PLAYTEST.md as `P-<AREA>-<NN>` steps when the plan lands and deletes the superseded ones (rules: `docs/ORCHESTRATION.md`, "PLAYTEST.md").

## Sequencing

Buildable steps in order: declarations, includes and BUILD deps before their uses; small commits. Say which steps can run in parallel with another plan (disjoint files) and which cannot.

## Open questions

Must be empty before `Status: ready`. Resolve with the developer, record the decision above, delete the question.

## Ready checklist (planner)

- [ ] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [ ] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [ ] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [ ] Geometric, manoeuvre or search premises carry a probe result (numbers, `probes/<slug>-<n>/` path and `BASE`, not the probe source) with a passed sanity line; derived data is listed.
- [ ] Playtest steps hold only what a human must see, in absolute terms, and name the steps they supersede.
- [ ] Playtest and issue IDs are free or exist; scene shot times are 10 ms multiples; no "with tests" in coder steps.
- [ ] No new dependency edge violates MAP.md; no include cycle.
- [ ] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit.
- [ ] Simulation invariants in GUIDELINES.md hold (pure `stepWorld`, fixed-point state, affine time).
- [ ] Acceptance criteria and test contract cover every "In" scope line.
- [ ] Open questions empty.
