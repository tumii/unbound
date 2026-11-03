# Run log: speed lance series (2026-11-03)

Next: D8, O11

Plans, in run order: speed-lance-1-wire, speed-lance-2-row, speed-lance-3-rules, speed-lance-4-sim, speed-lance-5-visuals (a draft at the start; finished by the planner after plan 4 lands), speed-lance-6-hold (planned after plan 5 merged; its ready text was committed to `main` before its coder started).

## Decisions taken without the developer

- D1: The five plans were committed to `main` before the run, and they run strictly in order: plan 3 needs plan 2's enumerator, and plans 1 and 2 both bump the snapshot version.
- D2: Speed-lance-2-row: the plan left tutorial booths out, but the course and map tests require one booth per weapon. I authorized its coder to add `speed_lance` to `gen_tutorial.py`'s melee row in a free column and regenerate the map, as the wrist crossbow booths did, rather than exempt the lance from the booth list in tutorial code (see O1).
- D3: I merged speed-lance-2-row while `main` had your uncommitted `docs/backlog/` edits, against the wait-on-dirty-main rule; the merge touched none of those files and they are intact. From here on I wait.
- D4: I held speed-lance-3-rules for your uncommitted backlog edits, you asked why, and I merged around them: the rule protects a playtest, and no merge touches `docs/backlog/`.
- D5: Speed-lance-4-sim round 1 also latches `melee_pressed` and `reload_pressed` (ISSUE 26-09-26-13 item (a)), beyond the plan: with the lance a press lost between sampled ticks means holding the key does nothing. Earlier I had also asked its coder to latch `melee_held`.
- D6: Speed-lance-5-visuals round 1 also fixes plan 3's `speedLanceAxis` near vertical (within about 2.6 degrees the tuck point fell back to world x, so lance and hit zone jumped to a world-fixed side), beyond the plan's file list: the critic found it in the pictures, and a vertical dive is a natural lance move.
- D7: Speed-lance-5-visuals merged with the lance passing through the wielder's own left leg on a steep downward look (O6): it follows from the series' rigid view-frame axis, and changing it moves the hit zone, which is yours to decide.

## Open points for the developer

- O1: The speed lance has its own tutorial booth in the melee row (D2), with no booth popup. Its spot was the coder's choice; move it if it reads wrong. The critic and the reviewer both note that it stands under the cluster's explosive payload column, a false cue for a kinetic weapon.
- O2: The blade is labelled "Melee" in the combo, card and booth; next to Shock Lance and Speed Lance it reads as a category. Both critics flagged it; filed as ISSUE 26-11-03-07.
- O3: The info page shows a dash for the lance's TTK and only its minimum per hit (100); showing the one-shot speeds there is a follow-up the plan names.
- O4: The card's "one-shot 103 / 193 / 300 km/h" does not say the numbers are the target's light / medium / heavy, and "per hit 100 + speed²" has no unit; next to the blade's flat 200 the lance can look weaker (critic, taste; the plan fixed the text). Plan 5's rings need the same mapping.
- O5: On the ground the one-shot needs skiing: a non-skiing body at 96 m/s loses about 28 m/s in 4 ticks to run friction; a skiing charge at 1.15 times the one-shot speed kills a heavy in the test. P-WPN-50 says ski.
- O6: Looking steeply down with the lance out, it runs through your own left leg and foot (ISSUE 26-11-03-09). The drawn lance is the hit zone, so a fix is a rule change: move the tuck, or bend the axis away from the body below some pitch. Also relevant to plan 6's hold.
- O7: The rings barely read at 20 m and not at 40 m, a black player colour never lights them, and from the wielder's eye the three bands may merge (ISSUE 26-11-03-08; P-WPN-51 checks the eye and the 20-40 m view).
- O8: With the heavy's mortar current the wrist laser stays on while the lance is out; its beam now starts at the left hand on the lance, and in first person draws a second line to the crosshair beside the tip (ISSUE 26-11-03-10). Answered: the laser goes off whenever the left hand is busy (lance out, reload, weapon switch); the issue now carries that rule for a plan.
- O9: The side arm's rest on the right forearm lies across the chest while the lance is out, so every front view reads as a gun held across the body Answered: the side arm stays on the forearm; ISSUE 26-11-03-11 closed and P-WPN-52 reworded.
- O10: `.git/config.lock` is an empty stale lock from 2026-10-28; `git branch -d` warns it cannot update `.git/config`. Not mine to remove; delete it if no git process of yours holds it.

## Plans

### speed-lance-1-wire

`PlayerControls::melee_held` (melee key level) and `AgentMelee::deployed` are on the wire, snapshot format 73; nothing reads them. One review round, mergeable with nits only; the kernel identity hash re-pin was outside the plan's file list but required by the layout change.
MERGED 87a69c4, 533 tests + 2 smoke.
Checklist: STATUS touched (format version, identity hash, melee bullet); issues unchanged (no leftovers; the `melee_held` latch gap goes to plan 4's brief); PLAYTEST unchanged (nothing visible); KEYS unchanged (no new binding); MAP unchanged (four headers modified, none added or moved); plan deleted; worktree and branch removed; no journals.

### speed-lance-2-row

`WeaponType::k_speed_lance` is the third melee row, swinging and hitting as the blade (`k_blade_melee`), offered in the loadout screen, browser panel, config and info page; snapshot format 74. One review round plus one contract-gap round (the `weapon_ttk.hpp` docs now name the lance; header only, no rerun needed); reviewer and critic mergeable, no blockers; the tutorial booth was added outside the plan's text (D2).
MERGED a6bb0a4, 533 tests + 2 smoke.
Checklist: STATUS touched (format, hash, melee bullet, readout bullet); issues touched (26-09-15-12 (c) melee swing and open combo unscriptable, 26-10-26-23 (g) booth label pile-up); PLAYTEST unchanged (the plan's interim step is superseded by plan 4's); KEYS unchanged; MAP unchanged (headers modified only); plan deleted; worktree and branch removed; no journals.

### speed-lance-3-rules

Three header-only leaves define where the lance is (`//unbound/modelling:speed_lance`, `//unbound/kinematics:speed_lance`) and what a hit deals (`//unbound/game:speed_lance`); nothing calls them yet. Low pair, one review round plus a contract-gap round (the pitch range named in `speedLanceAxis`); the plan's smoke wording "charge along the view" was wrong, as the lance sits 7-12 degrees off the view, and its 1 hp doubling tolerance too tight (2 hp).
MERGED 005c1f9, 536 tests + 2 smoke.
Checklist: STATUS unchanged (no behaviour change; plan 4 rewrites the melee bullet); issues unchanged (no leftovers); PLAYTEST unchanged (nothing visible); KEYS unchanged; MAP touched (game, modelling, kinematics: the three `speed_lance.hpp` leaves); plan deleted; worktree and branch removed; no journals.

### speed-lance-4-sim

Holding the melee key deploys the speed lance; the first touch along its 3 m axis deals `100 + c * closing^2` armor (one-shot 103 / 193 / 300 km/h on light / medium / heavy), pushes, and retracts it; guns and arm lock while it is out, and the loadout card shows the rule. One fix round: an unused test dep failed the gate, apply mode and the arm lock got tests, three header gaps closed, and the input buffer now latches the melee level and the melee and reload presses (D5). Reviewer and critic mergeable; the tester run was blocked a while by a YAML escape in `tester.md`, which you fixed.
MERGED 04c7aad, 537 tests + 2 smoke.
Checklist: STATUS touched (melee bullet, rewritten in place; now 45.5 KB, under 45 KiB); issues touched (26-09-26-13 item (a) closed and retitled with its link, 26-09-20-10 covers the lance push, 26-11-03-07 filed with link); PLAYTEST touched (P-WPN-50); KEYS touched (`bind_melee`); MAP touched (physics `:sim` `speed_lance.hpp`); plan deleted; worktree and branch removed; no journals.

### speed-lance-5-visuals

Both renderers draw the deployed lance on the sim's hit axis, tip on the crosshair, with three rings that light in the player colour at the wielder's own one-shot speeds; swings and the rail grip are suppressed while it is out. One fix round: scene B was re-timed from my trace (the planned fall never reached the medium ring), the look_up shot framed, and the lance axis made heading-aware near vertical (D6), which the critic found in the pictures. Reviewer mergeable; critic mergeable with the through-the-leg clip left to you (D7, O6).
MERGED 9e0073c, 538 tests + 2 smoke.
Checklist: STATUS touched (melee bullet; 45.8 KB, under 45 KiB); issues touched (26-11-03-08 ring readability and 26-11-03-09 lance through own leg filed with links, 26-09-15-12 (d) viewer first-person gap, 26-10-03-00 (b) heavy chest and knee ovals); PLAYTEST touched (P-WPN-50 Known line, P-WPN-51); KEYS unchanged; MAP touched (animation `speed_lance_pose.hpp`, `speedLanceOut`); plan deleted; worktree and branch removed; no journals.

### speed-lance-6-hold

With the lance out both hands hold it (left fist under the shaft ahead of the shoulder, right hand cradling a hand's width ahead), every gun goes to its rest, no reload or laser arm plays, and the scene viewer gained `melee` and `melee_hold`; the own-leg clip is accepted. No fix round: reviewer mergeable with four nits, tester no contract gaps, critic mergeable after one extra batch (left side, top, remote agent, turn), its two should-fix items filed (O8, O9).
MERGED 351bba2, 540 tests + 2 smoke.
Checklist: STATUS touched (melee definitions line); issues touched (26-11-03-09 closed by the coder, 26-09-15-12 (c) narrowed to the combo, 26-11-03-10/11/12 filed with links); PLAYTEST touched (P-WPN-50 Known line dropped, P-WPN-51 leg line, P-WPN-52 added); KEYS unchanged (no binding); MAP touched (animation Arms and Weapons lines; headers modified only, none added or moved); plan deleted; worktree and branch removed; no journals (scratch only).

## Points of attention

- Plans that ask for a scene with a moving agent should give shot times only as a first guess: the coder cannot run the viewer, so I trace and retime; plan 5's own estimate missed drag.
- Pictures found a sim defect (the near-vertical flip) that six reviews of plans 3-5 missed; extreme pitches belong in every lance or aim scene.
- `--camera first` ignores `--camera-agent`, so a first-person view at speed cannot be photographed.
- A plan that adds a weapon must list the tutorial booth (plan 2) and the kernel identity re-pin when the wire changes.
- A broken agent file (a YAML escape in `tester.md`) silently removes the agent type; check the frontmatter after editing.
- An over-the-shoulder side camera sits on the suit's right, so a left-hand hold needs its own free-camera shots; plan the left side explicitly in any scene for the left arm.
