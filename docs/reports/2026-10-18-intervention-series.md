# 2026-10-18 modelling intervention series

Next: D6, O3

Scope: the four plans of the modelling intervention, in the order the plans fix: PLAN-review-cameras, PLAN-model-viewer, PLAN-hold-aim-fire (High pair), PLAN-core-tube-arms.

## Decisions (taken without the developer)

- D1: the plans run one after another (each later plan builds on the previous one's tools or tables), so only one coder is live at a time.
- D2: the orchestrator shoots 1280x720 only, plus 1920x1080 for HUD and menu elements, from now on (PLAN-review-cameras section E), ahead of the agent-file edits in O2.
- D3: PLAN-review-cameras' debug-spectate leaf lives in `//src/unbound/shell:debug_spectate` (the F5 logic moved from `app/main.cpp` to shell since the plan was written; shell may not depend on app).
- D4: accepted unplanned choices in that leaf: the keypad loadout picks (KP7-9) are off in debug spectate, the sound listener stays on the ego, the no-input route keeps the live input tick and also clears jump/fire/throw/switch/reload intents.
- D5: scene viewer `--agent yaw=`/`pitch=` now hold until that agent's first `look` (before, the input's zero view overwrote them on tick 0); this changes scenes that set `yaw=` with neither `look` nor `aim_at`.

## Open points (for the developer)

- O1: no `docs/reports/` file records a debt-critic run; one is offered (say the word and it runs alongside the series).
- O2: PLAN-review-cameras section E edits `.claude/agents/{orchestrator,art-critic,planner}.md` (exact replacements in the plan, section E); `.claude/` is read-only in this session, so they are yours to apply.

## Plans

### PLAN-review-cameras
The scene viewer gained a placed look-at camera (body, world or another agent's frame), per-agent colours and `pitch=`; F5 in play is now a local debug spectate on the spectator camera set and HUD while the body keeps playing. One fix round (a dangling followed-agent pointer that hit every spectator follow, the ego's body hidden and its aim taken from the followed agent in debug spectate, a one-frame route lag) plus the tester's contract-gap pass; the five canned viewer shots compared stay byte-identical to main. F5 itself is unphotographed (P-HUD-14, P-HUD-15).
MERGED ec383a9, 406 tests + smoke.
Updates: STATUS touched (cameras, debug spectate, join funnel, scene viewer; trimmed to the cap); issues touched (26-09-03-15, -03-17, -16-09 trimmed; 26-10-18-02..05 filed); PLAYTEST touched (P-HUD-14, -15; stale "F5 fly" wording); KEYS touched (F5, keypad note); MAP touched (render `look_at.hpp`, shell `debug_spectate`); ORCHESTRATION touched (shot sizes); plan deleted; worktree and branch removed; journals unchanged (none).

## Points of attention
