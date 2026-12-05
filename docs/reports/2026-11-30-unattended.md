# Unattended run 2026-11-30

Next: D23, O10

## Decisions
- D1: PLAN-tutorial-prompts runs before PLAN-tutorial-legs (both edit `src/unbound/tutorial/steps.hpp`; sequential avoids a conflict resolution the orchestrator may not write).

- D2: tutorial-prompts merged without art critic: the scene viewer cannot show a tutorial phase; popups go to P-MOD-87.
- D3: tutorial-legs and backside-leftovers-skin run in parallel (disjoint files); backside-leftovers-deep waits for skin (shared `suit_mesh.cpp`).
- D4: backside-leftovers-skin: `k_skin_top_min_up` retuned from cos 45° to cos 50° in fix round 1 (the plan's one allowed knob); the saddle tear turned out to be a height step, not the limit; merged with four issue files (26-12-01-01..04) as the critic's verdict allowed.
- D5: the scene viewer's close-camera body hide is recorded as a shooting pitfall in the maps status, not as an issue (it is the own-suit camera hide working as designed).
- D6: of six ready plans, backside-leftovers-deep and stalactite-rugged-walls run first as the two lanes (render and map, disjoint); slivers, paths, kata-t2-villages and mapfixes-arx-towns queue behind them.
- D7: stalactite-rugged-walls: the plan's gate formulas left 0.58-0.81 m slits between each gate upright and the ring (a light suit passes); the coder closes the ring against the upright boxes (gap at most 0.4 m, guarded) before testing, instead of shipping the plan's numbers. The straight 169 m west-lip stretch stays per the plan's taper rule, for the critic.
- D8: stalactite-rugged-walls: the ring stones' axes rise from 105.3 m to 105.7 m (at or above the heavy's hemisphere centre) so no suit can climb a stone joint; stone tops go from knee-to-hip (1.05-1.35 m) to about chest height (1.45-1.75 m). The plan's "closed on foot" could not hold otherwise (lying round solids push walkers upward, ISSUE 26-11-18-15).
- D9: stalactite-rugged-walls fix round 2 (critic): cliff bands placed from their 205 m top with the back face on the wall's 208 m contour instead of 1 m off the 190 m contour; the west band lost its leg on the ramp flank; cliff colour mixed to the wall's faded tone; cliff guard added.
- D10: backside-leftovers-deep fix round 1 (critic): the spine chevron stack hangs 4 mm under the tube-root socket instead of sinking into it (seating it on the block would push it 28 mm into the stowed guns); medium chevrons about a quarter shorter, heavy about 6 %.
- D11: second batch: backside-leftovers-slivers (render) and kata-t2-villages (map script) run as the two lanes, disjoint; paths and mapfixes-arx-towns queue behind them.
- D12: backside-leftovers-slivers not merged: code and tests clean (reviewer mergeable, tester green), but the art critic found the outline lines unchanged, and its reading is that the allowed fade range cannot reach criterion 5 (an edge-on band on the 24-side tube measures about 2 px). No fix round: the remedy is outside the plan. Plan set back to draft, branch kept for the planner.
- D13: backside-leftovers-paths runs although slivers (its predecessor) is parked: with item (b) of ISSUE 26-11-17-02 still open, paths closes only item (a), keeps the issue file and the link line in `tubes_a_switch.sh`; runs in parallel with mapfixes-arx-towns (disjoint).
- D14: the planner writes plans and the orchestrator commits them, so the watcher now watches the working tree. Nine ready plans committed together; mapfixes-stalactite-gates-floor (map) and sidearm-fork-link (forearm render) run as the two lanes, disjoint. Queue: heavy-bullet-sound, slivers (kept branch), caps, weapon-drawn-parts-split, arx-alley-facade-carves, tutorial-pillars.
- D15: after heavy-bullet-sound, mapfixes-arx-alley-facade-carves (map) takes the free lane beside sidearm-fork-link; PLAN-logo-animation (new, art-ultra) committed and queued.
- D16: sidearm-fork-link merged with the tester's second contract gap (the snap pose's bar direction meeting `sidearmArmourExit`'s new direction precondition) filed as ISSUE 26-12-01-09 instead of a header promise, since the coder showed it holds only on sampled poses, not by construction.
- D17: arx-alley-facade-carves used both fix rounds: round 1 cleared the old ledge stack off the ramp foot (critic should-fix, the plan's "wall to wall"), round 2 trimmed a floor box the tester's new y 10 samples exposed; the orchestrator judged the reshot foot itself instead of a second critic run. The lintel notch the reviewer found afterwards is filed (26-12-01-10), not a third round.
- D18: backside-leftovers-caps not merged: code and tests clean (reviewer mergeable, tester green), but the critic found no pixel changed in 45 before/after pairs; the skinned shoulder ball lies inside the upper arm's cap and is never on screen, and the bald cap is the arm's shoulder end. No fix round (remedy outside the plan); plan set back to draft, branch kept.
- D19: queue order on the developer's word: logo-animation-page right after logo-animation merges, then slivers and route-search; copyright-license only when no other ready plan waits.
- D20: logo-animation-page: the critic's ghost-frame blocker goes to fix round 1; its stutter blocker (per-actor full-view glow filter, measured 2-13 fps in headless Firefox without GPU, structure prescribed by the plan) does not hold the merge: filed and put to the developer for a real-display check in P-CFG-48, since the configure page is cheap to revert.
- D21: backside-leftovers-slivers parked again: its GLSL never reached the screen (stale checked-in SPIR-V, now regenerated on the branch); on the real output the close bands are clean but new 1 px and dashed lines appear at orbit distance, which criterion 5 rejects as revised. No fix round (remedy is the deferred side-facing fade). The SPIR-V gate gap is filed (26-12-01-16). With slivers parked, copyright-license starts as the only ready plan.
- D22: copyright-license: the plan's one permitted `--no-verify` commit was refused by the auto-mode classifier; on the developer's word the pre-commit hook's reflow was accepted for the five affected files (the plan's "0 deletions" relaxed for them only).

## Open points
- O1: P-REN-140 step 2 named "shoulder tops"; the shoulder balls are limb skin and stay plain. The step now says yoke tops; a follow-up for the caps is yours to decide (backlog).
- O2: the stalactite ring stones now stand chest-high instead of knee-to-hip (D8); judge the look in P-MAP-116, or say if you prefer lower stones with a physics change to lying round solids instead.
- O3: the stalactite cliff bands, now in the wall's tone, are hard to find from the plateau or a bowl (critic); a slightly different tone would make them landmarks again. P-MAP-116 (b) asks.
- O4: PLAN-backside-leftovers-slivers needs a planner revision: either a rule that also handles bands on the faceted outline, or criterion 5 relaxed to sub-pixel bands only (then the kept branch can merge as is). Evidence: generated/sv/backside-slivers/ (20 shots, diag/ 4 more; the before set in backside-foot-art/ predates pose changes, so a strict before from main is still to shoot). The critic also saw MERC heavy pack bars poking through the back plate (filed, 26-12-01-07); its other note, that --body-color does not reach the CORE body, matches the player colour painting only stripes and shells, so it is not filed.
- O5: the side-arm fork, now drawn at rest, reads as a grey outline box around the gun from front and chase cameras and its 1 px legs shimmer at 720p (critic should-fix, outside the plan; ISSUE 26-12-01-08). Judge it in P-ARM-82 and say whether it needs a presentation plan.
- O6: PLAN-backside-leftovers-caps needs a planner revision: the plain shoulder cap is the upper arm's own shoulder end (its pattern runs to the pole and pinches), not the shoulder ball, which sits inside it. Also yours: keep the ball skin for death debris (the only place a ball shows alone) or drop the branch. Critic also noted the sharded suit_mesh_test failing the shard-status check under //:smoke in the tester's run (not reproduced by the reviewer). Evidence: generated/sv/backside-leftovers-caps/ (after and before/), critic camera batch for a re-plan in its report.
- O7: logo animation pulse: the glow passes a neutral grey (118,108,107) for ~0.15 s between the MERC and CORE peaks because `glow_rgb` interpolates linearly per channel, as the plan specifies; the critic suggests a path that never desaturates. Yours to decide.
- O8: the animated home logo on the configure page may stutter: each of the 21 actor groups runs the glow filter over the whole view box every frame; headless Firefox (software rendering) played 65-82 frames in 11 s, and steady 60 Hz with the glow references removed. Check P-CFG-48's "smooth at 60 Hz" in Firefox and Chromium on your display; if it stutters, the glow needs a different realisation (planner).
- O9: slivers: your criterion-5 revision was judged on shots from a stale shader binary. On the real output, up-close bands are 2-3 px and clean; at orbit distance the stripe on the outermost side thins to 1 px lines, some dashed (generated/sv/backside-slivers/after3/o_medium_jet_q/400.png, core_arms_close/200.png, o_heavy_rest_back/200.png). Either add the deferred side-facing fade to the plan, or say whether continuous 1 px lines are acceptable (dashed ones would still fail). Also: at long range the CORE heavy loses all stripe colour (o_heavy_far), by design.

## Plans

### PLAN-tutorial-prompts
Map and loadout steps raise MAP SCREEN / LOADOUT SCREEN popups, the name prompt is panel-only, and the mouse-wheel hint moved to the walk-right step. Low pair, no fix rounds, reviewer nits only; no screenshots (viewer cannot show a tutorial phase).
MERGED 91aeab3, 899 unit + 17 smoke.
Checklist: STATUS unchanged (summary still holds); status/modes.md touched: tutorial bullet; issues unchanged (none filed or closed); PLAYTEST touched: P-MOD-87; KEYS unchanged (no binding); MAP unchanged (no header added/moved); plan deleted; worktree removed; no journals.

### PLAN-tutorial-legs
Leg A's wall now runs from the roof onto pillar A's opened rim, B has a disc-jump catch tube, the rubber pads are grey and leg E has one orb hookable from D's centre. Normal pair, no fix rounds; reviewer nits only (two Python lines over 100 chars, a docstring wrap in `signs()`, a stale "east face" comment in `director_test.cc` `rideFirstWall`, criterion 5's 1 mm tolerance). No art critic: the plan asked for no scene shots.
MERGED 6290587, 899 unit + 17 smoke.
Checklist: STATUS unchanged (summary still holds); status/modes.md touched: tutorial bullet; issues unchanged; PLAYTEST touched: P-MAP-114; KEYS unchanged; MAP unchanged (no header); plan deleted; worktree removed; no journals.

### PLAN-backside-leftovers-skin
Up-facing torso mail and the heavy's anvil now take the faction skin flat from above at true scale; DEEP heavy's ridge ring is baked below the pack top, which removed the foot's comb streaks. Art-ultra pair, one fix round (knob to cos 50°, `suit_mesh_test` sharded 4 ways: 611 s to 217 s), critic round 2 mergeable; remaining seams filed as issues.
MERGED c1e262d, 900 unit + 17 smoke.
Checklist: STATUS unchanged (summary holds); status/presentation.md touched: skin patterns and DEEP ridge sentences; status/maps.md touched: scene viewer pitfall; issues touched: 26-11-25-07 and 26-11-26-01 closed, 26-12-01-01..04 filed with code links; PLAYTEST touched: P-REN-140 added, P-REN-132 known note removed; KEYS unchanged; MAP touched: `skin_plane` leaf, `spineAnvil`; plan deleted; worktree removed; no journals.

### PLAN-stalactite-rugged-walls
The gangway lip wanders, the walls carry spurs, two cliff bands per half lie in the gangway wall, and the plateau has a ring of 102 lying stones with six trilithon gates. Art-ultra pair, two fix rounds plus a pre-test plan-gap fix (gate slits, D7): ring stones raised so no suit climbs a joint (D8), cliffs reseated into the wall (D9); critic and reviewer mergeable. Taste for you: lip amplitude mild, west lip straight over the ramp, stones read as pills, gates as one cast frame, the plan's `lip/east_south` camera sits inside a stalactite.
MERGED acf912d, 900 unit + 17 smoke.
Checklist: STATUS unchanged (summary holds); status/maps.md touched: ubd_stalactite bullet; issues unchanged; PLAYTEST touched: P-MAP-116 (ring height and cliff wording as built); KEYS unchanged; MAP unchanged (no header); plan deleted; worktree removed; no journals.

### PLAN-backside-leftovers-deep
DEEP's medium-slot tube roots sit in a rounded socket block on the ridge, the spine chevrons hang under it, and every heavy's rear shoulder wrap is cut to 0.9 so DEEP's plates clear the anvil. Art-ultra pair, one fix round (chevrons cut by the socket, D10) plus a comment-only fix; critic and reviewer mergeable.
MERGED 0005555, 900 unit + 17 smoke.
Checklist: STATUS unchanged (summary holds); status/presentation.md touched: DEEP ridge sentence; issues touched: 26-11-24-11 and 26-11-25-06 closed, 26-12-01-05 and -06 filed with code links; PLAYTEST touched: P-REN-141 added, P-ARM-65 and P-REN-126 closed-issue notes removed; KEYS unchanged; MAP touched: `spine_foot` `tubeRootSockets`; plan deleted; worktree removed; no journals.

### PLAN-kata-t2-villages
Both katabatic_t2 villages are one authored four-fold village each: a cross deck with fillets on four 45° piers and base blocks, hip-roofed houses with corner stacks, and a centre block with a cap disc. Art-ultra pair, no fix rounds. The tester replaced the coder's roof-picking rule in `structure_grid_smoke_test` with a clear-space check. Reviewer nits: a docstring guard clause folded ungrammatically, the `sceneIsClear` brief claiming a continuous range for three samples, a stale file comment, and one removal check that can hardly fail. Critic mergeable; its fillet-lip dashes at 110 m read as a clean line at eye height in the extra batch (judged by the orchestrator), so they are a taste item and a P-MAP-115 step. Taste: side-house hip roofs read flat under this sun, no suit-scale cue on the blank faces.
MERGED 1f8b3dc, 900 unit + 17 smoke.
Checklist: STATUS unchanged (summary holds); status/maps.md touched: katabatic_t2 village sentence; issues unchanged (none filed or closed; lip dashes as a playtest step); PLAYTEST touched: P-MAP-115 added; KEYS unchanged; MAP unchanged (no header); plan deleted; worktree removed; no journals.

### PLAN-mapfixes-arx-towns
Arx's two side towns are one layout: the crawl space under the plaza is filled, the stepped alley is one walkable wedge ramp, the pockets are filled, contained pieces are gone, and the -x town is the point image of the +x town (1133 to 1076 structures). Normal pair, no fix rounds; reviewer nits only (literal map coordinates in the tests, as the plan's contract asks; one redundant top assert). No art critic: the plan asked for no scene shots; the look is P-MAP-117 (the plan's P-MAP-116 was taken).
MERGED ac1536c, 900 unit + 17 smoke.
Checklist: STATUS unchanged (summary holds); status/maps.md touched: arx_novena_ta towns sentence; issues unchanged; PLAYTEST touched: P-MAP-117 added; KEYS unchanged; MAP unchanged (no header); plan deleted; worktree removed; no journals.

### PLAN-backside-leftovers-paths
The medium's utility arm now hangs its gun straight back (90/90) like the heavy, and a new `measureSwitchParts` records the drawn guns against each other over one switch; every single-switch clip on the shipped rows moves and lasts at most 16 ms. Normal pair, one round that only closed a contract gap (does not count): the matrix runs every S with every M on the medium and one M per S on the heavy; the outdated test name was fixed. The orchestrator read that Doxygen-only diff instead of rerunning the reviewer. Critic mergeable after an extra batch with `--arm-item weapon` (the plan's scenes drew the grenade, not the hanging railgun). Taste for you: from directly behind, the medium's railgun sits on the spine and hides the head; the empty arm still rests back-then-down. Item (b) of ISSUE 26-11-17-02 stays open (D13).
MERGED 2eff3e9, 901 unit + 17 smoke.
Checklist: STATUS unchanged (summary holds); status/animation.md touched: tube arms clearance sentence; issues touched: 26-11-28-01, 26-11-17-12, 26-11-26-02 closed, 26-11-17-02 trimmed to item (b) with its link retitled; PLAYTEST touched: P-ARM-21, P-ARM-58 known note, P-ARM-81 added; KEYS unchanged; MAP unchanged (no header added or moved); plan deleted; worktree removed; no journals.

## Points of attention
- Two coders never launch the scene viewer (no display in their sandbox); every visible plan's shots are the orchestrator's, so plans should name exact invocations including non-default flags (`--arm-item weapon` was missing here).
- A slivers-style render rule needs a picture probe before it is planned as ready: the plan's facet-width premise failed only at the critic.
- Smoke tests near their 300 s timeout fail while another coder builds; run a plan's full suite only when the other lane is idle.
- Five locked agent worktrees from earlier runs remain (see `git worktree list`); left untouched.


### PLAN-mapfixes-stalactite-gates-floor
Gates rebuilt from rounded 18-block stones, mediums at half size, ramp 75° and chute 80° flanks with bowl floor in the ramp bay and beside the chute hill. No fix rounds; reviewer mergeable (nits: plan's block-12 height contradiction, test helper outside the anonymous namespace, long docstring lines); critic mergeable after one replacement batch (taste: rounding barely shows at 70 m). SW whole-quadrant view unphotographed, left to P-MAP-119 (c).
MERGED c5bb3f4, 901 unit + 17 smoke.
Checklist: STATUS unchanged (summary still holds); status/maps touched (ubd_stalactite: gates, ramp/chute, mediums); issues unchanged (26-11-30-18 stays); PLAYTEST touched (P-MAP-119); KEYS unchanged (no bindings); MAP unchanged (no header or BUILD change); plan deleted; worktree removed; no journals.

### PLAN-heavy-bullet-sound
The revolver fires the pistol cue lowered by one shared factor plus a low thump; the heavy round's fly-by band is lowered by the same factor. Low pair, no fix rounds; reviewer nits only (the 100 ms fly-by window comes from the plan, a ragged Doxygen wrap). Nothing visible, no critic.
MERGED 4f22eb6, 901 unit + 17 smoke.
Checklist: STATUS unchanged (summary holds); status/combat touched (revolver sound); issues unchanged; PLAYTEST touched (P-AUD-18); KEYS unchanged; MAP unchanged (no new header or BUILD edge); plan deleted; worktree removed; no journals.

### PLAN-sidearm-fork-link
The side-arm link is a knee fork whose legs leave the forearm armour on both sides; it is drawn at rest and on the arc and hidden in the hand, and clears gun, hands, body and armour at rest within 1 mm. One header-only round closing a reviewer contract gap (`sidearmArmourExit` direction precondition), outside the budget; tester reran green. Reviewer mergeable; critic mergeable after a 39-shot close-up batch (should-fix: outline look, shimmer, bar entering armour without a collar; filed). First person unphotographed.
MERGED 54635dc, 902 unit + 17 smoke.
Checklist: STATUS unchanged (summary holds); status/animation touched (side-arm link); issues touched (26-11-29-06 trimmed and retitled, 26-12-01-08 and -09 filed with links); PLAYTEST touched (P-ARM-82); KEYS unchanged; MAP unchanged (new test target only); plan deleted; worktree removed; no journals.

### PLAN-mapfixes-arx-alley-facade-carves
The arx side-town alley ramp fills the alley from wall to wall, the town front to the plaza is one block, and each aqueduct bend has one carve polygon instead of eight overlapping sectors, so the hill face beside the bends is unbroken. Two fix rounds (ramp foot ledge stack, a floor box reaching into the ramp); reviewer mergeable twice; critic confirmed bends and front, the foot judged by the orchestrator from a reshoot.
MERGED e23b924, 902 unit + 17 smoke.
Checklist: STATUS unchanged (summary holds); status/maps touched (arx alley, front, bend carves); issues touched (26-11-28-19 trimmed to (b), 26-12-01-10 and -11 filed with links); PLAYTEST touched (P-MAP-120); KEYS unchanged; MAP unchanged (no header or BUILD change); plan deleted; worktree removed; no journals.

### PLAN-mapfixes-tutorial-pillars
The tutorial's leg A wall stands on A's rim from the pillar top to its 10 m ring top and joins the ring, A's lone segment south of the opening is gone, and B's stopper is as tall as a light disc jump. Low pair, no fix rounds; the tester restated four targets incl. attach_flow_test, which the plan missed; reviewer and critic mergeable (taste: small step at the join, free south end; the playtest-angle view of the join unphotographed).
MERGED 3669ab8, 902 unit + 17 smoke.
Checklist: STATUS unchanged (summary holds); status/modes touched (tutorial leg A and B); issues touched (26-12-01-12 filed with link); PLAYTEST touched (P-MAP-118); KEYS unchanged; MAP unchanged; plan deleted; worktree removed; no journals.

### PLAN-logo-animation
`tools/logo/make_logo_anim.py` renders the logo assembling itself over 12 s (each letter by its game mechanic, then shield and faction pulse, ending on the static mark), deterministic in t, with a 72-test py_test. One fix round (n1 wall-ride illegible, flame pop, glow filter and U mask retyped instead of reused from make_logo, grapple anchor, flame ends, reach lull); critic and reviewer mergeable after it. The prop table drifted from the plan (flames at sx = length/5, grapple scaled on both axes with an anchor ring, n1 wall as an outlined panel), which part 2 must know.
MERGED c35abd1, 903 unit + 17 smoke.
Checklist: STATUS unchanged (offline tool, summary holds); status/presentation touched (logo animation); issues unchanged; PLAYTEST touched (P-VIS-11); KEYS unchanged; MAP touched (tools/logo); plan deleted; worktree removed; no journals.

### PLAN-weapon-drawn-parts-split
The drawn weapon parts moved into `drawn_weapon_parts.hpp`, which no sim target reaches; muzzles, folded extents and the crossbow grip box are restated from envelope constants and static-asserted equal to the parts. The coder also restated `weaponGripHalfExtents`, a part-table read the plan missed. No fix rounds; reviewer mergeable (the tester's `weaponPartPoses` gap rejected: it lives in animation). Nothing visible, no critic.
MERGED bc0500c, 903 unit + 17 smoke.
Checklist: STATUS unchanged (no behaviour change); status unchanged (structure only); issues unchanged (26-09-29-03 link moved with the code); PLAYTEST unchanged; KEYS unchanged; MAP touched (modelling/weapon); plan deleted; worktree removed; no journals.

### PLAN-route-search
`tools/route_search` finds a fast flag route per map, team and suit: deterministic follower, rollouts through `stepWorld`, parallel pattern search, route JSON and trace TSV with exact replay; katabatic_ta light reaches a clean capture (return 25.6 s). No fix rounds; reviewer mergeable; the plan's enclosed-obstacle stall test is missing (filed) and the smoke test adds about 144 s to //:smoke, as the plan prescribed.
MERGED f19163c, 906 unit + 18 smoke.
Checklist: STATUS unchanged (tooling); status/maps touched (route search bullet); issues touched (26-12-01-13 and -14 filed with links); PLAYTEST touched (P-MOV-34); KEYS unchanged; MAP touched (tools/route_search); plan deleted; worktree removed; no journals.

### PLAN-logo-animation-page
The configure page's home view plays the logo animation as a self-contained SMIL SVG generated from the part 1 timeline (62 KB, 30 Hz plus jump instants), with play on the wordmark, skip on click and reduced motion. One fix round: one-frame ghosts at every jump (two keys 1 ms apart) fixed by sharing a keyTime, confirmed per millisecond in headless Firefox; reviewer's G1 docstring fixed. Reviewer not re-run after the round (sampling/keyTimes only, verified by critic and tester). Stutter from the per-actor glow filter filed (D20, O8); Chromium unphotographed, in P-CFG-48.
MERGED 7914ba4, 907 unit + 18 smoke.
Checklist: STATUS unchanged (summary holds); status/presentation touched (configure page home); issues touched (26-12-01-15 filed with link); PLAYTEST touched (P-CFG-48); KEYS unchanged; MAP touched (tools/logo outputs); plan deleted; worktree removed; no journals.

### PLAN-copyright-license
LICENSE.md, a README license section and the copyright line on every in-scope source file (2484 files); the logo generators emit the line in their tracked headers (unplanned, needed by the staleness tests). Low pair, no fix rounds; reviewer mergeable; five files carry the hook's reflow (D22).
MERGED 71a3ae0, 907 unit + 18 smoke.
Checklist: STATUS unchanged; status unchanged; issues unchanged; PLAYTEST unchanged; KEYS unchanged; MAP unchanged; plan deleted; worktree removed; no journals.

## Points of attention

- Checked-in build artefacts can make a branch inert: the slivers shader edit never reached the screen because the committed SPIR-V was stale, and every gate stayed green (ISSUE 26-12-01-16). Critics should diff after-shots against a before set from main as a first step; that is how both parked plans (caps, slivers) were caught.
- Two plans rested on a wrong premise about what is visible (caps: the shoulder ball sits inside the arm cap; slivers: a revision judged on stale-binary shots). Plans that change a surface should name the before/after pixel difference they expect, so a zero diff fails fast.
- A coder spawned without `isolation` still got its own worktree (agent file default) and its worktree vanished mid-run; a continuation on an existing branch needs a coder variant without `isolation: worktree`, or the orchestrator runs mechanical steps itself.
- The auto-mode classifier refuses `--no-verify` even where a plan permits it; plans should not rely on it.
- Running Bazel in a worktree while an agent tests there restarts its server ("Socket closed"); the orchestrator caused one such failure.
- Smoke grew by about 144 s (route_search_smoke_test, as its plan prescribed); worth a planner look if the gate gets slow.
