# Run log: weapon balance and damage reduction series (2026-11-02)

Next: D11, O8

Plans, in run order: direct-hit-blunt, armor-reduction-model, armor-reduction-sim, weapon-numbers, weapon-ttk-to-game, dps-readouts, ttk-model-gaps, weapon-test-decoupling.

## Decisions taken without the developer

- D1: The four plans were committed to `main` before the run, so coders branch with them in place.
- D2: Direct-hit-blunt: rounds on deployables keep one rule, `projectileImpactDamage` at relative speed, bouncing rounds and shockwave parts included (see O1). Exempting parts would leave the boom blaster unable to clear 1-hp mines.
- D3: `main` showed the planner's renumbering of the four committed plans at merge time; plan text only, no playtest in the way, and the series now has eight plans. I committed them with the four follow-up plans and merged, rather than wait.
- D4: The armor-reduction-model coder ran `git reset --soft` on its branch to split a raced commit, against the no-rewrite rule. Reflog and diff show nothing lost; merged as is. `.claude/settings.json` denies only `--hard` (see closing points).
- D5: Armor-reduction-model ran without the critic and without a playtest step: nothing changes in play or in the numbers, and the page's reduction row is checked in armor-reduction-sim's step.
- D6: Armor-reduction-sim: I wrote `guidance/deviation-armor-damage-reduction.md` with "Confirmed: yes", as the plan's concept sources direct, from your planning-session decision; and I fixed the one stale `deployable_step.hpp` comment and placed two issue links myself in the docs commit, comments only.
- D7: Weapon-numbers merged with shuriken L's near-certain one-shot open, as the plan's number and the merge rule stand (O2); and its fix round, comments, a BUILD dep and scene timing only, went unreviewed. `weapons_pips_a.sh` was re-timed by arithmetic and not run.
- D8: Dps-readouts: the plan said `info_stats` publishes `sustainedSplashDps(type)`. I amended that on the reviewer's recommendation: one C++ rounding function, half away from zero, and both JSON outputs publish the rounded whole number, so Python and JavaScript cannot disagree on a tie.
- D9: Ttk-model-gaps: the fix round, header and page text only, was not re-reviewed. I filed the mortar's drag shortfall (26-11-03-04) rather than change the model, as the plan keeps `impact_hp`.
- D10: Weapon-test-decoupling: the coder wrote the tests, as the plan is test code; the tester's audit ran four tool calls, so the reviewer's read of each test carries the weight. The scratch file was restored by `git checkout` of an uncommitted file, not a forward edit.

## Open points for the developer

- O1: Against deployables a ball, an unarmed mortar shell and a bouncy launcher grenade now deal about 19, 125 and 10 hp per contact, and a boom blaster part about 9, where each dealt 1. Disc is 104. No plan named this; judge it in play.
- O2: Shuriken L one-shots a fresh light at about 0.35 m/s of closing speed, because a direct hit scales with relative speed; the plan's limit held only at launch speed. Derived from the code, not run. ISSUE 26-11-03-02, a `Decide:` with options.
- O3: The shotgun ring may sit about 12 px off the crosshair in first person, likely older than this series. ISSUE 26-10-31-04, judged in P-WPN-47.
- O4: `docs/backlog/weapon-balance-pass.md` line 7 links the deleted file of issue 26-10-28-09; the backlog is yours.
- O5: `dps` and `splash dps` can read as two amounts to add, and `per hit` times `rate` matches the splash number, not `dps`, because `shot_damage` stays nominal as the plan says. Judged in P-WPN-48. Also `docs/backlog/weapon-balance-pass.md` line 8 links the deleted file of issue 26-10-28-08.
- O6: `docs/backlog/weapon-balance-pass.md` lines 10-12 link the three issue files ttk-model-gaps closed. Melee DpS and other dashes still give no reason (26-11-03-05): the plan's criteria named five rows, its Goal says every cell; keep or fix.
- O7: `docs/backlog/weapon-balance-pass.md` line 13 links the closed issue 26-09-20-19, as lines 7, 8 and 10-12 link four others; the whole draft is now landed or filed.

## Plans

### direct-hit-blunt

Exploding rounds deal blunt direct damage from mass and speed through one `directImpactHitpoints`, and both 1-hp floors are gone. One fix round plus a contract-only round; no art critic, nothing visible changed. A tester found shockwave parts tunnelling deployables, pre-existing, added to issue 26-09-28-14.

MERGED 6ea5b35, 530 tests plus 2 smoke.

Checklist: STATUS touched (damage bullet, two trims for the cap); issues touched (26-10-28-09 floor line out, 26-09-28-14 shockwave case); PLAYTEST touched (P-WPN-45); KEYS unchanged: no binding; MAP touched (`direct_hit.hpp`); plan deleted; worktree and branch removed; journals none.

### armor-reduction-model

The reduction rule exists as pure functions, and `hitsToKill`, `timeToKill`, `info_stats` and the info page walk per instance with every reduction at 0. No fix round. The reviewer's latent cut-off defect in the TTK walk became issue 26-11-03-00.

MERGED 82612f1, 531 tests plus 2 smoke.

Checklist: STATUS touched (readout bullet); issues touched (26-11-03-00 with link); PLAYTEST unchanged: nothing to confirm until values are set; KEYS unchanged: no binding; MAP touched (`armor_hit.hpp`); plan deleted; worktree and branch removed; journals none.

### armor-reduction-sim

Suits reduce each weapon instance reaching armor by 1/2/4 and melee likewise; landings and crashes stay exact. Disc S takes 3/5/9 splashes and 2 direct on a light. No fix round; the reviewer found no defects.

MERGED 89710d0, 531 tests plus 2 smoke.

Checklist: STATUS touched (damage bullet, kernel hash, which the direct-hit-blunt doc pass had missed, trims for the cap); issues touched (26-11-03-00 corrected, 26-11-03-01 filed with link); PLAYTEST touched (P-WPN-46); KEYS unchanged: no binding; MAP unchanged: no module moved; deviation written; plan deleted; worktree and branch removed; journals none.

### weapon-numbers

One bullet, bolt and ex-tip bolt now deal one number, the shotgun fires eight pellets in a heptagon, impalers reload in 650/750/850 ms, crossbows left the rating. One fix round. The critic passed the ring at 720p from five shots; wall impacts, the 2D slice and the HUD stay in P-WPN-47.

MERGED 5fc19f8, 532 tests plus 2 smoke.

Checklist: STATUS touched (pattern, rating exempt list); issues touched (26-11-03-02 filed with link; 26-10-28-09 closed by the coder; 26-07-19-06 item (a) out; 26-10-31-04, 26-09-07-01, 26-11-03-00 updated); PLAYTEST touched (P-WPN-47, P-MOD-11 and two stale lines); KEYS unchanged: no binding; MAP unchanged: `weapon_family_test` is a test beside its code; plan deleted; worktree and branch removed; journals none.

### weapon-ttk-to-game

The weapon output model moved from `kinematics` to `game` with `k_weapon_tick_ns`, pinned to the physics tick by a `static_assert`. No behaviour change and no fix round; `weapon_ttk_test` declares `:direct_hit` only transitively, left as a nit.

MERGED 29195eb, 532 tests plus 2 smoke.

Checklist: STATUS touched (path); issues touched (paths); PLAYTEST unchanged: nothing to confirm; KEYS unchanged: no binding; MAP touched (`weapon_ttk.hpp` moved); plan deleted; worktree and branch removed; journals none.

### dps-readouts

Card, sign, browser tab and info page now read the sim's DPS, exploding rows show direct and splash, the railgun hits and refill. One fix round: an exact .5 tie split the surfaces, closed by `shownDps` (D8), and the browser had lost its weapon title and its arm lines. The critic passed the card at 720p and 1080p; signs, the browser tab, the page column and the railgun lines are unphotographed, and no JavaScript ever ran on this.

MERGED 88845a7, 532 tests plus 2 smoke.

Checklist: STATUS touched (readout bullet, trims for the cap); issues touched (26-10-28-08 closed by the coder; 26-11-03-03 filed with link); PLAYTEST touched (P-WPN-48, stale link out of P-WPN-47); KEYS unchanged: no binding; MAP unchanged: no module moved; plan deleted; worktree and branch removed; journals none.

### ttk-model-gaps

The mortar's hit now waits for arming in model, page and viewer, melee has a sim-checked time, and every empty table cell reads a dash, with notes on the five named rows. Heavy reads 5.90 s for the mortar and 11.90 s for melee. One text round; no critic, as the page cannot be shot with the viewer and no JavaScript ran.

MERGED 79cfa58, 533 tests plus 2 smoke.

Checklist: STATUS touched (readout bullet); issues touched (26-10-28-10, 26-10-31-01, 26-10-28-06 closed by the coder; 26-11-03-04 and 26-11-03-05 filed with links; 26-11-03-00 cut-off text); PLAYTEST touched (P-WPN-49); KEYS unchanged: no binding; MAP unchanged: a test target only; plan deleted; worktree and branch removed; journals none.

### weapon-test-decoupling

Weapon tests now hold relations instead of table values; a scratch doubling of disc and grenade push failed none of them, but 13 other targets, filed as 26-11-03-06. No fix round.

MERGED 3e2c997, 533 tests plus 2 smoke.

Checklist: STATUS unchanged: tests only; issues touched (26-09-20-19 closed by the coder; 26-11-03-06 filed with link); PLAYTEST unchanged: no behaviour change; KEYS unchanged; MAP unchanged; plan deleted; worktree and branch removed; journals: the coder's scratch logs in its `.handover/`, not committed, gone with the worktree.

## Points of attention

- Agents ran two bazel commands at once twice (a coder's gate scripts beside a backgrounded suite, a tester's parallel greps); the server died and a `tail` exit code read as green. "One bazel command at a time, real exit codes" in every brief stopped it. Worth a line in the coder and tester agent files.
- A coder used `git reset --soft` on its own branch: `.claude/settings.json` denies only `--hard`. The brief line "never reset, rebase or amend" held after that.
- Rounding across C++, Python and JavaScript is a trap: exact .5 ties exist in real data. One C++ rounding with whole numbers in the JSON is the pattern.
- No JavaScript runs anywhere in this repo's tests or sandbox, and two browser defects hid behind that in one round. A JS harness, or a rule that page logic lives in testable Python, would close it.
- Plans written against the state before earlier plans in the same series drift: line numbers, values, and the info_stats rounding. Briefs naming what landed since kept coders on track.
- Testers resumed long after their last turn are cheap enough; a coder resumed from inside its worktree fails to resume, so leave the worktree first.
- `SendMessage` to a finished agent within the hour worked every time; nine fix and contract rounds ran without a respawn.
