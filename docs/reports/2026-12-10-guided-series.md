Next: D20, O11

# Guided shoulder weapons series, then the advent learning series

Plans: PLAN-guided-arm-frame, PLAN-guided-toggle, PLAN-guided-reach, PLAN-guided-crosshair, in that merge order; then PLAN-RUNWAY-advent-learn pieces (compose, keys-data, keys-hud, then what the planner flags ready). Unattended from the toggle merge-conflict stage on; the developer allowed the out-of-sandbox merge of main into the toggle worktree (it writes .claude/agents files from main).

## Decisions

- D1: arm-frame (coder_low) and toggle (coder) run in parallel, as both plans allow; toggle keeps the old field name and gets main merged in before its merge.

- D2: the arm-frame review's two non-blocking findings (renderer_api brief names only the large gun; withLaunchFrame's arm-slot muzzle claim has no test) went to the toggle lane, where the arm first gets a launch frame.
- D3: PLAN-advent-learn-compose (Python only, no C++) runs as the second coder lane beside the guided chain, rather than strictly after it; keys-data waits for a free slot.
- D4: main moved 47 commits under the toggle branch; I merged main into it and gave the three conflicts (laser-key logic in controls and wrist_laser) to the toggle coder, asking for one predicate covering both carriers on top of main's fresh-press fix.
- D5: the compose plan said tools/clip_edit stays unchanged, but its lesson render needs ISSUE 26-12-08-62 fixed (crossfade after a hard cut); the compose branch fixes it (re-time after concat) and closes the issue, the tester writes its argv test.
- D6: the compose critic showed that the per-character em estimate lets wide-letter text (m/w runs) clip off the panel and overlap on the summary card; instead of accepting that in writing, round 1 replaces the estimate with a per-glyph advance table measured once from the Noto Sans faces rsvg uses (a table, not the text engine the plan ruled out). The U tile is enlarged in the same round.
- D7: the compose plan's one uncommitted change (its playtest step renumbered P-REP-61 -> P-REP-65 by the planner) was adopted into PLAYTEST.md and the plan deleted with it; the runway's Pieces table is left to the planner, who has uncommitted edits there.
- D8: toggle's HUD row fix (a too-wide row name is drawn smaller to fit beside its key badge) judged by me from a new batch at 720p and 1080p after the critic's verdict, without a second critic run.
- D9: the plan's playtest IDs P-WPN-102/103 collided with an existing step; filed as P-WPN-103/104, and the existing P-WPN-102 rewritten for the guided latch.
- D10: guided reach left the kernel hashes unchanged although its plan expected a re-pin; the reviewer confirmed no identity scenario reaches the ballistic aim (guided starts off, no laser press), filed as ISSUE 26-09-27-02 (b). Its playtest step was renumbered P-WPN-104 -> P-WPN-105.
- D11: the guided-crosshair plan assumed a 90 degree vertical FOV; 90 is horizontal (about 59 vertical at 16:9), so the mortar's max-range shaft ran through the key caps and compass to the screen edge. Round 1 caps the extended shaft at a quarter of the viewport height and ends a capped shaft with a small downward chevron; grenade launchers stay uncapped. Tick widened and X enlarged in the same round.
- D12: advent 06 s2_big's follow camera pinned the diving medium visually to the roof edge; round 1 replaces the follow key with one fixed pose framing the whole dive.
- D13: advent 06 s1 up grid's back row read as falling under the 35 degree look-down (real rise 0.8-2.1 m); round 1 refits s1_grid at 12 degrees elevation. s2_grid stays; its weak forward/back read goes to the planner.
- D14: the advent 06 up grid's back row cannot show a rise (0.8-2.1 m over a second) from any camera; P-REP-66 says it holds its height (diagonal up mostly cancels gravity) instead of a third camera round.
- D15: advent 06 rest round 1 holds the fixed side view a second after the hover stop before the orbit, and ends s4 at the jet end (2600); I judged both from the coder's new stills without a second critic run.
- D16: rest merged with the plan's committed scene 5 `look_at` camera, because the planner was rewriting s5 as a `follow` on the jetter in an uncommitted edit; the plan file was left to the planner, not deleted.
- D17: advent 06 asm is held unmerged on its worktree (agent-a1725ec8c592c05bc): the critic's pacing blocker (grid and split panels shown 1.0-1.3 s with 17-26 words) needs shorter lesson texts, which the plan fixes word for word, so the text decision went to the planner rather than to the coder.
- D18: advent 06 s5cam: the critic read the jetter as still airborne at the clip's end (shadow 140 px below its feet). rest.sh's checked trace has it landed at sim 4710 on top of the base wall (z 97.0 m, 2.5 m above the dasher's ground), so I had the coder restore "both landed" in SCENES.md after a first wording round had followed the critic.
- D19: advent 06 asm merged after round 2 with the critic's segment 8 should-fix items (a non-dash cyan shell in the opening, ambiguous "near/far", the invisible "same energy") filed as an issue for the planner, because the plan fixes the note word for word; I judged the round-2 still (segment 7 retaken at 15.5 s) myself.

## Open points

- O1: compose taste items from the art critic: panels and summary use plain Noto Sans next to the neon title and ad (a neon summary heading would tie them); a summary with few rows leaves the lower half black (centring would balance it); the panel's lower half stays empty with typical text.
- O2: compose diverges from its plan's API on purpose: per-glyph advance tables (`ADVANCE_REGULAR`/`ADVANCE_BOLD`, `text_width`, `wrap_text(..., bold, ...)`) replace the planned em estimates (D6); LESSON.md and the status bullet describe the new rule.

## Plans

### PLAN-guided-arm-frame
The pose code reads `WeaponAim::launch_frame` (renamed from `large_frame`) for the arm hold class as well as the large one; the arm side of `armReadyPose` follows it, the grapple does not. No visible change until toggle. Pair low, one round, no fix round.
MERGED 3aab0e1 (962 unit, smoke 21/21; suit_mesh_quality_test timed out under host load in the gate run and passed alone uncached).
Checklist: STATUS unchanged (no behaviour change; the toggle merge rewrites the combat laser bullet); issues none filed (nit: launch_frame_test.cc header and helper names still say "large"); PLAYTEST, KEYS unchanged; MAP unchanged (no header added or moved); plan deleted; worktree and branch removed; no journals.
### PLAN-advent-learn-compose
`lesson.py NN` builds a learning video (logo, kicker title card, split and grid segments, summary, ad) from `NN/lesson.json`; `make_title.py --kicker`; clip_edit re-times after concat so a fade after a cut encodes (ISSUE 26-12-08-62 closed). Round 1 replaced the text estimate by measured glyph widths, refused blank text, ran git only for needed defaults and enlarged the U tile; one docstring-only contract round followed (not counted). Critic and reviewer mergeable.
MERGED 0bd6120 (963 unit, smoke 22/22).
Checklist: STATUS unchanged (summary still holds); status/presentation.md touched: title card kicker, new lesson videos bullet; issues: 26-12-08-62 closed by the branch, nit 26-12-10-03 filed (segment frame rounding, unverified); PLAYTEST touched: P-REP-65; KEYS unchanged (no bindings); MAP touched: tools/capture/advent line; plan deleted; worktree and branch removed; no journals.

- O3: guided toggle deviates from weapons CSV row 66 and armors row 19 (shoulder weapons now start unguided, the arm weapon joins the guided latch): a `guidance/deviation-*.md` or `under-playtest-*.md` is the developer's word.
- O4: guided toggle taste and pre-existing picture notes from the critic: the arm gun's guided tilt is small at 20 m (about 1.5 degrees; clear only at far marks) and invisible in first person; the light's arm gun sits within about 1 cm of the head; the stowed heavy arm gun reads as a signpost; in first person a guided mortar covers the top-left of the screen including the minimap (as on main before).

### PLAN-guided-toggle
Shoulder weapons (large slot and utility arm weapon) start unguided and share one guided latch toggled by the laser key; guided carriers show the laser, re-aim gravity rounds onto the mark and draw the gun in the launch frame; rows read "(guided)". Round 1 fixed the tutorial popup text, the arm row label running under the F badge (now fitted to its column), stale Doxygen and the launch-frame tolerance (now sqrt(3)/2 mm, tests tightened); reviewer and critic mergeable.
MERGED 9807268 (964 unit, smoke 22/22).
Checklist: STATUS touched: version block (snapshot 86, kernel and ski-lock hashes); status/combat.md touched: wrist laser bullet; status/maps.md touched: scene viewer aim_lead tap; issues: 26-12-11-01 filed (arm booths no popup), 26-10-30-02 (d) reworded and (e) added (stale mortar laser scene); PLAYTEST touched: P-WPN-14, 75, 76, 102, the ARM rest/drawn line, new P-WPN-103/104; KEYS touched: marker laser row; MAP unchanged (no header added, moved or deleted); plan deleted; worktree and branch removed; no journals.
### PLAN-advent-learn-keys-data
Replays publish each agent's recorded input of the shown tick (`ReplayReader::inputsAt`, `SessionView::replay_inputs`, 150 ms edge hold); nothing displays it yet. Round 1 isolated an input-only decode failure from the world path and made the reader's input cache exception-safe; reviewer mergeable. Nits for the developer: each frame within 150 ms after an input key re-decodes about 500 input records (one cached input segment; small records); two round-1 tests would also pass on the pre-fix code (a corrupt delta that fails before the chain moves; the world compared by tick and ids only); "nothing printed on an input-only failure" is untested (gtest capture needs /tmp).
MERGED 83ffbc1 (965 unit, smoke 22/22).
Checklist: STATUS unchanged (summary holds); status/network.md touched: replay bullet, recorded inputs; issues unchanged (none filed or closed); PLAYTEST unchanged (nothing visible until keys-hud); KEYS unchanged; MAP unchanged (no header added, moved or deleted); plan deleted; worktree and branch removed; no journals.
### PLAN-guided-reach
The ballistic solve simulates at most the round's flight (fuse and lifetime cap), an out-of-reach mark gets the farthest-carrying arc, and `BallisticLaunch::reaches` reports reach for the crosshair plan. No fix round; reviewer mergeable. Nits: the 80/200 m and 60 m test distances depend on grenade launcher L's tuning (from the plan's acceptance criteria); the smoke cannot tell a fuse burst from a ground hit (DespawnEvent has no cause); `ballisticFlightTicks`' positivity test iterates large-carrier weapons only.
MERGED d388935 (965 unit, smoke 22/22).
Checklist: STATUS unchanged (versions unchanged: hashes did not move); status/combat.md touched: wrist laser bullet, flight cap and out-of-reach pick; issues: 26-09-30-32 (a) and (b) closed, title and link narrowed to cost and loadout; 26-09-27-02 (b) added; PLAYTEST touched: P-WPN-105; KEYS unchanged; MAP unchanged (no header added, moved or deleted); plan deleted; worktree and branch removed; no journals.
### PLAN-advent-learn-keys-hud
During replay playback the keymap lights the followed agent's recorded keys and shows under the gameplay HUD alone; `advent_config` writes a `keys` HUD set for captures. No fix round; reviewer_low mergeable. Unphotographed: the scene viewer cannot play a replay, so the lit caps are P-REP-64 only. Nits: the `keys` set has no test (the plan's test contract names none); the smoke relies on `SpoolPublisher::publish` setting `replay_playback.active`, which its header does not state.
MERGED 8814e3c (966 unit, smoke 22/22).
Checklist: STATUS unchanged (summary holds); status/network.md touched: replay bullet, replayed keys on the keymap and the keys capture set; issues unchanged; PLAYTEST touched: P-REP-64; KEYS unchanged (no binding); MAP unchanged (no header added, moved or deleted); plan deleted; worktree and branch removed; no journals.
### PLAN-guided-crosshair
The guided crosshair now links to the screen centre, with a "+" while the mark is in reach and an "x" when it is out of reach; the grenade and mortar shafts reach toward the level max-range mark. At the default FOV the mortar's shaft is cut at a quarter of the viewport height and ends in a chevron (D11). Round 1 also added the HUD to the scene script and the `extend` contract; reviewer and critic both rated it mergeable after round 1.
MERGED 4abf85f (967 unit, 22 smoke; main merged into the branch first because keys-hud touched HudState).
Checklist:
- STATUS unchanged: no summary line changed.
- status: touched presentation.md, the crosshair sentence.
- issues: 26-09-12-00 (e) rewritten to the pinned-ladder clamp; 26-12-11-02 filed, with its link in crosshair_tilt.hpp.
- PLAYTEST: P-HUD-67/68 added; the plan's 63/64 collided and were renumbered; maps changed from testbed to an open 400 m map.
- KEYS unchanged: no binding.
- MAP: touched the render HUD list (crosshair_tilt).
- Plan deleted; worktree and branch removed; no journals.
- O5: the crosshair critic's notes for the developer:
  - the chevron reads as an arrow (ISSUE 26-12-11-02);
  - the link merges with the shipped shafts and so is only visible on custom crosshairs;
  - out of reach, the mortar still draws a half-screen line;
  - the ladder pins at the top edge (issue (e)).
- O6: the plan's goal "the shaft's bottom is the max-range mark in both modes" holds only for the grenade launchers at the default FOV. For the mortar, decide whether the chevron cue is enough or whether the default FOV or the mortar's design should change.

### PLAN-advent-06-dir
Video 06's directional jetting footage is in: 26 replay scenes, each checked against its trace or digest, and 29 captures. Round 1 replaced s2_big's follow camera with a fixed pose and refit the s1 grid camera at 12 degrees (D12, D13, D14). The reviewer found no defects, and the critic rated round 1 mergeable.
MERGED 6d3ee6a (967 unit, 22 smoke; main merged into the branch first).
Checklist:
- STATUS unchanged.
- status: touched presentation.md, the lesson videos bullet.
- issues: 26-12-11-03 filed (the keycaps header says long names are shortened only on overflow; they always are), with its link in keycaps.hpp.
- PLAYTEST: P-REP-66 added, with the cap labels "RMB" and "LCtrl", the deep medium "near-black with orange trim", and the back row "holding its height".
- KEYS unchanged.
- MAP unchanged: the generic `tools/capture/advent/<NN>/` line covers it.
- Plan deleted; worktree and branch removed. The captures and the fit script are kept in generated/advent/06/.
- O7: points from the dir critic for the planner and developer:
  - in s1_bu and on s2_grid, forward and back read as sideways drift (rear three-quarter camera);
  - the light's 75 m height is not readable at 12 degrees;
  - s1_static adds little beside s1_big;
  - the deep medium is dark against the night sky;
  - the small cap sub-labels (UP, FWD, about 7 px) will not survive the split-screen downscale.

### PLAN-advent-06-rest
Video 06 scenes 3-5 (hover, ground effect, dash) are recorded by rest.sh: 16 checks and three captures. Round 1 held the hover stop in the fixed view and trimmed s4 (D15). The reviewer found no defects; the critic found no blockers.
MERGED e11fbc1 (967 unit, 22 smoke).
Checklist:
- STATUS unchanged.
- status: touched presentation.md, the lesson videos bullet.
- issues: none.
- PLAYTEST: P-REP-67 added.
- KEYS unchanged.
- MAP unchanged.
- Plan file: left with the planner's pending s5 camera rewrite (D16).
- Worktree and branch removed; captures kept in generated/advent/06/.
- O8: s5_dash shows the dasher in a blinking cyan overcharge shell for about 2 s after the dash, which reads as repeated dashes or a shield. Its lead hides in depth during the burst, and the two agents cross on screen. The planner has both; the camera rewrite is pending.

### PLAN-advent-06-s5cam
Scene 5's camera is a `follow` beside the jetter, so the dasher pulls away to the right with no overlap and no eye clipping. reviewer_low rated it mergeable; the critic found no blockers. A wording round fixed the landing description in SCENES.md (D18), and main's rest.sh was re-run for asm.
MERGED 4a2a7c8 (967 unit, 22 smoke).
Checklist:
- STATUS unchanged.
- status: touched presentation.md, the lesson videos bullet (the scene 5 camera).
- issues: none. The critic's taste notes (the lead narrows in the last second, the railing tangle at 2700) are not filed.
- PLAYTEST: P-REP-69 added; P-REP-67's s5 line points to it.
- KEYS unchanged.
- MAP unchanged.
- Plan file deleted.
- Worktree and branch removed.

### PLAN-advent-06-asm
Video 06 "jetting" is assembled from lesson.json and renders at 30.9 s. Round 1 put in the planner's texts under a reading rule (at most five new words per visible second), and the critic closed the pacing blocker. Round 2 retook one still (D19). reviewer_low rated both rounds mergeable. The final video was rendered from main into generated/advent/final/06.mp4.
MERGED 95a6574 (967 unit, 22 smoke).
Checklist:
- STATUS unchanged.
- status: touched presentation.md, the lesson videos bullet (video 06).
- issues: low-26-12-11-04 (lesson grid rows start out of step, pre-existing in lesson.py) and low-26-12-11-05 (the dash note claims more than the shot shows), both filed and linked.
- PLAYTEST: P-REP-68 added.
- KEYS unchanged.
- MAP unchanged.
- Plan file deleted.
- Worktree and branch removed.
- O10: the segment 8 note text is the planner's or the developer's to change (issue 26-12-11-05); lesson.json edits need no plan.

## Points of attention

- **Hand-backs and tests.** Every hand-back arrived this run. The tester could not render the scene smoke (no display), so the orchestrator ran all pictures.
- **Wrong premises in plans.**
  - The crosshair plan took the 90 degree horizontal FOV for vertical. The art critic caught it; no test could have.
  - Plan playtest IDs collided three times (toggle, reach, crosshair). Planners should take the next free ID from PLAYTEST.md at plan time, or leave the number to the orchestrator.
  - Two plans claimed kernel re-pins or cap labels ("Mouse Right") that the code does not produce. Plan claims about rendered text should name the function that produces it.
- **Camera framing.**
  - Follow cameras centred on the agent hid motion twice (s2_big, s3's orbit start), and a 35 degree look-down cancelled small rises.
  - The fit script (generated/advent/06/fit06.py) catches framing, not legibility of motion. Plans with motion as their point should state the on-screen direction the agent must travel.
- **Panel pacing.** Lesson panel texts need a reading-time budget (about 3 words per second) checked against the segment length at plan time. lesson.py could warn on it.
- **Tool friction.**
  - Two Bazel runs in one worktree (the coder's tests and mine) killed each other's server once.
  - While the session stands in a worktree, the sandbox refuses writes to main and to other worktrees. Doc edits wait for ExitWorktree, and shot scripts live in the worktree's generated/ until copied.
  - Removing a worktree needs the sandbox off.

