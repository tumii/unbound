# Run log: fix series (2026-10-27)

Next: D36, O8

Plans, in merge order: slice-ground-volume, spawn-zone-readability, tutorial-spawn-funnel, attach-flow, tutorial-view-steps, map-signs, tutorial-course-geometry, tutorial-armory-strips, tutorial-pipe-dash, tutorial-signs (10 plans; plus one red-main fix, dfbdff0).

## Decisions taken without the developer

- D1: Committed the three ready plans (attach-flow, slice-ground-volume, spawn-zone-readability) to `main` before the coders started.
- D2: First batch: `PLAN-attach-flow.md` (Pair normal) and `PLAN-slice-ground-volume.md` (Pair low) in parallel, disjoint file sets.
- D3: `PLAN-spawn-zone-readability.md` waits for slice-ground-volume; both edit `render/renderer.cpp`/`.hpp`, as both plans state.
- D4: No art-critic pass on slice-ground-volume: `drawGround` is the 2D backend and the scene viewer's offscreen renderer boots only the 3D backend; the plan's three playtest steps cover it.
- D5: Committed the five tutorial plans (view-steps, course-geometry, armory-strips, pipe-dash, spawn-funnel) to `main`. Order from the plans: attach-flow, view-steps, course-geometry, armory-strips, pipe-dash in series; spawn-funnel after spawn-zone-readability (both edit `shell/funnel.cpp`).
- D6: Second slot after slice-ground-volume: `PLAN-spawn-zone-readability.md`, disjoint from attach-flow.
- D7: `PLAN-map-signs.md` (committed to `main`) waits for spawn-zone-readability (both edit `renderer3d_impl.cpp`); it lands before tutorial-signs.
- D8: No scene-viewer shot of the spawn veil or of team-coloured glowing zones: the viewer has no funnel-step control and cannot force the veil; the art critic judged the map-select fills and the tutorial's team-0 glow; the rest is P-HUD-21.
- D9: Spawn-zone round 2 took the art critic's should-fix (glow clipped fills to white); the remaining near-white on near-grey zones, the slope case and the copied light direction went into issue 26-10-27-06 instead of a third round, as both critic and reviewer recommended.
- D10: Trimmed `STATUS.md` details (fragment tag, chat cooldown wording, wizard display text, sight ray counts) to stay under the 45 KB cap.
- D11: Third slot after spawn-zone-readability: `PLAN-map-signs.md` (Pair normal) and `PLAN-tutorial-spawn-funnel.md` (Pair low) in parallel, disjoint from each other and from attach-flow.
- D12: No art-critic pass on attach-flow (input and movement, nothing drawn) or on spawn-funnel (the loadout rows becoming clickable in a tutorial session cannot be staged in the scene viewer); playtest steps cover both.
- D13: Spawn-funnel: the plan's `//:smoke` line is satisfied by the dead-pick unit test it names; no separate smoke case added.
- D14: Attach-flow round 1: reviewer's two doc must-fixes, the `k_ski_range` duplicate and a scope check on sim fix 3 (keep it only if a matrix cell fails without it).
- D15: Attach-flow fix 3 (drop the into-face velocity on every jump from a lock) kept: reverting it fails both wall-to-wall cells (`AJumpLeavesTheWallAndTheNextWallLocksWithTheSameKeysSideEverySuit`, `AJumpLeavesTheWallInEveryModeAndTheNextWallLocks`). The plan said no sim change was planned; three sim fixes landed under its failing-cell rule, kernel hash unchanged because the identity scenario never locks (added to issue 26-09-27-02 (b)).
- D16: `PLAN-tutorial-view-steps.md` started right after attach-flow merged, as its plan requires.
- D17: `main` was red on `scripts/dependency-graph.sh --check` from the spawn-zone-readability merge (f518d82) until dfbdff0: `render:spawn_zone_renderer -> render:glow` and `-> render:glow_tuning` had no rules lines. The coder's and both reviewers' "dependency graph clean" claims missed it, and my gate run printed only the script's last line, which shows a sub-check's PASS. Fixed forward through a `coder_low` with the two rules lines; gates now read in full.
- D18: Map-signs reviewer and art critic ran in parallel on the same commit (tests only had been added). Round 1 combines the critic's glyph blocker (B and D read as "I3" and "I]") and three should-fix items with the reviewer's misplaced Doxygen and inline comments.
- D19: The view-steps tester waited while `main` was red, then started.
- D20: View-steps: a header-only round closed the reviewer's confirmed contract gap (which spawn zone's anchor a respawn faces from) and moved a `CameraState` field; no tester follow-up, since the tests' inferred anchor matches the documented rule on the current map. Not counted against the round budget.
- D21: Map-signs: accepted the advance change from 0.8 h to 1.0 h (plan number) and the added edge box and unlit lighting; all three answer the art critic's round-0 blocker and contrast item.
- D22: Map-signs round 2 (the last normal round) asks for a closed D with drawn bevels, an even dark rim, B distinct from 8, and an uncommitted glyph-sheet map for a proof shot.
- D23: Map-signs: accepted the font growing from the plan's 17 segments to 20 (bevel strokes for a closed D and a B distinct from 8) and the 3 mm stroke relief; both answer art-critic blockers.
- D24: Map-signs: a header-only round after round 2 closed the reviewer's two confirmed contract gaps (relief below depth, exact D/B masks), with the tester pinning them; not counted against the budget. No tie-breaker was needed.
- D25: `PLAN-tutorial-course-geometry.md` started right after view-steps merged; armory-strips, pipe-dash and tutorial-signs follow in that order.
- D26: Course-geometry: accepted the rubber pads as styled boxes standing 0.15 m above the terrain pad (1.15 m, plan said 1 m terrain-only); the art critic's pad blocker (unreadable, then hidden under the terrain from above) needed them.
- D27: `PLAN-tutorial-armory-strips.md` started right after course-geometry merged.
- D28: Armory-strips: read the plan's pipe check ("last segment's centre over the top floor") as the pipe end point `PIPE_B`, since the plan's own numbers put the last centre east of the wall; the bot-zone `spawnSurfaceHeight` check was replaced by the first surface below the zone (issue 26-07-31-03 rule).
- D29: Armory-strips round 1: the art critic's should-fix (floors invisible against the wall from the range) became a teal `STRIP_FLOOR_STYLE`; the tester restored a test its own splice had deleted. The pipe-opening daylight gaps went to issue 26-10-26-22 (e), since the plan fixes the opening size.
- D30: `PLAN-tutorial-pipe-dash.md` started right after armory-strips merged; tutorial-signs follows it.
- D31: Pipe-dash: the plan's 10 m hole (segments 7 and 8) is not crossable by the light suit's dash (sinks 0.88 m and hits segment 9's edge); acceptance criterion 4 (every suit crosses) was ranked above the hole length. Round 1 tries a map-side fix keeping 10 m first, a one-segment hole only if that fails. Dash physics stays untouched.
- D32: Pipe-dash round 1 lowered segment 9 by 1.2 m to catch the light dasher; the reviewer showed its walls then formed a 0.25-1.2 m lip for wall riders (AC2's ski-around route), so round 2 replaced it with a separate catch ramp inside the hole's open bottom. The ramp is a structure the plan did not describe (plan deviation, recorded here).
- D33: Pipe-dash: the art critic's should-fix on hole legibility (cannot be told from the turning gaps) went to issue 26-10-27-12 (a) for the signs plan's F marker rather than a third round; `PLAN-tutorial-signs.md` started right after the merge.
- D34: Tutorial-signs round 1 also changed map-signs engine code (sign relief and rim depth scale with cap height; a one-letter size suffix wraps with its word, for every map's name signs), because the art critic's blocker (rim showing through letters at 60-120 m) first appeared with these far signs.
- D35: Tutorial-signs round 2 shrank tags to 0.32 m so row neighbours keep a 1.5 m gap (AC4), trading reach (15-20 m vs the planned 60 m), and kept letter A at 76 m (the only height leg A's wall does not hide); both left to the developer as O6 and O7. No tie-breaker was needed in this run.

## Open points for the developer

- O1: Spawn zone glow is a brighter fill, not a halo; near-grey zones read white at glow 100 and nothing marks zones with glow off (issue 26-10-27-06 (a)). A separate halo draw needs a plan if you want it.
- O3: Attach in `hold` with the attach key (not ski) held: after a lock lost by releasing ski, re-pressing ski does not re-attach until the attach key is pressed again or you leave reach (literal plan rule; issue 26-10-27-08 (d)).
- O4: Map signs: the glyph shapes changed from the plan's conventional 16-segment forms (bevelled D and B, wider spacing); the art critic judged the full alphanumeric set legible at 24 px. Your eye on P-MAP-29 settles the look.
- O5: Leaky pipe: a light rider holding forward + ski from the mouth falls out at segment 4 (its 7 o'clock gap covers the floor), before reaching the dash hole. Pre-existing and part of the pipe's challenge, but it means a light player may meet the dash lesson only after several retries.
- O6: Tutorial booth name tags read to about 15-20 m at 720p, not the planned 60 m; bigger tags collide on the 6 m booth pitch (issue 26-10-27-10 (f)). Wider booth spacing or a narrower tag wrap would need a plan.
- O7: Letter A floats about 40 m above pillar A, out of frame at eye level from the roof spawn, because leg A's walls hide anything lower (issue 26-10-27-10 (g)). Moving the walls would need a plan.
- O2: Map-select view framing differs by map (issue 26-10-27-07, pre-existing, from the art critic).

## Plans

### slice-ground-volume (Pair low)
The 2D slice view draws every solid run of each sample column (rock, slabs, cave ceilings) through the new pure `render:slice_ground`, so the tutorial's layered ground and cave ceilings show; the bird's-eye view stays layer 0. One round, no defects; reviewer nits (a tidy warning near `renderer.cpp:697`, two fixture-pinned test literals the plan asked for, rule lines placed inside the `spawn_zone_mesh` group) left as is. No art critic (D4).
MERGED 2c95e34, 485 tests + 2 smoke.
Update: STATUS touched: Rendering 2D. Issues touched: 26-07-31-01 (a) narrowed to the bird's-eye view, link stays (item (b) covers slices). PLAYTEST touched: P-MAP-28. KEYS unchanged: no bindings. MAP touched: render `:backend_2d` line. Plan deleted. Worktree and branch removed. Journals: none.

### spawn-zone-readability (Pair normal)
A map press outside every usable zone greys the map view (3D and 2D bird's-eye) for 1.2 s plus a 0.4 s fade with the zones on top; usable zones glow faintly in their own hue when glow is on, nothing at glow 0. Two fix rounds: round 1 gated the glow on `glow_percent` and closed the veil contract gaps (tester then added the frame-assembly and smoke tests), round 2 stopped the glow clipping fills to white. Reviewer and critic mergeable; leftovers in issue 26-10-27-06, pre-existing framing in 26-10-27-07.
MERGED f518d82, 485 tests + 2 smoke.
Update: STATUS touched: join funnel bullet (plus trims, D10). Issues touched: 26-10-27-06 and 26-10-27-07 filed with code links. PLAYTEST touched: P-HUD-21. KEYS unchanged: no bindings. MAP unchanged: no module added or moved (`git diff --name-status` shows only modified headers). Plan deleted. Worktree and branch removed. Journals: none.

### tutorial-spawn-funnel (Pair low)
A tutorial session's funnel adopts the playable server team every frame and skips the loadout step, so the loadout rows are live and a map pick reserves the tutorial anchor while dead or alive. One round, no defects; the alive pick already worked, the dead pick was the bug. Reviewer nits (volcano test checks less than the roof test) left as is.
MERGED b2f4a63, 485 tests + 2 smoke.
Update: STATUS touched: tutorial bullet (plus trims). Issues unchanged: none filed or closed. PLAYTEST touched: P-MOD-21. KEYS unchanged: no bindings. MAP unchanged: no module added or moved. Plan deleted. Worktree and branch removed. Journals: none.

### attach-flow (Pair normal)
In the default side mode, holding ski plus forward or the side key toward a face of 60 degrees or more locks without timing a press; a re-arm block in every mode stops a jump-off from re-catching the same wall, and a jump from a lock always leaves (three sim fixes under the plan's failing-cell rule). One round (doc fixes, fix 3 justified, `k_ski_range` reuse) plus tester step()-level tests; mergeable. Leftovers in 26-10-27-08, 26-10-01-07 (f), 26-09-27-02 (b).
MERGED d70f5d0, 486 tests + 2 smoke.
Update: STATUS touched: Movement (wall lock, plus trims to stay under the cap). Issues touched: 26-10-27-08 filed with code link; 26-10-01-07 (b) narrowed to the hover chatter, (f) added; 26-09-27-02 (b) extended. PLAYTEST touched: P-MOV-13. KEYS touched: Attach row and tutorial line. MAP unchanged: only a test target added. Plan deleted. Worktree and branch removed. Journals: none.

### tutorial-view-steps (Pair normal)
Tutorial texts substitute real key names (including `{forward}`), the third-person lesson completes after every enabled port was shown, director respawns face the active row's face zone, and leg A teaches ski + forward; the map gains `core_stand` and `deep_stand`. One header-only contract round (D20); reviewer mergeable, no defects. Coverage leftovers in 26-10-27-09.
MERGED a12900b, 486 tests + 2 smoke.
Update: STATUS touched: tutorial bullet (plus trims). Issues touched: 26-10-27-09 filed with code link. PLAYTEST touched: P-MOD-22. KEYS unchanged: the leg-A attach line was already rewritten with attach-flow. MAP unchanged: no module added or moved. Plan deleted. Worktree and branch removed. Journals: none.

### map-signs (Pair normal)
Maps can author 3D stroke-text signs (literal text, weapon or suit names and stats from the tables) in a 20-segment font, drawn unlit on a dark rim, depth-tested and facing the camera unless yawed; manifest, `.fpsmap`, export and orientation carry them, and testbed shows TESTBED. Two fix rounds driven by the art critic (B and D read as "I3"/"I]", then D as "CI"; contrast; rim slivers) plus one header-only contract round; reviewer and critic mergeable. Leftovers in 26-10-27-10.
MERGED 6bdf55f, 489 tests + 2 smoke.
Update: STATUS touched: maps bullet (plus trims). Issues touched: 26-10-27-10 filed with code link. PLAYTEST touched: P-MAP-29. KEYS unchanged: no bindings. MAP touched: common `sign_content`, game `sign_text`, world `map_sign`, render `segment_font` and `sign_mesh`. Plan deleted. Worktree and branch removed. Journals: none.

### tutorial-course-geometry (Pair normal)
The tutorial map gains a closed East block under a roof reaching the east-most leg-A wall, 180 degree stoppers facing each arrival, blue rubber pads in the C-D band, one large and two small orbs for leg E, the orange tunnel and crater style, and larger spawn zones with roof_edge picked ahead of the roof. Two rounds: round 1 fixed the hidden roof_edge pick and made the pads styled boxes, round 2 lifted them above the terrain after the critic found them invisible from above. Leftovers in 26-10-27-11; issue 26-10-26-17 (g) trimmed.
MERGED 2d6c776, 489 tests + 2 smoke.
Update: STATUS touched: tutorial bullet (plus trims). Issues touched: 26-10-27-11 filed with code link, 26-10-26-17 (g) narrowed. PLAYTEST touched: P-MOD-23. KEYS unchanged: no bindings. MAP unchanged: no module added or moved. Plan deleted. Worktree and branch removed. Journals: none.

### tutorial-armory-strips (Pair normal)
The armory's four strip floors run along its north wall and step down westward, each with its booths and the suit booth at its west end, now teal so they read from the bot range; the pipe ends on the top floor through a moved opening; the target bots stand on a range line in the hall. One round (floor style; a restored test). Leftovers in 26-10-26-22 (e)-(g); 26-10-27-03 (e) updated.
MERGED d6d5785, 489 tests + 2 smoke.
Update: STATUS touched: tutorial bullet (plus trims). Issues touched: 26-10-26-22 extended and (a) rewritten for the new layout, 26-10-27-03 (e) updated; link already in place. PLAYTEST touched: P-MOD-24. KEYS unchanged: no bindings. MAP unchanged: no module added or moved. Plan deleted. Worktree and branch removed. Journals: none.

### tutorial-pipe-dash (Pair normal)
The leaky pipe's segments 7 and 8 open at the bottom into a 10 m hole with a catch ramp under its far end; k_armory completes on the top floor only after a dash over the hole, and skiing around it shows the hint. Two rounds: the tester's physics test showed the light suit's dash short of the far edge (fixed by a catch, D31-D32), and the first catch blocked wall riders. Leftovers in 26-10-27-12.
MERGED fc37432, 489 tests + 2 smoke.
Update: STATUS touched: tutorial bullet (plus trims). Issues touched: 26-10-27-12 filed with code links. PLAYTEST touched: P-MOD-25. KEYS unchanged: dash binding unchanged. MAP unchanged: no module added or moved. Plan deleted. Worktree and branch removed. Journals: none.

### tutorial-signs (Pair normal)
The tutorial gains 6 m letters A-F over the pillars, the roof and the pipe (the active leg's glows), a name tag and a stats sign on a stand per booth, and glowing course-marker edges. Two rounds driven by the art critic: rim artifacts on far letters (relief now scales with height), A hidden by leg A's walls (raised), ground-row tags stacking and then merging sideways (stepped rows, smaller tags). Leftovers and the two open decisions in 26-10-27-10 (f)-(h).
MERGED 37e43a3, 490 tests + 2 smoke.
Update: STATUS touched: tutorial bullet (plus trims). Issues touched: 26-10-27-10 extended with (f)-(h); link already in place. PLAYTEST touched: P-MOD-26. KEYS unchanged: no bindings. MAP unchanged: only a test target added in app. Plan deleted. Worktree and branch removed. Journals: none.

## Points of attention

- Resuming an agent with `SendMessage`: an isolated coder (spawned with its own worktree) resumes only from the repo root; a tester or reviewer spawned while the session stood in a worktree resumes only while the session stands in that worktree again. Sending from the wrong place either refuses or leaves the agent without Bash.
- The scene viewer cannot shoot the 2D backend, a funnel step past team choice, or the spawn veil; plans whose visible change lives there get no art-critic coverage beyond regressions.
- Gate runs: read every line of `scripts/dependency-graph.sh --check` (or its exit code); its last line is a sub-check's PASS even when the graph check fails.
- `STATUS.md` sits at the 45 KB cap; every merge this run had to trim detail to fit. A deliberate compaction pass (or a raised cap) would stop the per-merge trimming.
- Two agents running Bazel in the same worktree (tester and my scene-viewer build) restart each other's server; build for screenshots only when no agent is active in that worktree.
- The art critic's glyph sheet (judging a font from a flat sheet and asking for an uncommitted proof map) is what turned two rounds of guessing into a settled D; plans with text or symbols should name such a sheet shot in their test contract.
- A tester rewriting a test file with a scripted splice deleted an unrelated test; the reviewer's diff read caught it. Briefs for testers could ask them to list every removed `TEST(` in their own diff before reporting.
- The tester's physics tests (crossing, falling in without a dash, wall route) caught both pipe-dash defects before any human ride; map plans with a movement lesson should name such per-suit physics probes in their test contract, as this one did.
- Every map-touching plan this run needed its art-critic round(s); the critic's own requested batches (glyph sheet, settling shots) decided most verdicts. Briefs that name the decisive shot up front would save a round.
- Running a tester and a coder in the same worktree at once worked here but risks Bazel server restarts and interleaved commits; keep them sequential.
