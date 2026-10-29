# Run log: post-playtest fix series (2026-10-29)

Next: D9, O2

Plans, in merge order: attach-hum, playtest-ui-quick, boom-blaster-range-damage, tutorial-course-tweaks, render-fps-cap; further plans as the developer marks them ready.

## Decisions taken without the developer

- D1: One plan at a time (the developer asked for a slow token burn). Order: the two `Pair: low` plans first, then boom-blaster-range-damage before tutorial-course-tweaks (both name the boom blaster), render-fps-cap last.
- D2: No debt-critic run offered: the last one (2026-10-21) is within two weeks.
- D3: Committed the ten untracked plans to `main` (five ready, five draft) so the worktrees branch with them; the commit message says "thirteen", which is wrong (ten).
- D4: Filed the two playtest findings tutorial-course-tweaks hands to the orchestrator: issues 26-10-29-05 (crater flicker on NVIDIA) and 26-10-29-06 (own shots silent on the tutorial map), with code links.
- D5: Merged playtest-ui-quick while the planner had uncommitted plan files on `main` (PLAN-browser-server-address edited, two new plans); plan files only, no conflict. Later merges check `git status` first and go ahead when only `docs/plans/` is dirty.
- D6: Playtest-ui-quick's art-critic should-fix (no classic-map shot) closed by one `katabatic_t2` shot I looked at (small structures, no glow) and the `_t2` map named in P-HUD-23; its two contrast notes appended to issue 26-09-05-02 (d).
- D7: Boom-blaster round 1 was comments and Doxygen only (history wording in a test comment, the damage share named instead of "a tenth", a reflowed `\pre`); not re-reviewed, not counted against the budget.
- D8: No art-critic pass on boom-blaster-range-damage: no render code changed; the longer, larger wave is covered by P-WPN-30.

## Open points for the developer

- O1: `guidance/deviation-boom-blaster-push-only.md` still describes the boom blaster as push-only with a damage toggle; it now always deals 10 % of the blunt rule's hitpoints per push. The wording is yours to update (human-owned).

## Plans

### attach-hum

The wall-lock hum is a 98 Hz low-passed tone (350 Hz) at gain 0.10, below the ski loop and the jet; one contract test pins that relation (written by the coder, audited and kept by the tester). Reviewer: mergeable, two nits (the test's 0.5 s / 0.25 s window comes from the plan; "low-passed" in the Doxygen is not measurable). No art critic (audio only).

MERGED b8c7092, 501 tests + 2 smoke.

Checklist: STATUS touched: sound bullet (attach hum); issues unchanged: none deferred, 26-07-09-03 stays open; PLAYTEST touched: P-AUD-16 added (the plan's two steps merged), P-AUD-11/12 line break fixed; KEYS unchanged: no bindings; MAP unchanged: `voice.hpp` modified only; plan deleted; worktree and branch removed below; no journal.

### playtest-ui-quick

F3's Profile window opens collapsed once per run, the HUD minimap and 2D bird's-eye draw structure rims as the darkened fill (no authored neon outline), and the loadout screen defaults to L (code, `default.input.cfg`, join prompt hint; an agreement test pins the three together). Reviewer: mergeable, nits (agreement test lives in `app/` because config may not depend on ui; a file-level comment). Art critic: mergeable, no blockers; taste: rims vanish on near-black fills (issue 26-09-05-02 (d)).

MERGED 2b74557, 502 tests + 2 smoke.

Checklist: STATUS touched: loadout line (L), profiling bullet (collapsed), HUD section (flat overview rims); issues touched: 26-09-05-02 (d) note; PLAYTEST touched: P-HUD-22, P-HUD-23, P-CFG-25; KEYS touched: `bind_loadout_screen` L, tutorial paragraph; MAP unchanged: headers modified only, one new test target; plan deleted; worktree and branch removed below; no journal.

### boom-blaster-range-damage

The boom blaster flies 35 m (end radius 2.25 m, same growth per metre) and every push deals the row's `damage_percent` (10) of the blunt rule's hitpoints; the `shockwave_damage_percent` server key, its match plumbing and its `k_sim_rules` byte are gone (sim rules: phase and friendly fire, strict two bytes), replay format 3. The kernel hash did not change: its scenario never fires the boom blaster (issue 26-10-29-07). Reviewer: mergeable, nits; round 1 fixed three of them (D7).

MERGED 6f63018, 502 tests + 2 smoke.

Checklist: STATUS touched: replay format, re-applied rules, boom blaster bullet, server keys, broadcasts; issues touched: nit-26-10-29-07 filed with link; PLAYTEST touched: P-WPN-30 rewritten (35 m, 10 %), P-WPN-33 deleted (its key is gone); KEYS unchanged: no bindings; MAP unchanged: headers modified only; plan deleted; worktree and branch removed below; no journal.
