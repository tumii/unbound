# 2026-09-20 night series (night1 to night10), unattended

Next: D14, O12

## Decisions (D)

- D1: The night plans are untracked on `main`, so worktrees do not contain them. Agents are briefed with the absolute path `/ai/unbound/docs/plans/PLAN-night<n>-*.md`; the plan files are not committed by the orchestrator mid-run.
- D2: `main` carries uncommitted developer edits (`configs/default.hud.cfg`, backlog, two plans). The run merges anyway as long as git reports no overlap with those files; an overlap stops that plan's merge and becomes an open point.
- D3: night2's plan gave the scene scripts to the tester, whose write guard excludes `tools/`. The coder committed them in fix round 1; later coders are briefed to write scene scripts themselves.
- D4: night2 merged without a second reviewer pass on fix round 1 (an axis swap confirmed by pictures, one `static_assert`, two nits, four scripts); suite and art critic were rerun.
- D5: night3 got no art critic: the scene viewer cannot show a window-mode switch; everything visible is PLAYTEST §CU.
- D6: night3 merged after round 2 on the orchestrator's reading of the one-hunk diff (it is the reviewer's own option (b), `running = false; continue;`), without a third reviewer pass.
- D7: night4 merged on two clean verdicts without the critic's optional second batch (bright-sky pips, loadout panel); those are PLAYTEST 555.
- D8: night5 got no art critic: reviewer confirmed no renderer, minimap or HUD path reads a mine's `team_id`; nothing visible changed.
- D9: night6 merged after round 1 without a second reviewer or critic pass: both had said mergeable before the round, the orchestrator re-shot the four committed scenes and looked at the two-mine frame itself.
- D10: night8 (shock lance) was started although O1 (b), cyan against the core faction emissive, has no answer yet; the coder is told `k_shock_hue` is the one shock colour, so a later change stays a one-line edit.
- D11: night8 merged without the critic's optional extra batch (needs a scratch config dir to put the lance on the loadout screen); the stat panel is PLAYTEST 566.
- D12: night9's critic verdict was "mergeable after one re-shoot" (deployables); the orchestrator re-shot with `--deployables`, saw the turret's permanent shell itself and merged without sending the frame back to the critic. The coder committed the same scene.
- D13: night10 was stopped after fix round 1 instead of spending round 2: the coder answered the red test with a reason (the remaining mechanism is in the plan's Out list), the reviewer confirmed it and found no in-scope fix, and the only ways forward change the plan's acceptance bound or its scope. Not merged; branch and worktree kept; the plan is marked blocked.

## Open points (O)

- O1: night2 colour decisions from the art critic, ISSUES "Night2-color-redesign leftovers" (a) to (e): overcharge hides the pip payload colour, cyan collides with the core faction emissive and the shield blue, explosive red is the dimmest hue, rail and mortar differ by brightness only, minimap dots stay orange. (b) wants an answer before night8.
- O2: night1's fired push cap never binds with today's yield table; PLAYTEST 543 decides whether the push is right.
- O3: night3's window-mode change saves the whole graphics domain, unsaved menu edits included, and a menu edit of `window_mode` applies and saves at once; ISSUES "Night3-fullscreen leftovers" (a), (b).
- O4: night2 added the disallowed edge `render:overcharge_visual -> world`; allow it or reroute it (ISSUES, Refactor).
- O5: night4: a reloading weapon row and a partly spent one now look alike; decide whether the reloading state gets its own look (ISSUES "Night4 leftovers" (a)). A magazine weapon in the arm slot shows no rounds at all (b).
- O6: night5: a mine's own blast now hurts the placer's teammates with friendly fire off (by plan, reviewer confirmed); PLAYTEST 557 asks whether that is wanted.
- O7: night6: an armed explosive hover mine is red on red, the flash and blink cannot be seen (ISSUES "Night6 leftovers" (a)); the critic would not let this sit long. Needs a design answer.
- O8: night7: the level melee hit volume is smaller vertically than before (by the plan's formula), and steep downward swings are invisible half the time and pass through the floor; PLAYTEST 561-563.
- O9: night8: with the default effect colour the lance's trail cannot be told from the blade's (ISSUES "Night8 leftovers" (a)); decide together with O1 (b), the cyan question.
- O10: night9: the shield flash works but is faint: a darkening, near invisible at 25 m, weak on blue suits (ISSUES "Night9 leftovers" (a)). PLAYTEST 567 is the plan's own check; the critic expects it to fail and suggests a follow-up plan for the cue's look.
- O11: night10 needs your call. The branch ends the unbounded ski-jump exploit but the light suit still reaches 14867 mm/s by jump spam against 9990 plain (bound 12990), through the landing redirect plus zero-delay re-jump, which the plan excludes. Choose: (a) accept the branch and relax the Light bound in the test to the measured plateau plus headroom, with a follow-up plan for the landing redirect (recommended: it is a strict improvement over main, reviewer-confirmed, replay-exact); (b) hold the branch until a plan covers the landing redirect; (c) declare the Light ceiling intended tech and set the bound accordingly. Merge is `git merge --no-ff worktree-agent-a70d724c900772a32` once the test is settled.

## Plans

### night1-launcher-kinetic

Thumper and grenade launchers are kinetic at half damage and half cooldown, the forced flag drop is thrown-only, and the fired push is capped against a disc blast. Review mergeable; one header-only round (stale `impulse_percent` comment, agent falloff point documented) that does not count against the budget; no art critic, nothing visible changed.

MERGED `ca30532`, 181/181 tests on main.

- STATUS: touched: "Fired grenades are kinetic" before "Shock payload and forced flag drops"
- ISSUES: touched: "Night1-launcher-kinetic leftovers" under Weapons / gunplay; closes none
- PLAYTEST: touched: §CS steps 543-544
- KEYS: unchanged: no binding
- MAP: unchanged: no header added, moved or deleted
- Plan file: deleted (was untracked)
- Worktree and branch: removed
- Journals: unchanged: none written

### night2-color-redesign

Grenades, blasts, mine cores and arm pips are coloured by payload, the rail is yellow-green and overcharge is cyan. One fix round: the art critic blocked on the 3D mine core drawn as an upright card and on two unusable shots, the reviewer on a missing kind-byte `static_assert`; after the re-shoot the critic cleared all three blockers. The 2D view has no picture and is PLAYTEST 548.

MERGED `924850c`, 182/182 tests on main.

- STATUS: touched: "Payload colour language"
- ISSUES: touched: "Night2-color-redesign leftovers" under Rendering; closes none
- PLAYTEST: touched: §CT steps 545-548
- KEYS: unchanged: no binding
- MAP: touched: `overcharge_visual` dependency note; no header added, moved or deleted
- Plan file: deleted (was untracked)
- Worktree and branch: removed
- Journals: unchanged: none written

### night3-fullscreen

The game starts borderless, F11 and Alt+Enter cycle borderless, fullscreen and windowed live, and the mode is saved to the active graphics config. Two fix rounds, both on the renderer fallback after a failed switch (first an unguarded identical retry, then a null renderer left in the frame); it now falls back to windowed and closes cleanly on a second failure. Nothing of the switch itself has run on a display.

MERGED `89facca`, 183/183 tests on main.

- STATUS: touched: "Window mode"
- ISSUES: touched: "Night3-fullscreen leftovers" (Config), disallowed render edge (Refactor), collision_performance_test flake (Hygiene); closes none
- PLAYTEST: touched: §CU steps 549-552
- KEYS: touched: "Cycle window mode" row
- MAP: touched: `window_mode_apply` and `config/window_mode.hpp` in the app line
- Plan file: deleted (was untracked)
- Worktree and branch: removed
- Journals: unchanged: none written

### night4-weapon-pips-pistol-magazine

Weapon rows draw their rounds as pips and the pistol is a 12-round magazine sidearm with a 100 ms cooldown and a 1 s reload. No fix round: reviewer and art critic both mergeable as is; the critic's one design question is O5.

MERGED `481ba4f`, 184/184 tests on main.

- STATUS: touched: "Weapon-row pips, pistol magazine"
- ISSUES: touched: "Night4 leftovers" under Config & front end; closes none
- PLAYTEST: touched: §CV steps 553-555
- KEYS: unchanged: `bind_reload` existed and now also serves the pistol
- MAP: touched: `render/weapon_pips.hpp`
- Plan file: deleted (was untracked)
- Worktree and branch: removed
- Journals: unchanged: none written

### night5-mines-neutral

Mines are always team 0, so anyone can shoot them away with friendly fire off, while the owner keeps kill credit and the cap. One header-only round (a stale `stepMine` sentence, the mine blast's source owner and team documented) that does not count against the budget.

MERGED `b040e1a`, 184/184 tests on main.

- STATUS: touched: "Mines are neutral"
- ISSUES: touched: "Night5-mines-neutral leftovers" under Weapons / gunplay; closes none
- PLAYTEST: touched: §CW steps 556-557
- KEYS: unchanged: no binding
- MAP: unchanged: no header added, moved or deleted
- Plan file: deleted (was untracked)
- Worktree and branch: removed
- Journals: unchanged: none written

### night6-hover-mine-model

A hover mine draws the same two spinning discs in flight and settled, the payload hue on the vertical disc, with `mine_hovers` on the wire (format 34). One fix round: three missing dependency rules, the 2D flying body at the grenade radius, scene scripts that hid their subject, a stale Doxygen line. Reviewer and critic both mergeable; the 2D view and anything beyond 9 m are unphotographed.

MERGED `8e1c290`, 185/185 tests on main.

- STATUS: touched: "Hover-mine model"
- ISSUES: touched: "Night6 leftovers" under Rendering; closes none
- PLAYTEST: touched: §CX steps 558-560
- KEYS: unchanged: no binding
- MAP: touched: `render/hover_mine_pose.hpp`
- Plan file: deleted (was untracked)
- Worktree and branch: removed
- Journals: unchanged: none written

### night7-melee-pitch

A melee swing, its hit test and its knockback follow the view pitch latched at commit, with the pitch on the wire (format 35). One documentation-only round (throws list, two stale comments, the commit and latch rule in `step()`, the exception text) that does not count against the budget; reviewer and critic both mergeable.

MERGED `9fb7af2`, 185/185 tests on main.

- STATUS: touched: "Melee follows the view pitch"
- ISSUES: touched: "Night7 leftovers" under Weapons / gunplay; closes none
- PLAYTEST: touched: §CY steps 561-563
- KEYS: unchanged: no binding
- MAP: unchanged: no header added, moved or deleted
- Plan file: deleted (was untracked)
- Worktree and branch: removed
- Journals: unchanged: none written

### night8-shock-lance

A second melee weapon: a swing costs 250 energy, a hit takes a quarter of the target's energy and overcharges it, and the melee slot became a config field with a combo on the N screen and in the browser panel (format 36). One Doxygen-only round (the `melee_weapons` endpoint array, the cost ordering in `step()`, the `k_melee` filler-row warning) that does not count against the budget; reviewer found no defect, critic mergeable as is.

MERGED `5995a7a`, 186/186 tests on main.

- STATUS: touched: "Shock lance"
- ISSUES: touched: "Night8 leftovers" under Weapons / gunplay; closes none
- PLAYTEST: touched: §CZ steps 564-566
- KEYS: unchanged: no binding; `bind_melee` swings whichever melee weapon is equipped
- MAP: unchanged: no header added, moved or deleted (the coder's claim of a stale WeaponType order line in MAP was checked: MAP has no such line)
- Plan file: deleted (was untracked)
- Worktree and branch: removed
- Journals: unchanged: none written

### night9-shield-flash

A suit's shield shell and border show only as a flash that fades within 600 ms of a block, stamped on the wire (format 37); deployables keep their permanent shell. One comment-only round (a stale renderer comment, the no-set rule at `resolveMeleeHits`, the respawn guarantee in two headers, a deployables scene) that does not count against the budget; reviewer found no defect, the critic's one gate was a re-shoot.

MERGED `00de0ab`, 187/187 tests on main.

- STATUS: touched: "Shield flash"
- ISSUES: touched: "Night9 leftovers" under Rendering; closes none
- PLAYTEST: touched: §DA steps 567-569
- KEYS: unchanged: no binding
- MAP: touched: `render/shield_flash.hpp`
- Plan file: deleted (was untracked)
- Worktree and branch: removed
- Journals: unchanged: none written

### night10-ski-jump-exploit

NOT MERGED. The jump's directional boost became a speed-capped top-up, which ends the unbounded growth, but the tester's first-ever reproduction through `step()` shows the light suit still beating plain skiing by 4.9 m/s through the landing redirect and same-tick re-jump; coder and reviewer agree that mechanism is outside the plan. One fix round used (it only reconciled a Doxygen `\pre`); 186/187 on the branch, `main` untouched at 187/187.

- STATUS: unchanged: nothing landed
- ISSUES: touched: "Night10 ski-jump exploit: not merged" under Physics / movement feel
- PLAYTEST: unchanged: nothing landed
- KEYS: unchanged
- MAP: unchanged
- Plan file: kept, status set to blocked
- Worktree and branch: kept for the developer's decision (`.claude/worktrees/agent-a70d724c900772a32`)
- Journals: folded: `.handover/night10-fix1.md` into ISSUES and this log, then deleted

## Debt critic

Run 2026-09-21 as the last step; recorded under "Debt critic" in `docs/ISSUES.md`. Top items: the two-machine ship gates §D/§N (seven weeks), O11, O7 and O1 (b) from this log, §AK to §BC now overdue, three new clusters (cyan collisions, cue legibility, render dependency edges).

## Points of attention

- **Plans.** Every night plan was untracked, so no worktree contained it (D1); agents read it by absolute path and the orchestrator deleted finished plans without any git history to fall back on, although STATUS says "design in the plan's git history". Commit plans before a run. Three plans gave the tester work it cannot do (scene scripts under `tools/`, night2) or gave the coder tests it may not write (night10's failing reproduction first); from night3 on the coder brief said so. night10's acceptance bound assumed the jump was the only source of speed; a reproduction before planning would have found the landing redirect. night7's formula changed the level hit volume while its acceptance said "unchanged".
- **Agent files.** The most frequent reviewer finding in nine plans was stale or missing Doxygen next to a correct change (nights 1, 5, 7, 8, 9 had documentation-only rounds): the coder file should demand a grep for every sentence naming the touched behaviour, @throws lists and sibling-field comments included. Coders used `git stash` (night3) on the shared stash stack until told not to. Two coders ran the scene viewer outside the sandbox themselves and others reported no display; the agent file should say which it is. The night10 coder's hand-back did not arrive three times ("stopped with background work still running"); a journal file under `.handover/` worked.
- **Tools.** `scene_viewer`: `--at` ignores times that are not multiples of 10 ms without a word; `--weapons` does not reach `--menu loadout`; `--arm-item protector` plus a throw places nothing (`--deployables` does); `--camera back` hides what happens in front of the ego and was the cause of four bad shots; there is no 2D mode, so five plans carry a "2D view" playtest step. `scripts/dependency-graph.sh --check` is red on main with 11 edges and therefore cannot gate; two coders forgot `scripts/dependency_rules.txt` until reminded. `collision_performance_test` flaked twice on a loaded machine.
- **Orchestrator.** Reviewer and critic were not rerun after documentation-only rounds or after small fixes the orchestrator could read itself (D4, D6, D9, D12); each is logged. The first screenshot batch was wrong in three of seven visual plans (night2, night8, night9) and needed a second one.

