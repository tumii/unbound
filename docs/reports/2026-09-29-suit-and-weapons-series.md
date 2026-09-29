# Run log 2026-09-29: the suit and weapons series (five plans)

Next: D5, O2

Plans committed to main as `0927968`. Sequential by the plans' own order: PLAN-suit-pack-and-arms, PLAN-weapon-models (High pair), PLAN-weapon-stow-and-equip (High pair), PLAN-reload-and-flag-reach, PLAN-wrist-laser (each after the previous; stow, reload and wrist-laser all edit `human_arm_pose.hpp`). PLAN-dev-time-scale was added to the run on the developer's word (needed to review the animations by eye); it runs as a second coder in parallel with suit-pack-and-arms (disjoint files). Agents are briefed from the repo root with the worktree path.

## Decisions (D)

- D1. dev-time-scale runs in parallel with suit-pack-and-arms and merges whenever it is ready; its sub-tick pose hook lands before the weapon plans edit pose code, which then build on it.
- D2. dev-time-scale: no art critic. Its visible parts are the label (drawn only by `main.cpp`) and the settings menu's development section (below the scroll at 720p, `/tmp/unbound_sv/dev-time-scale/menu_1280x720/0.png`; the viewer passes it disabled); the scene viewer cannot show either. Both are unphotographed; the plan's playtest steps cover them.
- D3. suit-pack-and-arms step 5 (developer 2026-09-29): keep the drafted lengths (utility 200/200/400, heavy large arm 200/200) and re-derive the throw offset, the throw keyframes and the large arm's root/grip so the grenade spawn, head clearance and L-grip contracts hold unrelaxed (they had failed at the plan's values: spawn 55.8 mm inside the heavy capsule, arm through the head, chaingun L out of reach by 275 mm).
- D4. suit-pack-and-arms (developer 2026-09-29): carrier pair clearance is measured against the drawn, tapered backpack, not its box (the new pair roots lie up to 41 mm inside the box).

## Open points for the developer (O)

- O1. 16 stale agent worktrees under `.claude/worktrees/` (all fully merged into main, none with uncommitted changes) could not be removed: the auto-mode classifier denied `git worktree remove --force`. Remove them by hand or allow the command.

## Plans

### PLAN-dev-time-scale
Local sessions get a development time scale (Keypad + / - / * / /, 5..400 % and pause, a settings-menu section, an amber label), and poses now advance between ticks (`FrameScene::pose_ns`, `subTickPoseState`) so slow motion is smooth. One fix round (3D mine blink on the pose clock, sub-tick fraction held monotone per snapshot, the missing armMotion test); reviewer mergeable; no art critic (D2).

MERGED `f44a929`, `bazel test //...` 249/249.

- STATUS: touched: What works today, "Development time scale".
- ISSUES: touched: new "Dev-time-scale leftovers" (grapple steps, 3D projectile head fraction, label order, keys in text fields, nits); closes none.
- PLAYTEST: touched: §EP, steps 779-786.
- KEYS: touched: four time-scale rows after Screenshot.
- MAP: touched: pose `:sub_tick`, app `:time_scale` (the two added headers; the modified ones change no module).
- Plan file: deleted.
- Worktree and branch: removed (plain `git worktree remove`, no force needed).
- Journals: none.

## Points of attention

- The dev-time-scale merge ran while main had the developer's uncommitted edits (`orchestrator.md`, `ORCHESTRATION.md`, `PLAN-reload-and-flag-reach.md`, six new plans): `git status --porcelain` printed them but exits 0, so the chained merge went on. The merge touched none of those files and main tested green. Before every later merge the status check is its own step.
