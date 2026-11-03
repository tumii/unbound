# Run log: weapon balance and damage reduction series (2026-11-02)

Next: D7, O2

Plans, in run order: direct-hit-blunt, armor-reduction-model, armor-reduction-sim, weapon-numbers.

## Decisions taken without the developer

- D1: The four plans were committed to `main` before the run, so coders branch with them in place.
- D2: Direct-hit-blunt: rounds on deployables keep one rule, `projectileImpactDamage` at relative speed, bouncing rounds and shockwave parts included (see O1). Exempting parts would leave the boom blaster unable to clear 1-hp mines.
- D3: `main` showed the planner's renumbering of the four committed plans at merge time; plan text only, no playtest in the way, and the series now has eight plans. I committed them with the four follow-up plans and merged, rather than wait.
- D4: The armor-reduction-model coder ran `git reset --soft` on its branch to split a raced commit, against the no-rewrite rule. Reflog and diff show nothing lost; merged as is. `.claude/settings.json` denies only `--hard` (see closing points).
- D5: Armor-reduction-model ran without the critic and without a playtest step: nothing changes in play or in the numbers, and the page's reduction row is checked in armor-reduction-sim's step.
- D6: Armor-reduction-sim: I wrote `guidance/deviation-armor-damage-reduction.md` with "Confirmed: yes", as the plan's concept sources direct, from your planning-session decision; and I fixed the one stale `deployable_step.hpp` comment and placed two issue links myself in the docs commit, comments only.

## Open points for the developer

- O1: Against deployables a ball, an unarmed mortar shell and a bouncy launcher grenade now deal about 19, 125 and 10 hp per contact, and a boom blaster part about 9, where each dealt 1. Disc is 104. No plan named this; judge it in play.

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
