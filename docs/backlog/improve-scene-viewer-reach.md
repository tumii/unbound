scene viewer reach (draft written by the orchestrator on the developer's request, 2026-09-19; source: docs/reports/2026-09-15-series-run.md A4/A5; to be refined by the developer)

goal: the art critic judges pictures of what a plan changed, not absences. In the last series several critic rounds could not see the changed thing, and the orchestrator's own scenes were wrong twice because the viewer fails silently.

cannot frame (missing reach):
- agent/camera cannot start away from the map origin; no `--at-position` / `--look-at` (ISSUES "Scene viewer cannot start away from the origin"; structure-outline-union got no pictures at all; "Deployables leftovers" (f): chase camera clamps at 20 m)
- `--box` takes exactly one box: no picture of a rope bend or cut, no three-pillar scene (grapple-rope)
- `--camera top` frames the suit half off-screen (arm-kinematics critic (C))
- settings menu: no way to scroll or open one section (the loadout hint sits below ~150 rows, never photographed)
- browser panel (`--configure` tabs) cannot be photographed at all; a headless-browser screenshot step or at least a documented manual step
- scoreboard cannot be seeded (`--match` seeds only the announce feed and, since plan 3, four event-log lines); SCORE column never photographed
- menu states need a throwaway `UNBOUND_CONFIG_DIR` to show non-default content (long names, arm = weapon, over-capacity); a `--config-dir` flag or `--loadout-row "<tokens>"` would make it one invocation
- `--deployables` fixtures stay cosmetic and emit no `deployable` trace lines ("Scene-trajectories leftovers" (a))

fails silently (sharp edges):
- unknown `--grenade` / `grenade=` chassis or payload token falls back to bouncy:explosive (hover mine is `mine`, ground mine is `ground_mine`) -> must be a parse error listing the valid tokens
- `--at` times that are not 10 ms tick-aligned are dropped without a word -> error or round with a warning
- `--agent yaw=` does not feed the input's view yaw, so `move:f` walks along the default heading
- `scene_runner` reads the ego's suit/weapons from the script's top level and silently ignores `agents[0].weapons`
- a `--menu-focus` on a slot with nothing to show produces a byte-identical picture to no focus; fine, but the viewer could say so
- the arm slot is `switch:5`; not discoverable from `--help`

process side (goes with the plan or into the orchestrator file, developer to decide):
- shoot worst-case content, not defaults: longest names, warning states, over-capacity rows, 720p and 1080p
- sample animated things off-beat (the 250 ms mine blink aliased with 500 ms samples)
- a `--list-tokens` / `--help` dump the orchestrator can read instead of guessing tokens

related existing entries: ISSUES "scene_viewer follow-ups" (b)(c), "Scene-trajectories leftovers", "Structure style leftovers" (b), "Arm-alternatives leftovers" (a4); debt-critic cluster `improve-scene-viewer-reach` (2026-09-13, re-proposed 2026-09-15).
