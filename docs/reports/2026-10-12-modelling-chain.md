# Run log 2026-10-12: modelling chain

Next: D18, O7

Side plan: PLAN-first-start-setup (S1).
Plans in this run, in chain order (developer's word 2026-10-12: "orchestrate the modelling chain, starting with the just landed plan"): PLAN-suit-simple-pass (C0), PLAN-held-arm-reach (C1), PLAN-carrier-pairs (C2), PLAN-weapon-handover (C3), PLAN-arm-actions (C4), PLAN-sidearm-snap (C5), PLAN-link-mesh (C6).
Out of scope: PLAN-armor-refit (blocked; `.handover/armor-handover.md`), the debt-critic run (offered, not answered).

## Decisions (D)

- D1 (C0): the plan and its backlog source were untracked; the orchestrator committed both to `main` (0db16bf) so the worktree could see them.
- D2 (C0, reviewer finding 4): the 200 mm arm leaves the railgun unreached at most pitches (medium 35 of 37, heavy 33, light 23; `ArmLayoutSmokeTest` never settles on the medium and heavy), because `firing[k_right_shoulder]` was placed for the old 310-450 mm arms. Beyond the plan's "not reached at some aims", but within its demotion rule; merged with it and filed as issue 26-10-12-00. No plan in the chain moves the utility arm's mounts (C1 moves the human-hand mounts only), see O3.
- D3 (C0, tester contract gap 1, reviewer confirmed): no recording renderer exists, so "body mode and non-mesh debris draw no pack" is checked by reading code only; filed as an issue (draw seam) rather than added in this plan.
- D4 (C0): tester contract gaps 2 (outer-foot f = 0 unreachable under the rows' \pre) and 3 ("bit-identical" arm fields, a diff property) rejected by the reviewer; not pursued.
- D5 (C1): stop condition (1) after step 4. The coder did not paste the searched hand mounts as the stop rule says: the search lowers the count (552/1320/1519 -> 190/244/280) by moving the gun 145-195 mm right, out of the left hand's reach, so the steady disappears at level aim (light: 8 of 10 small guns). The orchestrator agrees; steps 1-4 (bit-identical, no hash change) sit on the branch, nothing merged yet.
- D6 (C1): steps 5-7 returned with the impaler right-arm residual outside DD-1..DD-5 (stop-condition (2) shape); put to the developer, answered as DD-6 (fix the impaler grip in a fix round) and DD-7 (steady interval contains level aim, else empty), both riding fix round 1.
- D7: PLAN-first-start-setup (developer: "orchestrate it on the side") runs in parallel with C1; the plan was untracked, so the orchestrator committed it to `main`. File sets are disjoint (app/serve/config/hud_layout vs animation/physics/modelling/arm_layout).
- D8 (C1, reviewer_high M3): the kernel hash moved three times (A2 asks for once); the squash the reviewer proposed would rewrite history, so it is not done. The final tree has one value, and fix round 1 must end in a single sim-change commit.
- D9 (C1, reviewer_high G1): the steady eases in inside the interval over a 5 degree pitch band, not outside it over the 50 mm reach band; accepted as matching DD-2 (it is the clip-safe reading).
- D10 (C1, reviewer_high G3): the light's DD-5 threshold of 40 degrees (set by a crouching ball-launcher sample) is accepted as "looking steeply up". The exemption covers k_reach only (M1), so no clip is excused by it.
- D11 (S1): the plan's "schema-default HUD layout" is two layouts (`GameConfig{}`: one `speed` bar, 320 px compass; `configs/default.hud.cfg`: `speed_l`/`speed_r`, 1024 px compass). The no-overlap promise and its tests use the file layout; the schema layout is outside the guarantee.
- D12 (C1): the steep-up forearm-in-gun residual (M1) is resolved by DD-8, decided by the developer: the right hand eases off the grip past reach; no sim change.
- D13 (C1): round 2 stopped on a right-hand release below the exemption pitch (medium/heavy, 45-55 degrees) and a re-grip at 88-89 degrees on every gun; resolved by DD-9, decided by the developer: a per-gun grip interval replaces the per-suit exemption. Counted as the same round 2.
- D14 (C2): coder_high stopped at stop condition (1), Stage K leaving 54/144/144 `k_hand_limits` key violations because the holding arm's elbow hint flares the arm outside the joint-limit table at both keys; decided by the developer (D-5b-3): fix the elbow hint at the keys, keep held poses frozen, keep the search start, then continue.
- D15 (unattended, from the developer's instruction): after C2 settles, the chain pauses (C3-C6 build on the pair geometry that stop (2) leaves open and run on the High pair); the run then sweeps issues nit to crit, oldest first, dispatching one Sonnet agent at a time for easy fixes only. No debt critic. Easy fixes take a light path: Sonnet coder in a worktree, my own diff read, merge gate; tester and reviewer only when behaviour changes.
- D16 (C2): after D-5b-3 the keys are clean (0 violations at {50, 0}), but stop condition (2) leaves 73/214/243 pair violations (mostly own-gun `k_link_stow`, then `k_unreached` at the keys on medium/heavy). Taken without the developer: follow the plan's own fallback (layout pasted, A3 measured), run tester, reviewer_high and art critic on the branch; merge if mergeable and file a Decide issue on the stow/pair geometry, park the branch if the critic blocks on visible clipping.
- D17 (C2, round 1): reviewer_high found the pair search objective degenerate (a member that cannot reach folds and scores one `k_unreached`, cheaper than reaching and clipping), so on the heavy no pair reaches a key and on the medium the medium pair reaches none, while main's pairs do reach. Taken without the developer: the search ranks reach first (the `k_unreached` count before the other counts), the rows are re-searched and pasted, and the round also carries reviewer must-fix M1-M4 and should-fix S2, S5, S7. A3 stays measured.

## Open points (O)

- O1: parked worktrees `agent-aafe7bf045ed5da98` (held-arm-reach steps 1-2, from before the arm-length change) and `agent-a5221ce7ec4ba9cdf` (old pack-mounts WIP) are still kept. C1 starts fresh from `main`; deleting them is the developer's call.
- O2 (C0, art critic taste, not filed): the idle arm hang reads as a hook beside the head with the 400 mm hand dangling behind the back (a "tail rod" from behind); body-mode orbs float with nothing joining them to the suit; the heavy's large-arm box lies against the helmet at +-45 in side view (2D view cannot tell clipping). Pelvis wedge folded into issue 26-10-06-01 (c).
- O3: the utility arm's own reach (issue 26-10-12-00: the 200 mm arm misses the railgun at most pitches) has no plan; it needs the planner (re-place `firing[k_right_shoulder]` and the hand-set arm rows for 200/200/400).
- O4 (C1, answered 2026-10-12 by the developer's priorities, recorded as DD-1..DD-5 in the plan): residuals on today's hand mounts need the developer's fix per group: (a) left forearm's wrist end 13/16/20 mm into the gun whenever the palm steadies (209/492/414 entries); (b) hand against hand or left forearm against right hand on short guns, impalers, chainguns, grenade launchers (68/189/314); (c) right hand short by up to 75-173 mm looking up 40-70 deg and steeper (114/236/296). Also: should a re-search keep the full left steady at level aim as a hard rule?
- O5 (S1, planner): `GameConfig{}`'s hud defaults differ from `configs/default.hud.cfg`, and `ensureConfigDir` seeds a fresh dir from `GameConfig{}`; such a dir gets a layout that still overlaps after the wizard's fit. Align the schema defaults with the file?
- O6 (C1, art critic taste, filed only where defects): the light's ball launcher floats unheld from about 35 deg up (its grip top is 30), a common angle against overhead flyers; the right-hand release is brisk (about 30 cm per 2 deg, issue 26-10-12-08 (c)); a rod shows behind the heavy's head in front views (pre-existing, low confidence it is a defect). P-ARM-22 asks for a verdict.

## Plans

### C0 PLAN-suit-simple-pass

The mesh suit is a plain undersuit with a plain helmet and no drawn pack, stows sit on the new `stow_seat`, the mains drop 2R/3R/4R and the shoulder orbs set back, and the utility arm is 200/200/400 mm. One fix round (header contracts, three loosened tests, stale scene-script text); the art critic found no blockers, two should-fix reads filed as 26-10-12-02.
MERGED c5fffa1, 367 tests + smoke, unused deps and docs refs clean.
Checklist: STATUS touched (utility arm, carrier arms, thrusters, suit_model); issues touched (new 26-10-12-00..03 with links; 26-10-06-01, 26-10-10-03, 26-10-11-03, 26-10-06-05 rewritten; 26-10-06-00 closed by the coder, no dangling link); PLAYTEST touched (P-ARM-05/06/07, P-REN-01/02/03/05/07/09 rewritten, P-ARM-21 added); KEYS unchanged (no bindings); MAP touched (`:anatomy`, `muscle.hpp` gone); plan deleted; worktree and branch removed; journal folded and deleted.

### S1 PLAN-first-start-setup

A bare launch without `active.cfg` opens the browser panel on a four-step setup wizard that writes the player's own set (display presets, a one-time HUD fit, simplified or default keys, tutorial or skip), and a nameplate switches players. One fix round (500 scope, no overwrite when every slug is taken, JSON escaping, briefs); art critic: no blockers, the fit clears the 720p compass-over-energy overlap.
MERGED 58321d6, 368 tests + smoke, unused deps and docs refs clean.
Checklist: STATUS touched (Config, front end: browser panel, first start; four bullets elsewhere trimmed for the cap); issues touched (new 26-10-12-05 HUD fit on narrow screens and 26-10-12-06 leftovers with links; 26-08-04-05 item (a) dropped); PLAYTEST touched (P-CFG-09..14, the plan's P-SETUP-01..06); KEYS touched (simplified scheme note, tutorial heading); MAP touched (`config:player_set`, `serve:first_start`, `fitHudLines`, `player_config` gone); plan deleted; worktree and branch removed; no journal.

### C1 PLAN-held-arm-reach

The hand mounts are searched for the human right arm (sim change, kernel hash 0x43d0248a44da0a3e), the left hand steadies only inside a per-gun interval containing level aim, and the right hand grips up to a searched per-gun grip top and eases off one-way above it; the impaler grip moved to half the spine's half-length behind centre and a held-arm model asserts grip and no arm clip on the full held set. High pair, two fix rounds, developer decisions DD-6..DD-9 taken in-run (D12, D13); the art critic's 89-degree re-grip blocker closed in round 2.
MERGED 2bafd17, 373 tests + smoke, unused deps and docs refs clean.
Checklist: STATUS touched (kernel hash, hands/arms; maps, replay, input, flag, world bullets trimmed for the cap); issues touched (26-10-12-04 filed before merge; new 26-10-12-07 grip-release contracts and 26-10-12-08 release motion with links; 26-09-28-11 closed with its links; 26-10-06-02 and 26-09-28-12 rewritten; 26-09-21-09 edges updated); PLAYTEST touched (P-ARM-03, new P-ARM-22); KEYS unchanged (no bindings); MAP touched (steady_pitch.hpp, held_arm_model.hpp, human_arm_pose, tools/arm_layout); plan deleted; worktree and branch removed; journal folded (its open follow-up is issue 26-10-12-04).

