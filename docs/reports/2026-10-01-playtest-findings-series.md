# Run log 2026-10-01: the playtest-findings series (4 plans)

Next: D15, O3

Started on the developer's word ("go orchestrate the just landed plans"). Four plans carry `Status: ready`, drafted from `docs/backlog/housekeeping.md` "playtest findings 10-01". Order from the plans' own parallelism lines:

1. PLAN-weapon-warmup (High pair), in parallel PLAN-2d-capsule-world (disjoint file sets)
2. PLAN-respawn-flow after PLAN-2d-capsule-world (both touch `render/hud.cpp`)
3. PLAN-large-weapon-rail (High pair) after PLAN-weapon-warmup (both touch `animation/weapon_motion.hpp`)

## Decisions (D)

- D1 PLAN-2d-capsule-world D2 asks the orchestrator to edit `docs/TARGET.md`; the orchestrator never writes TARGET.md, so the wording goes to the developer as O1.
- D2 PLAN-2d-capsule-world gets no art critic: the scene viewer drives only the 3D backend and cannot set a slice frame, so nothing the plan changes can be photographed. The plan's four playtest steps carry it.
- D3 Merged with the developer's backlog edits uncommitted on main (`docs/backlog/housekeeping.md`, two new drafts): they are human-owned planning files the merges never touch, not playtest changes; the orchestrator leaves them uncommitted.
- D4 PLAN-respawn-flow gets no art critic: the scene viewer cannot show a kill-cam or a follow switch (the plan says so), and criterion 7's four in-game screenshots need an interactive game; they become a PLAYTEST step, named as unphotographed.
- D5 PLAN-respawn-flow went to the tie-breaker after two rounds whose "death edge pending" guards kept misreading the held re-spawn body (F2 -> R1 -> R5, the same finding reworded). reviewer_high's brief accepted in full: the skip gate is purely time-based; `land_after_death` opens the spawn screen only when no body was published this frame or last; a new `KillCamInput::k_gated` verdict (deviation from the plan's "gated -> k_ignore") so the gate lives only in the classifier; K re-holds at the remembered spot also while the death's held re-spawn is in flight (also in play during the grace, a side effect the developer may veto).
- D6 Weapon-warmup's merge turned main red (respawn-flow's new smoke test used the moved `intents.fire_held`); fixed forward through the same coder_high (`f3a2b9e`, merged `b467a48`), no revert.
- D7 PLAN-large-weapon-rail: the art critic's −30° overhang of the claws past the rail's end (disc launcher L, ex-tip impaler L) is accepted under the plan's level-aim reach promise and filed, not fixed.
- D8 PLAN-unify-force-damage started in parallel with the rail's fix round, ahead of the armor plan the developer listed before it (that plan does not exist yet; file sets disjoint). The developer's skiing note went into the coder's brief.
- D9 PLAN-large-weapon-rail merged with reviewer_high's open risk R1 (claws vs stowed chaingun M) measured after the merge by a throwaway probe: ≥ 68 mm, no overlap.
- D10 PLAN-unify-force-damage gets no art critic: it changes gameplay numbers the viewer cannot judge; its one render change (debris blast taper) goes to PLAYTEST.
- D11 PLAN-thruster-pods: the art critic's blocker (light shoulder flames through the helmet) was fixed by drawing flames at the outlet's width; the width-aware clearance check that would have pinned it fails every suit by a few mm against geometry the plan fixed, so it was not adopted (axis-only, as the plan says) and is filed for the planner; reviewer_high's "flame width in two modules" (R1) went to ISSUES instead of a third round.
- D12 The developer extended PLAN-unify-force-damage while its coder was running (scope item 9 loadout panels, step 4's `meleeHitArmorDamage`, flag blast degradation accepted). Steps 1–5 and 7 merged as reviewed; the extension was committed (`51e16f9`) and runs as a follow-up coder on the same plan, which stays in-progress.
- D13 PLAN-unify-force-damage panels: native per-hit and knockback round with llround to match the browser's Math.round (reviewer finding: 810.5 printed 810 vs 811); the art critic's blast-line wrap was fixed with non-breaking spaces between value and unit.
- D14 The armor plan the developer listed ("thrusters, then armor, then damage") never appeared during the run; damage ran without it (D8).

## Open points (O)

- O1 (CLOSED: the developer had already committed it in `ba6d709`, TARGET.md line 11 "low visual fidelity (capsule+utility arm, no advanced modelling or animation)") TARGET.md, "2D slice view" bullet: add verbatim "presentation is a capsule world: suits are capsules (no body, mesh, hands or debris), the utility arm is drawn, weapons float at their poses without carrier or human arms" (PLAN-2d-capsule-world D2). Developer to paste, or tell the orchestrator to.
- O2 (CLOSED, developer: fine, same language as the grenade throw. Orchestrator's note from the 1080p crops: the spin fill is the same yellow as "loaded", not grey; a cold gun shows a full yellow bar that drops to a yellow sliver on fire) Chaingun HUD bar: a full weapon-row bar means both "cold" and "full spin", and it jumps from ~20 % to full at the end of the coast (art critic, `/tmp/unbound_sv/weapon-warmup/spin_m_first_hud_1280x720/650.png`, `2290.png`, `2470.png`). The plan prescribed it; keep, or give a cold gun an empty bar? (ISSUES "Weapon-warmup leftovers" (b))

## Plans

### PLAN-2d-capsule-world

The 2D view draws every suit as a capsule with floating weapon boxes and the utility arm; body, hands, laser box, debris and body motion are gone from the 2D backend (273 lines deleted), and the compass is hidden in slice frames. One comment-only fix round (stale `slice_view` Doxygen); reviewer mergeable, tester found no gaps; no art critic (D2).

MERGED `a9cc4e4`, 304 tests + smoke green, unused-deps clean.

- STATUS: touched: new "The 2D slice view is a capsule world" after "Death debris"; the suit-body lines.
- ISSUES: touched: new "2D-capsule-world leftovers"; "2D ego trail → thruster effect" closed as superseded.
- PLAYTEST: touched: §GP 1016-1019.
- KEYS: unchanged: no binding.
- MAP: touched: `:suit_model`, `:debris`, `:hand`, `:body_motion_drive` lines (no header added, moved or deleted; diff shows M only).
- Plan file: deleted (fully landed).
- Worktree and branch: removed.
- Journals: none.

### PLAN-respawn-flow

The kill-cam is locked for `min(1 s, respawn_delay - 1 s)`, then every exit lands in play on the held body (spawn screen only via K/M/N or when nothing was held), and a followed player's name is announced big and centred. Two fix rounds left the "death edge pending" guard wrong both ways (F2 -> R1 -> R5); the tie-breaker made the gate time-only, added `KillCamInput::k_gated`, and made `land_after_death` read body presence (D5). reviewer_high mergeable; no art critic (D4); main.cpp wiring is untested, so PLAYTEST §GQ is the real check.

MERGED `9336f41`, 305 tests + smoke green, unused-deps clean.

- STATUS: touched: new "Respawn flow" after "Kill-cam".
- ISSUES: touched: new "Respawn-flow leftovers"; closes nothing.
- PLAYTEST: touched: §GQ 1020-1026; §FI 876, 878, 879 marked superseded.
- KEYS: touched: the kill-cam paragraph (gate, skip into play, screen keys after the gate).
- MAP: touched: `ui:follow_announcement` (one header added: `ui/follow_announcement.hpp`).
- Plan file: deleted (fully landed).
- Worktree and branch: removed.
- Journals: none.

### PLAN-weapon-warmup

Chainguns spin up (250/500/750 ms) and down in the sim, gated server-side, with barrels and a HUD row bar following the spin; the wrist laser needs 100 ms of held V, and the large carrier's laser waits 100 ms after the draw; fire level on the wire, format 58. One fix round (an unused test dep and test nits); art critic no blockers after one extra batch proved the post-draw laser delay; the merge turned main red against respawn-flow's new smoke test, fixed forward (D6).

MERGED `a77aeea` (+ fix-forward `b467a48`), 307 tests + smoke green, unused-deps clean.

- STATUS: touched: new "Weapon warm-up" before "Laser ballistic aim".
- ISSUES: touched: new "Weapon-warmup leftovers"; closes nothing.
- PLAYTEST: touched: §GR 1027-1032.
- KEYS: unchanged: no binding changed (V and fire keep their keys).
- MAP: touched: `physics/wrist_laser.hpp` (added), `unbound/common/weapon/spinup.hpp` (added), `weaponSpinup`.
- Plan file: deleted (fully landed).
- Worktree and branch: removed.
- Journals: none.

### PLAN-large-weapon-rail

Large weapons carry a flat rail instead of a trigger box, and the heavy's large arm ends in static claws the gun slides through on the draw. One fix round: the hanging clearance check had silently lost large weapons; making it see the rail hit the plan's stop condition (rail 1.56 mm from the medium stow), resolved by the developer (rail: no overlap only). reviewer_high mergeable, art critic mergeable after two batches (rail legibility and claw breadth are the developer's art calls).

MERGED `2b12a6a`, 308 tests + smoke green, unused-deps clean.

- STATUS: touched: new "Large weapons ride a rail" before "A movable rig".
- ISSUES: touched: new "Large-weapon-rail leftovers"; closes nothing.
- PLAYTEST: touched: §GS 1033-1037.
- KEYS: unchanged: no binding.
- MAP: touched: `suit/rail_claw.hpp` (added), `:carrier_arm` (`railClawAnchor`, modelling:weapon dep), `:gripper` (`railClawPose`, deps).
- Plan file: deleted (fully landed).
- Worktree and branch: removed.
- Journals: `.handover/large-weapon-rail.md` and the M1 patch folded (MAP, ISSUES, this entry) and deleted with the worktree.

### PLAN-thruster-pods

Thrusters became gimballed pods (shoulder pods on the pack top, a V of mains, boot pods) that aim their exhaust per role and idle at rest, with an axis clearance rule over every suit, pod and direction. Two fix rounds: build hygiene and an own `animation:thruster_firing` target, then flames narrowed to the outlet after the art critic saw the light's shoulder flames cut its helmet (D11). reviewer_high and art critic mergeable.

MERGED `6d37528`, 308 tests + smoke green, unused-deps clean.

- STATUS: touched: new "Gimballed thruster pods" before "Large weapons ride a rail"; deep-plates nozzle note.
- ISSUES: touched: new "Thruster-pods leftovers"; closes "Deep-plates leftovers" (b), (c); narrows "Suit-body-model leftovers" (a).
- PLAYTEST: touched: §GT 1038-1046.
- KEYS: unchanged: no binding.
- MAP: touched: `animation:thruster_firing` (new target, contents; no header added or moved, `thruster_firing.hpp` changed target).
- Plan file: deleted (fully landed).
- Worktree and branch: removed.
- Journals: `.handover/thruster-pods.md` and the width-aware patch/diagnosis folded (ISSUES (b), this entry) and deleted with the worktree.

### PLAN-unify-force-damage (steps 1–5, 7)

Every hitpoint now comes from momentum: blunt contacts at κ per N·s, penetrating hits at κ·P, one blast falloff for push and damage plus explosive damage for explosive payloads, direct hits and melee push; damage_percent gone, format 59. Two fix rounds (contract text, missing plan tests, debris falloff by the orchestrator's call); reviewer mergeable; no art critic (D10). The developer's panel extension follows (D12).

MERGED `1e63f1b`, 310 tests + smoke green, unused-deps clean.

- STATUS: touched: new "Damage from momentum" before "Weapon warm-up".
- ISSUES: touched: new "Unify-force-damage leftovers"; "Physical-damage leftovers" (a) moot, "Chaingun-mass-mortar-unique leftovers" (g) resolved.
- PLAYTEST: touched: §GU 1047-1054 (panels step follows).
- KEYS: unchanged: no binding.
- MAP: touched: `game:damage`, `physics:impact_damage` (no header added, moved or deleted).
- Plan file: kept until step 6 landed, then deleted.
- Worktree and branch: removed.
- Journals: none.

### PLAN-unify-force-damage (step 6 and step 4's `meleeHitArmorDamage`)

The loadout panels, native and browser, show knockback on every ranged card, armor damage and knockback on both melee cards and a grenade blast line, all from the sim's functions. Two fix rounds (native/browser rounding, value-unit wrap); reviewer and art critic mergeable.

MERGED `73a8ab2`, 310 tests + smoke green, unused-deps clean.

- STATUS: touched: "Damage from momentum" (panels, design link).
- ISSUES: touched: "Unify-force-damage leftovers" (i)-(n).
- PLAYTEST: touched: §GU 1055 (panels).
- KEYS: unchanged: no binding.
- MAP: touched: `game:damage` dependents (no header added, moved or deleted).
- Plan file: deleted (fully landed).
- Worktree and branch: removed.
- Journals: none.

## Points of attention

- **Plans:** two plans had test contracts or acceptance lines no header could back (respawn-flow's "gated → k_ignore" API, unify-force-damage's AC13 edge list); one plan's clearance criterion (thruster-pods, axis only) let a visible clip through that only the art critic caught. Plans whose criteria are geometric should name the drawn width, not only the axis.
- **Plans edited mid-run:** the developer extended PLAN-unify-force-damage while its coder ran; committing plans to main before a coder starts (as done at the series start) made the extension visible as a diff. A plan should be committed before its coder is spawned, always (the damage plan was spawned before it was committed and needed a fast-forward).
- **Parallel merges:** weapon-warmup and respawn-flow each passed alone, and main went red on their combination (a moved field used by the other's new test). A `git merge-tree` dry run does not catch semantic conflicts; running the suite on the merge before committing it, or merging the older branch's tip into the newer worktree first, would.
- **Tools:** the session can stand in only one worktree; a tester spawned for another worktree cannot write there (one wasted spawn). The scene viewer cannot show 2D, a kill-cam, a follow switch, a camera target offset or a close orbit (dolly clamps at ~2 m), and `--menu loadout` ignores `--weapons`/`--grenade` (use a throwaway UNBOUND_CONFIG_DIR). Three plans' pictures were limited by this.
- **Agents:** the tie-breaker resolved the one impasse (respawn-flow) in one pass; the art critic caught the only visible defect of the series (thruster flames through the light's helmet) after all tests passed.

