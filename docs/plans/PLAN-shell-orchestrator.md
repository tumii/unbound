# PLAN-shell-orchestrator: main.cpp as a minimal orchestration loop over shell modules, each a pure state struct with an update function

Status: draft (decisions of 2026-10-15 recorded; refined into a ready plan after PLAN-state-datums has landed, against the datum names it fixes)
High pair: no
Backlog source: none (the developer, 2026-10-15: "a lot of logic is in the main which should be really just a minimal orchestrating loop"; "input mapping shall use the world+ego state and player keys to generate the player controls"). Folds in docs/backlog/NEXT--1--investigate-architectural-debt.md ("dependency cutter keymapper check (state in (context aware), keys in, context-aware commands out)").
Concept sources: none (architecture only).
Owner of the plan: planner + developer.

Plan 2 of the dependency cleanup series; runs after PLAN-state-datums.

## Goal

`src/unbound/app/main.cpp` is 4,959 lines. `main()` declares about 205 mutable locals, about 23 named consts and about 47 lambdas before a 2,950-line frame loop, which mixes SDL event routing, eight shell state machines, camera control, HUD assembly and frame building. Any change to one of them needs the whole file in context. This plan cuts the loop into shell modules, each with a pure state struct, a pure `update(state, inputs) -> outputs` function and its own tests. `main.cpp` keeps only the window, the threads, the event pump and the order of the updates.

## Scope (direction; finalised in the ready plan)

- In: one module per shell machine, each SDL-free, with its state datum in the module's header:
  1. **Input routing** (modal owners: key picker, chat, tutorial dialog, config menu, loadout screen, map screen): from SDL events and the modal flags to routed key and mouse commands.
  2. **Controls**: keys and mouse plus ego context (from the world datums) to `PlayerInputState` (today's `key_mapper.map`, mouselook, hold-or-toggle, laser latch, FOV, weapon-select masking, tutorial gates).
  3. **Join funnel and spawn screen**: team, loadout and spawn pick, confirm (with ui/join_flow).
  4. **Death, respawn and kill-cam**: the death edge, respawn screen, kill-cam enter/leave, death zoom, grace timers.
  5. **Cameras**: view mode, third-person ports, spectator camera, F5 debug spectate (PLAN-review-cameras), fly, FOV.
  6. **Hot reload**: HUD layouts, crosshairs, config re-read.
  7. **HUD and scene assembly**: SessionView plus shell state to `HudState` and `FrameSceneInput` (today ~600 lines).
  8. **Requests**: the cross-thread request buffers (respawn, team, chat, identity, replay, playback, kill-cam) as one outgoing-commands datum per frame.
- Out: the session threads (`app/session.cpp`, 3,292 lines; possibly a follow-up), the rules (PLAN-rules-module), any behaviour change.

## Decisions (developer, 2026-10-15)

- Part of a three-plan series after PLAN-state-datums. The shell modules read the world only through `//unbound/state` datums and `SessionView`.

## Open questions (for the ready plan)

1. One `app/shell/` package with a target per module, or a new top-level package?
2. Is a frame-level `ShellState` aggregate (all module states in one struct, updated in a fixed order) wanted, or does main.cpp hold the module states side by side?
3. The kill-cam and death-zoom machines share state with the cameras; one module or two with an explicit hand-off datum?
