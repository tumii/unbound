Next: D8, O3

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

## Points of attention
