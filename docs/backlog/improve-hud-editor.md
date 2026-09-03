# improve-hud-editor

Developer's playtest notes on PLAN-hud-layout (merged 2026-09-03, `701ce36`),
dictated in chat and saved here by the orchestrator on request — for the
planner to refine with the developer into the HUD improvement plan.

- **Status bars is ONE element** and differs from the former design. Split it
  into four elements — `health`, `energy`, `shield` and the `box` behind them —
  each configurable on its own (`bar stat=…` exists; the box does not).
- **Shield regen effect is gone** from the shield bar (defect; also filed in
  ISSUES.md "Config & front end").
- **Lines** are trivial elements today; improve their representation so the
  preview actually draws the lines.
- **Selection sync in the browser editor**: highlight in the preview the element
  whose text line is selected, and the other way around — dragging an element
  highlights its line.
- **Revert button** for the last drag (exact pixel offsets are hard to
  remember).
- **Names in the DSL**: `name=<element_name>`, so the preview can label what is
  what.
- **Groups**: `group = name1, name2, ...` — when a grouped element is grabbed in
  the preview, the whole group moves as one.
