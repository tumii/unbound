Next: D11, O3

# Damage model series (unattended)

Plans: `PLAN-damage-model-1-blasts` first; later parts as the developer marks them ready. Every part re-pins the kernel hash, so they run one at a time.

## Decisions

- D1 Plans of the series run strictly in sequence (each re-pins the kernel hash and builds on the previous part's constants), no second lane.
- D2 Part 1 changes balance values only; nothing a player sees changes shape (the loadout panel's numbers follow the tables), so it runs without an art critic. Its visible checks are P-WPN-63 and P-MOV-24.
- D3 `PLAN-damage-model-1-blasts.md` is trimmed to its "Out of scope / follow-ups" section with `Status: done` instead of deleted: part 2 and the planner handover cite it. Delete it when every part exists as a plan.
- D4 3b: under the contact rule an off-axis direct hit deals less than the TTK table's nominal head-on hit (up to 4 hp; impaler L needs one more bolt on a medium in `weapon_ttk_sim_test`, which aimed from the muzzle at the capsule centre). Decided: the test aims head-on (the table stays the head-on nominal figure); no closing-speed factor in the model.
- D5 3b: a heavier target raises the reduced mass, so a disc L direct hit on a heavy deals 1 hp over the light-based nominal figure (the plan accepts up to 3 hp). Decided: `weapon_ttk_sim_test`'s per-hit upper bound is the row's demand against the actual target (`directHitDemand` with the target's mass), the lower bound stays the nominal figure; exploding rows keep the capsule-centre aim (their blast check assumes full falloff).
- D6 Ran `PLAN-damage-model-3d-ball-nominal` although it answers O1 by a planner decision (the nominal figures take the bounce contact for always-bouncing rows), not the developer's: it changes shown numbers only, to match the simulation, and is easy to revert. O1 stays open for the developer to confirm.
- D7 `PLAN-damage-model-4a-contact-probe` and `PLAN-damage-model-5-melee-yields` run as two lanes at once: 4a changes only `tools/course_dims/` and leaves the kernel hash alone, so only plan 5 re-pins it; plan 1's "no second lane" (D1) holds only between parts that both change the simulation.
- D8 `PLAN-damage-model-4-probe` (throwaway measuring branch, coder only, never merged) runs beside plan 5's tester and reviewer: it merges nothing, so the kernel-hash sequencing of D1 does not apply.
- D9 `PLAN-damage-model-4-probe-6` names `Pair: low`, but it runs on the resumed probe coder (`coder`), which built the branch through rounds 1-5 and knows its switches and tools; a measurement round with no rule change, so the stronger variant costs little.
- D10 The probe branch `worktree-agent-a64e02b4157daf43d` (rounds 1-7, results in `tools/course_dims/probe_results/part4.txt` on it) is kept after 4b3 merged, although its plans said "until 4b3 is ready": deleting it drops unmerged measurement commits, so it goes with the developer's worktree cleanup (O2). Its seven probe plans are deleted from `docs/plans/`.

## Open points

- O1 Closed: the developer accepted D6 (the ball launcher's readouts show its bounce contact) and plan 5's one sword swing fewer on a fresh heavy (18 -> 17).
- O2 Leftover worktree directories and their `.git/worktrees/` entries (parts 1, 2 and 3b of this run and four older ones) could not be deleted inside the sandbox ("Device or resource busy"); git still lists none of them as live except the 3b one. Run `git worktree prune` and remove the empty `.claude/worktrees/agent-*` directories outside the sandbox.

## Plans

### PLAN-damage-model-1-blasts

One blunt constant κ = 1/16 hp per N·s; every blast row is push part plus yield (impulse payload pure push, discs half and half), the boom blaster's parts deal their full push damage, the impulse rating factor is 42 % and the physics projectile classes read the explosion table. One fix round corrected four player-facing texts that still said "half damage" or "no damage" (loadout panel, `PayloadType` docs, info page, tutorial popup) and dropped a test pinning an undocumented 2x ratio. Not photographed (no visual change, D2); crash, bounce and blunt direct-hit damage are halved as an interim until parts 3 and 4.

MERGED e676f12, 607 unit + 2 smoke tests green; kernel hash 0x036f5fc9f508a1c8.

- STATUS: touched: Current versions (kernel hash), Simulation core (damage bullet).
- issues: touched: `low-26-09-19-14` item (b) removed by the coder; no new issues (nits below go into the summary).
- PLAYTEST: touched: P-WPN-63 and P-MOV-24 added, P-MOV-08 head-on crash shares, P-HUD-09 impulse wording.
- KEYS: unchanged: no bindings.
- MAP: unchanged: seven headers modified, none added, moved or deleted.
- plan file: trimmed (D3).
- worktree and branch: removed; journals deleted.

Nits: the boom blaster smoke test accepts a per-event range (exact rule covered by unit tests); the formatter split the loadout impulse string at "a "; plan steps 1 and 2 were not rerun in isolation by the reviewer.

### PLAN-damage-model-2-round-masses

A round's mass is now per weapon (`roundMass`): bullets 0.04 kg, disc and shuriken rounds 4/5/6 kg by size; direct hits, the round pair pass and blast pushes on free rounds read it. Mergeable at the first review with nits only; the tester's one allowlist line went to the coder before review. Not photographed (no visual change).

MERGED 9e57e04, 609 unit + 2 smoke tests green; kernel hash 0x7a0520dae15194a9.

- STATUS: touched: Current versions (kernel hash), Simulation core (round mass).
- issues: touched: `nit-26-09-19-09` item (c) closed.
- PLAYTEST: touched: P-WPN-64 added, P-WPN-08 per-hit nudge.
- KEYS: unchanged: no bindings.
- MAP: touched: `round_mass` in `//unbound/common:weapon`'s extensions.
- plan file: deleted.
- worktree and branch: removed (an empty mount point may remain under `.claude/worktrees/`); journals deleted.

Nits: `bodyMass` / `body_at_launch` test helpers now return round mass; the smoke tolerance of 1 mm/s does not cover per-component rounding (told the planner); two flag tests compute the bullet mass from the body, equal today.

### PLAN-damage-model-3a-yields-and-contact

`Firing::hit_yield` on the 17 direct-hit rows and the two-body contact rule (`game/contact.hpp`), read by no production code yet; no behaviour change, kernel hash unchanged. Low pair; mergeable at the first review.

MERGED 3e6cc14, 610 unit + 2 smoke tests green; kernel hash unchanged (0x7a0520dae15194a9).

- STATUS: unchanged: no behaviour change.
- issues: unchanged: nothing deferred.
- PLAYTEST: unchanged: nothing visible.
- KEYS: unchanged: no bindings.
- MAP: touched: `contact.hpp` in `//unbound/game`.
- plan file: deleted.
- worktree and branch: removed; journals deleted.

Nits (passed to the planner): AC4 "no change under physics" contradicted the plan's own physics cross-check test; the one-shot bound and the yield-row list are pinned by the plan, not by a header.

### PLAN-damage-model-3b-direct-hits

Every direct hit is now the two-body contact rule (reduced mass, normal closing speed, 15 m/s dead zone) plus the row's yield, and pushes the target by the contact impulse; bounces use the body's restitution, shock rounds add their shock to the contact; rating, TTK and info page read the nominal hit on a light at rest. Two coder stops on `weapon_ttk_sim_test` were settled by D4 and D5; one test round closed the reviewer's should-fix (the shock "adds, not replaces" rule had no effective test) and removed duplicate tests, judged by the orchestrator without a second review. Closes the shuriken L one-shot decision (`high-26-11-03-02`): no direct hit one-shots a fresh light below 150 m/s closing speed.

MERGED 196ac50, 611 unit + 2 smoke tests green; kernel hash 0x180f6c0f73991707.

- STATUS: touched: Current versions (kernel hash), Simulation core (direct hits by contact plus yield; only melee keeps the penetration factor).
- issues: touched: `high-26-11-03-02` deleted (code link removed by the coder); `low-26-11-07-00` filed with its link in `game/direct_hit.hpp` (O1).
- PLAYTEST: touched: P-WPN-65 added; the shuriken line in the balance step points to it.
- KEYS: unchanged: no bindings.
- MAP: touched: `direct_hit.hpp` entry.
- plan file: deleted.
- worktree and branch: branch deleted; worktree removal incomplete (O2); journals deleted.

Nits: a formatter-broken Doxygen line in `damage.hpp` (`k_penetration_factor` brief); the first commit of the branch may not build the whole tree and steps 2 and 3 were red in between; a bouncy shock grenade hitting an agent unarmed is untested.

### PLAN-damage-model-3c-drop-hit-impulse

The weapons table no longer carries the design hit impulse; the ex-tip invariant now checks both directions (ex-tip rows exactly the exploding rows with a yield) after a contract-gap round that did not count against the budget; stale comments naming the field are gone. No behaviour change, kernel hash unchanged. Low pair; mergeable at the first review.

MERGED 40e3b93, 612 unit + 2 smoke tests green; kernel hash unchanged (0x180f6c0f73991707).

- STATUS: unchanged: no behaviour change.
- issues: unchanged: nothing deferred.
- PLAYTEST: unchanged: nothing visible.
- KEYS: unchanged: no bindings.
- MAP: unchanged: no header added, moved or deleted.
- plan file: deleted.
- worktree and branch: branch deleted, worktree removed (leftover directory, O2); journals deleted.

Nit: `tools/info_stats` still emits the JSON key `hit_impulse`, now carrying `nominalDirectHitImpulse` (told the planner).

### PLAN-damage-model-3d-ball-nominal

One predicate, `alwaysBouncesOffAgents`, decides "bounces off agents" for the simulation and the nominal figures; the ball launcher's nominal contact is now its bounce, so its shown knockback and per-shot damage match what a hit does. No simulation change, kernel hash unchanged. Low pair; mergeable at the first review, one comment-only round (a stale `weapon_ttk.hpp` sentence, a garbled `projectile.hpp` list item) judged by the orchestrator.

MERGED f24d63d, all gates green; kernel hash unchanged (0x180f6c0f73991707).

- STATUS: touched: Simulation core (nominal figures of always-bouncing rows).
- issues: touched: `low-26-11-07-00` closed (link removed by the coder).
- PLAYTEST: unchanged: shown numbers only; P-WPN-64 covers the ball.
- KEYS: unchanged: no bindings.
- MAP: unchanged: new functions in an existing header.
- plan file: deleted.
- worktree and branch: branch deleted, worktree removed (leftover directory, O2); journals deleted.

Nits: the formatter wrapped the `weapon_ttk.hpp` `impact_hp` comment after "nominal"; the plan's test contract left out the armor reduction in the ball-on-light case.

### PLAN-damage-model-4a-contact-probe

A deterministic headless probe (`tools/course_dims` `:landings`, `:contact_probe`) measures landings, wall hits and ski-on/off terrain runs through the real server tick under today's rule; baseline: without ski a ground run loses all speed within a few ticks, with ski the rolling run keeps 20-22 m/s. Low pair, run as a lane beside plan 5 (D7); mergeable at the first review; tool only, kernel hash unchanged.

MERGED aabab7e, 612 unit + 2 smoke tests green; kernel hash unchanged (0x180f6c0f73991707).

- STATUS: unchanged: tool only, no game behaviour.
- issues: unchanged: nothing deferred.
- PLAYTEST: unchanged: nothing visible.
- KEYS: unchanged: no bindings.
- MAP: touched: `tools/course_dims/` entry (`landings.hpp`, `contact_probe`).
- plan file: deleted.
- worktree and branch: see the cleanup line of the series.

Nits (passed to the planner): the test contract's `speed_min <= speed_start` contradicts the plan's own definition (speed_min over samples 1..last; the tester pinned `speed_min <= speed_end`); "a wall result does not depend on the floor" is untestable under `\pre map is probeMap()`; `landings.cpp` bounds check `near <= samples.size()` is always true.

### PLAN-damage-model-5-melee-yields

Melee hits are push part plus a per-weapon yield (sword 200, baton and lance 100); `k_penetration_factor` is gone and the speed lance's base derives from the same demand. Run as a lane beside 4a (D7); `main` (4a) merged into the branch and green before the merge. Mergeable at the first review; the loadout panel's melee numbers change, judged without an art critic like part 1 (D2), its visible check is P-WPN-66.

MERGED 3a48c76, 4 gates green (unit and smoke); kernel hash 0xde319081f9cae80e.

- STATUS: touched: Current versions (kernel hash), Simulation core (damage bullet, melee clause).
- issues: unchanged: nothing deferred.
- PLAYTEST: touched: P-WPN-66 added.
- KEYS: unchanged: no bindings.
- MAP: unchanged: no header added, moved or deleted.
- plan file: deleted; plan 1's melee follow-up removed.
- worktree and branch: see the cleanup line of the series.

Nit: `melee_table_test.cc` `SpeedLanceSwingsExactlyAsTheBlade` and its comment still claim "same Melee", though the lance's yield now differs (the assertions leave the yield out and hold).

### PLAN-damage-model-4-probe (not merged)

Throwaway branch `worktree-agent-a64e02b4157daf43d` (from 97122dc) with the part 4 contact rule and the ski turn; results in `tools/course_dims/probe_results/part4.txt` on that branch, handed to the planner. The branch stays until plan 4b is ready. Round 2 (`PLAN-damage-model-4-probe-2`, ski turn at contacts, head 1ae71d0): 90° ski landings now turn (wall at 60 m/s 19 % instead of 59 %), but the three tutorial pipe courses still fail unchanged, and the contact turn lifts skiers over caverns (two new volume-contact failures); handed to the planner. Round 3 (`PLAN-damage-model-4-probe-3`, diagnosis, head 86bfa74): the tick-start ski turn alone breaks the pipe courses (it cancels gravity's push into the floor every tick, so skiers float in the ski layer and are never grounded), the contact turn alone lifts the cavern skiers, and only both together remove the head-on ski wall damage. Round 4 (`PLAN-damage-model-4-probe-4`, approach ski field, head 398c155): the cavern, the head-on wall hit and two of three pipe courses pass, the pipe dash course still fails, and shallow ski approaches now float in the 0.5-2 m band and never land (five more ski tests fail). Round 5 (`PLAN-damage-model-4-probe-5`, the field stops at the safe closing speed, head 846b6a8): every ski landing lands again, the five ski tests pass, and only the heavy's pipe dash remains among the ski failures; the rest are the expected retargets (hash, landing, crash, fall kills). Round 6 (`PLAN-damage-model-4-probe-6`, head ab10b49): the field turns the 42 m/s heavy toward a sloped face at the hole's far end that it would have flown past, because it acts against the nearest surface in range rather than the one on its path. Round 7 (`PLAN-damage-model-4-probe-7`, hit prediction, head 4bf2951): the field acts only on the face the body would hit; every tutorial course passes and the suite fails only the six expected retargets.

### PLAN-damage-model-4b1-surface-contacts

Agent surface contacts, agent-agent crashes and round bounces off terrain and structures all follow the two-body contact rule (terrain infinite mass, e = 0.05 for agents, the body's restitution for rounds); a head-on surface hit is lethal from about 91 m/s for every suit, a light falling flat from 60 m loses about a quarter of its armor. No ski turn yet (4b3). One fix round, Doxygen only (the attach-work sentence, the round bounce's velocity order, two wraps; one pass-through lambda inlined), judged by the orchestrator without a second review; the tester added closure tests and corrected two of its own test comments. Order of the remaining part 4 plans (planner): 4b3 or 4b2 next, never both at once.

MERGED 86a99e0, 4 gates green; kernel hash 0xb3dac865516e2a2f.

- STATUS: touched: Current versions (kernel hash), Simulation core (damage bullet: surface, crash and round-bounce contacts).
- issues: touched: `low-26-10-03-02` closed by the coder; `low-26-10-01-09` (b) narrowed to the dash overcharge question.
- PLAYTEST: touched: P-MOV-25 added; superseded interim lines removed from P-MOV-07, P-MOV-08 and P-WPN-63.
- KEYS: unchanged: no bindings.
- MAP: unchanged: no header added, moved or deleted.
- plan file: deleted.
- worktree and branch: see the cleanup line of the series.

Nits: `k_structure_wall_max_normal_z` has no reader left (passed to the planner for 4b2); `stepProjectile` drops the `wall` parameter of `bounced`; two test tolerances are empirical margins for one tick of drag, stated as such in their comments.

### PLAN-damage-model-4b3-ski-approach-field

While ski is held and not jetting, a body heading into a surface it will really hit, facing its feet, is turned toward that surface's plane between 2 m and 0.5 m at 400°/s, keeping its speed, down to the 15 m/s safe closing speed (probe rounds 4-7's rule, written fresh from the plan). Probe rows match round 7 within 1 hp and 100 mm/s; rows without ski are byte-identical to 4b1. Kernel hash unchanged. The tester's allow line and a shared `wideFlatFloor` fixture went to the coder before review; mergeable at the first review.

MERGED 22a10a0, 4 gates green (614 unit + 2 smoke); kernel hash unchanged (0xb3dac865516e2a2f).

- STATUS: touched: Simulation core (damage bullet: the ski approach field).
- issues: unchanged: nothing deferred.
- PLAYTEST: touched: P-MOV-26 added (with the reviewer's wall-base observation); P-MOV-25's ski line points to it.
- KEYS: unchanged: no bindings.
- MAP: touched: `ski_approach.hpp` in `physics:sim`.
- plan file: deleted, with the seven probe plans (D10).
- worktree and branch: see the cleanup line of the series.

Nits: two orphaned test comments left by the fixture move (`surface_impact_test.cc` above `slopeDownX`, `ski_approach_step_test.cc` above `launch()`); a plumb box wall's normal turns an upright body by ~1e-14 m/s (no clamp, within contract); the nearest surface wins, so a wall beside a floor landing can take the field for a tick (P-MOV-26); the pre-commit clang-tidy cannot resolve mp-units for `src/unbound/testing/map_fixtures.hpp` (did not block).

### PLAN-damage-model-4b2-delete-old-landing-rules

The replaced energy-keeping landing and wall resolvers, the quartic landing hitpoints, the crash impulse and its dead zone, and the unread `k_structure_wall_max_normal_z` are deleted with their unit tests; scenario tests keep their absolute speeds as literals. No behaviour change, kernel hash unchanged. Low pair; the tester judged every deleted test to cover only deleted functions; mergeable at the first review.

MERGED 63a0570, 4 gates green (614 unit + 2 smoke); kernel hash unchanged (0xb3dac865516e2a2f).

- STATUS: unchanged: no behaviour change; it names none of the deleted symbols.
- issues: touched: the `26-10-01-09` link moved onto `overchargeAfter` by the coder (the issue is now only the dash overcharge question).
- PLAYTEST: unchanged: nothing visible.
- KEYS: unchanged: no bindings.
- MAP: touched: `impact_damage.hpp` description.
- plan file: deleted; plan 1's follow-ups trimmed to the rename, the deviation file and the flag conc item.
- worktree and branch: see the cleanup line of the series.

Nits: the "well below" / "between 0.3 and 0.6 of `surfaceLethalClosingSpeed`" comments beside the literal scenario speeds (37.1, 39.75 m/s) are true today (0.41, 0.44) but checked by no assertion; a pre-existing `//:` without a space in `force_damage_smoke_test.cc`.

## Points of attention

- Plans: steps that couple a model reader and the simulation (3b steps 2 and 3) cannot be green one by one; plan them as one commit. Test contracts should derive tolerances from rounding (part 2) and word acceptance criteria as "no production change" when a physics test is expected (3a).
- Plans: a closing-speed or geometry premise in a sim test (3b's off-axis aim, the heavier target) is worth stating in the plan; both cost a coder stop.
- Agent files: reviewers repeatedly caught player-facing or Doxygen sentences made false outside the plan's file list; briefing the coder to grep for them up front removed that class after part 1.
- Tools: worktree removal inside the sandbox leaves busy mount points and `.git/worktrees/` entries (O2); a `git` command run from such a leftover directory works on a broken index, so check `git rev-parse --show-toplevel` before staging.
- Tools: the hand-back channel refused a second report from a resumed coder once; the `.handover/*-report.md` fallback covered it.
