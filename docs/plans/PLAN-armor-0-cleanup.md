# PLAN-armor-0-cleanup: delete the unused armour-fit code before the armour chapter starts

Status: ready
Pair: low (deletions only: one library, one unused struct and builder, one unused function, comment wording; no sim, wire or threading change; every step is literal)
Backlog source: docs/backlog/consolidate-armor-chapter.md, §2 "What exists but is unused or unfinished" and D1. The developer settled D1 during planning: the armour chapter is planned on today's builders, so the unused code goes.
Concept sources: none. This is code hygiene ahead of the armour series (PLAN-armor-1 .. PLAN-armor-9).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

Remove the parts of the armour code that no live path calls: `render:armor_fit`, `DrapedChevron` / `buildDrapedChevron`, `armorEnvelopeExcessMm`, and the "dorsal ridge" wording.
No test covers them and no tester or reviewer pass was ever run on them.
Their premises (cast mail on the muscled undersuit, compact-pod mounts) are void.
The armour series that follows builds on `plate_mesh`, `suit_mesh` and `pack_shell` and must not inherit untested, dead contracts.

## Scope

- In:
  - Delete `src/unbound/render/armor_fit.hpp`, `src/unbound/render/armor_fit.cpp` and the `armor_fit` `cc_library` in `src/unbound/render/BUILD.bazel`.
  - Delete `armorEnvelopeExcessMm` (declaration in `suit_mesh.hpp`, definition in `suit_mesh.cpp`) and the `#include "src/unbound/render/armor_fit.hpp"` in `suit_mesh.cpp`.
  - Delete `DrapedChevron` and `buildDrapedChevron` from `src/unbound/render/plate_mesh.hpp/.cpp`.
  - Fix the wording that names deleted things: `k_chevron_facets`' brief, which names `DrapedChevron` and armor_fit; the `scalePitch` brief in `suit_mesh.cpp`, which names "the dorsal ridge"; the plate_mesh header comment, which names "a chevron draped over a surface".
  - Remove the dependency rule lines that name `render:armor_fit`. Drop deps of `render:suit_mesh` that only `armor_fit.hpp` needed, as `scripts/unused_deps.py --check` reports.
- Out:
  - `docs/MAP.md`, issue files and other plans: orchestrator-owned. The coder lists their stale text in the hand-over notes (Sequencing).
  - `armorReach`, `armorOvershoot`, `podKeepOuts`, `podScaleKeepOuts`, `buildScaleMail`, `undersuitRings`. They are live; PLAN-armor-2 and PLAN-armor-4 replace them.
  - `TubeShellShape::end_radius`: live, and PLAN-armor-4 uses it.
  - Any change to what is drawn.

## Current state

- `render:armor_fit` (`src/unbound/render/armor_fit.hpp`, 196 lines; `.cpp`, 725 lines): its only dependent is `render:suit_mesh` (`BUILD.bazel` l.1351, `suit_mesh.cpp` l.15). The single call is `armorBoundOutsideMm` inside `armorEnvelopeExcessMm` (`suit_mesh.cpp` l.1454-1472). Nothing in the tree calls `armorEnvelopeExcessMm` (no test, no tool).
- `DrapedChevron` / `buildDrapedChevron` (`plate_mesh.hpp` l.86-113, `plate_mesh.cpp` from l.148): no caller, no test.
- Rule lines in `scripts/dependency_rules.txt` l.644-648: `render:armor_fit -> animation`, `-> modelling`, `-> render:entity_vertex`, `-> render:plate_mesh`, and `render:suit_mesh -> render:armor_fit`. Check the lines just above them for a comment that names armor_fit and delete it too.
- `suit_mesh.cpp` l.464: `/// \brief The plates' pitch along a strap, the breast band and the dorsal ridge: ...`. No ridge is drawn (developer decision R4': no dorsal ridge).
- Issue `docs/issues/low-26-10-03-00-heavy-plate-and-glow-lip-artifacts.md`: its item (c) is about the dorsal ridge, which does not exist, and its title says "and dorsal ridge". The link sits at `suit_mesh.hpp` l.91 (`/// \todo ISSUE 26-10-03-00 Fix heavy plate artifacts, glow lips and dorsal ridge`). The issue file is orchestrator-owned: the coder leaves the file and the link text alone and reports it (below).

## Design

- Pure deletion. No new file, no new edge.
- `render:suit_mesh` deps: after removing `":armor_fit"`, run `python3 scripts/unused_deps.py --check`. If it reports a dep of `suit_mesh` as unused, remove it. If it reports nothing, leave the list as it is.
- Comment rewrites (Doxygen, no history words):
  - `k_chevron_facets` (`plate_mesh.hpp` l.15): `/// \brief Facets per wing of every chevron of a suit mesh (`ChevronShape::facets`): enough that a wing follows the curve of the part it sits on.`
  - The plate_mesh header comment (l.6-9): `// The hard-edged plate builders every suit layer's armour is made of: a solid from planar faces and a small chevron laid flat on a surface (scale mail, harness runs). Pure, no suit data; mesh convention as render/suit_mesh.hpp.`
  - `scalePitch` (`suit_mesh.cpp` l.464): `/// \brief The plates' pitch along a strap and the breast band: a scale's length less its lap.`

### Public API sketch

Removed, with no replacement:

```cpp
// src/unbound/render/plate_mesh.hpp
struct DrapedChevron;                                                   // removed
[[nodiscard]] EntityMeshData buildDrapedChevron(DrapedChevron const&);  // removed

// src/unbound/render/suit_mesh.hpp
[[nodiscard]] double armorEnvelopeExcessMm(suit::SuitType suit, std::size_t i);  // removed

// src/unbound/render/armor_fit.hpp: the whole header is removed
```

Unchanged: every other declaration in `plate_mesh.hpp` and `suit_mesh.hpp`.

## Acceptance criteria

1. `src/unbound/render/armor_fit.hpp` and `.cpp` do not exist; no BUILD target, include or rule line names `armor_fit`.
2. `grep -rn 'DrapedChevron\|buildDrapedChevron\|armorEnvelopeExcessMm\|armorBoundOutsideMm' src unbound tests tools scripts` finds nothing.
3. `grep -rn -i 'dorsal ridge' src unbound` finds only the `ISSUE 26-10-03-00` link title at `suit_mesh.hpp` l.91, which stays as the issue's title reads.
4. `bazel build //...` and `tools/run_tests.sh` are green with the same number of test targets as before (no test covered the removed code, so none is deleted).
5. `python3 scripts/unused_deps.py --check`, `scripts/dependency-graph.sh --check` and `python3 scripts/check_docs_refs.py --check` are green.
6. `buildSuitMeshes` output is unchanged: `suit_mesh_test` passes unchanged.

## Test contract

No new tests: the change removes untested code and keeps every live contract.
The tester confirms that `suit_mesh_test`, `arm_mesh_test` and `mount_mesh_test` pass unmodified, and adds nothing.

## Playtest steps

None: nothing on screen changes.

## Sequencing

One commit, which builds on its own:
1. Remove the `armor_fit` include from `suit_mesh.cpp`, `armorEnvelopeExcessMm` from `suit_mesh.hpp/.cpp`, `":armor_fit"` from `suit_mesh`'s deps, the `armor_fit` target, the two `armor_fit` files, `DrapedChevron` / `buildDrapedChevron`, and the rule lines; rewrite the three comments. Run `bazel build //...`, `tools/run_tests.sh` and the three gate scripts.

It can run in parallel with PLAN-armor-1-eyes (disjoint files). It must merge before PLAN-armor-2-mail-shader, which edits `suit_mesh.hpp/.cpp`.

Hand-over notes for the orchestrator (the coder writes them in its report, not into those files):
- `docs/MAP.md` l.199: drop `armor_fit.hpp (...)` and "and draped chevrons" from the mesh-builder line.
- Issue 26-10-03-00: item (c) (dorsal ridge) is void by decision R4'; drop the item, retitle the issue "Fix heavy plate artifacts and glow lips", and update its link at `suit_mesh.hpp` l.91 to the new title.
- `docs/plans/PLAN-armor-refit.md` and `docs/plans/PLAN-deep-heavy-shell.md` are superseded by this series and can be removed.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real. (Removals only.)
- [x] Every number has a source. (None.)
- [x] No new dependency edge violates MAP.md; no include cycle. (Edges are only removed.)
- [x] Simulation invariants in GUIDELINES.md hold. (No sim code is touched.)
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
