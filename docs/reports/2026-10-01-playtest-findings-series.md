# Run log 2026-10-01: the playtest-findings series (4 plans)

Next: D4, O2

Started on the developer's word ("go orchestrate the just landed plans"). Four plans carry `Status: ready`, drafted from `docs/backlog/housekeeping.md` "playtest findings 10-01". Order from the plans' own parallelism lines:

1. PLAN-weapon-warmup (High pair), in parallel PLAN-2d-capsule-world (disjoint file sets)
2. PLAN-respawn-flow after PLAN-2d-capsule-world (both touch `render/hud.cpp`)
3. PLAN-large-weapon-rail (High pair) after PLAN-weapon-warmup (both touch `animation/weapon_motion.hpp`)

## Decisions (D)

- D1 PLAN-2d-capsule-world D2 asks the orchestrator to edit `docs/TARGET.md`; the orchestrator never writes TARGET.md, so the wording goes to the developer as O1.
- D2 PLAN-2d-capsule-world gets no art critic: the scene viewer drives only the 3D backend and cannot set a slice frame, so nothing the plan changes can be photographed. The plan's four playtest steps carry it.
- D3 Merged with the developer's backlog edits uncommitted on main (`docs/backlog/housekeeping.md`, two new drafts): they are human-owned planning files the merges never touch, not playtest changes; the orchestrator leaves them uncommitted.

## Open points (O)

- O1 TARGET.md, "2D slice view" bullet: add verbatim "presentation is a capsule world: suits are capsules (no body, mesh, hands or debris), the utility arm is drawn, weapons float at their poses without carrier or human arms" (PLAN-2d-capsule-world D2). Developer to paste, or tell the orchestrator to.

## Plans

### PLAN-2d-capsule-world

The 2D view draws every suit as a capsule with floating weapon boxes and the utility arm; body, hands, laser box, debris and body motion are gone from the 2D backend (273 lines deleted), and the compass is hidden in slice frames. One comment-only fix round (stale `slice_view` Doxygen); reviewer mergeable, tester found no gaps; no art critic (D2).

MERGED `a9cc4e4`, 304 tests + smoke green, unused-deps clean.

- STATUS: touched: new "The 2D slice view is a capsule world" after "Death debris"; the suit-body lines.
- ISSUES: touched: new "2D-capsule-world leftovers"; "2D ego trail → thruster effect" closed as superseded.
- PLAYTEST: touched: §GP 1016-1019.
- KEYS: unchanged: no binding.
- MAP: touched: `:suit_model`, `:debris`, `:hand`, `:body_motion_drive` lines (no header added, moved or deleted; diff shows M only).
- Plan file: deleted (fully landed).
- Worktree and branch: removed.
- Journals: none.

