# 2026-09-26 playtest-fix series (nine minor plans), attended

Next: D4, O2

Order, two lanes, at most two coders at once (from the plans' own conflict notes):
- sim lane: projectile-pair-contacts (high pair) -> dash-gravity-loss -> flag-hit-volume-and-mass -> projectile-map-edge
- client/UI lane: hud-findings -> loadout-weapon-cards -> client-session-fixes -> server-view-policy -> tracer-visibility (last: shares renderers with hud-findings and projectile-map-edge step 3)

## Decisions (D)

- D1: the architecture-debt planning (non-physics extraction) was handed to the idle interactive session unbound-d1 as the planner, with the dependency audit of the 2026-09-25 report as input; its plans are asked to sequence after these nine.
- D2: dash-gravity-loss's worktree was branched from hud-findings' head (I spawned it while standing in that worktree); no rewrite: it merges only after hud-findings, when those commits are already on main.
- D3: hud-findings: the bar value label moves out of the bar body onto the caption row, right-aligned, for every bar, so the new dash markers are never covered (reviewer and art critic blocker; also resolves ISSUES "Status-bar numbers inside the fill"). A visible change to every bar; overrule if you want the numbers back inside.

## Open points (O)

- O1: D3 changes the look of every HUD bar (value moves to the caption row).

## Plans

## Points of attention

- A tester or reviewer spawned without isolation follows the orchestrator session's current worktree, and a coder spawned with isolation branches from it: switching into a second worktree cut off a running tester, and a coder spawned from inside a worktree branched from that branch. Spawn coders only from main; run one plan's tester/reviewer at a time.
