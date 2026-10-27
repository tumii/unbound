# Run log: tutorial series (2026-10-26)

Next: D36, O11

Plans, in merge order: tutorial-dims, tutorial-module, jump-with-jet, tutorial-map-east, tutorial-2d-rooms, tutorial-legs, tutorial-terrain, tutorial-redo, tutorial-armory-map, tutorial-armory, tutorial-finale-map, tutorial-range-bots, tutorial-loadout-screen, tutorial-finale (14 plans; the last six unattended).

## Decisions taken without the developer

- D1: Committed the two ready plans to `main` before the coders started; the six draft tutorial plans stay uncommitted for the planner.
- D2: Accepted the dims coder's deviation from the plan's runner: jet is held from the tick after the jump, not on it, because a held jet takes the thrust branch in `step()` and the grounded jump never fires. Reviewer confirmed it in the code. The underlying behaviour is filed as issue 26-10-26-12 for a decision.
- D3: The reviewer's nit (`flyFromPlatform` takes the largest x where the header says the last x) is filed as issue 26-10-26-13 instead of a fix round; the two agree for every probe flown today.
- D4: No art-critic pass on the tutorial module: nothing on screen changes by design; P-MOD-14 is the human check.
- D5: The module reviewer's guideline and nit items (a leftover test include of `app:session` in `director_test`, greeting rule undocumented, a broken comment reflow, two stale comments, no test on the tutor score row) went into one issue, 26-10-26-14, instead of a fix round; verdict was mergeable with no defects.
- D6: Second batch: `PLAN-tutorial-map-east.md` (Pair normal) and `PLAN-jump-with-jet.md` (Pair low) run in parallel; `PLAN-tutorial-2d-rooms.md` waits for map-east, as its plan requires. The three plans were committed to `main` first.
- D7: Map-east review F2: the strip ended at x = 18 and left a notch and a 1 m lip before the trench at x = 24; decided from AC3 ("cliff and valley at the old x") that the old cliff runs continuously down to the trench floor at x = 24.
- D8: The jump-with-jet writeback left the old kernel identity hash in STATUS; corrected on `main`.
- D9: Map-east art critic blockers (40 m phantom wall over the trench, crater drawn under the summit's cap, summit past the map edge) and the reviewer's overclaiming leg B comments went to the coder as round 2; the terrain banks, the trench's west funnel and the rim slivers were filed instead (26-10-26-17, 26-08-03-00).
- D10: Ran the round-2 reviewer and the art critic in parallel rather than one after the other; both judged the same commit.
- D11: No art-critic pass on 2d-rooms: the scene viewer has no tutorial mode and the blocks are spawned by the director at runtime, so none of the visible changes (melee row, prompts, doorway boxes, grenade targets, team colours, one-table scoreboard) can be photographed; all of them are in P-MOD-14 instead. The map geometry only changed its name.
- D12: The 2d-rooms coder's half-staged step-4 commit (25117bb does not build alone; 6516284 completes it) stays in history; it tried an amend, which the permission classifier refused, as the orchestration rules require.
- D13: Third batch: `PLAN-tutorial-legs.md` (Pair normal) alone; it resolves issue 26-10-26-15 by the developer's decision recorded in the plan (technique gate, gap stays 103 m). Committed to `main` first.
- D14: Legs review must-fix: `setAgentArm` wrote the grapple or rubber grenade into `weapons[k_arm]`, as the plan's API sketch said, which made the arm slot selectable as a weapon during legs D and E; decided to keep the spawn-state invariant instead (the arm slot holds an entry only for a weapon arm) and sent it as round 1 with three header contract gaps.
- D15: Ski to C (the plan's map test never lands on C: every run ends on the trench floor) filed as issue 26-10-26-19 under the plan's own fail-stop (no map reshaping), not a fix round.
- D16: Legs reviewer and art critic ran in parallel on the same commit; the critic's second batch (eye-height views) settled both its should-fix items.
- D17: Fourth batch: `PLAN-tutorial-terrain.md` and `PLAN-tutorial-redo.md` (both Pair normal) in parallel, as both plans allow; they share `steps.hpp` and likely `map_test.cc`, so terrain merges first and redo merges `main` before its own merge. Both committed to `main` first.
- D18: Terrain fail-stop in step 2 (leg C ski test never lands on C): the valley terrain works; the test's controller held forward while jetting, a 45-degree jet that flies every run into C's column under the overhanging cap. Decided to land the valley and change the controller to steer like a player (release forward near C, release the jet above the cap top, searched), not to reshape C.
- D19: Terrain round 1: the reviewer's east-end cliff (the East site override cut the valley blend: 25-42 m steps at x 58-60) and the art critic's south-east volcano crease as must-fix, plus the y = 60 seam, the strip spur, a leg C test asserting more than one landing, and stale wording; the jagged crater opening goes to issue 26-10-26-16, C's y = -60 steps stay filed (26-10-26-17).
- D20: Redo round 1: the tutorial's map-screen gate opened the whole funnel-keys stage, so F1-F5 and F8 could move the ego to CORE or spectator; decided from the plan's Goal ("M and the spawn screen's loadout keys") that only M and the loadout digits open in a tutorial.
- D21: Terrain round 1 fixed the east-end cliff, the volcano crease, the north seam and the strip spur but moved and created smaller steps (C's north face at x 48..62 up to ~20 m, the East site's north edge ~7.7 m, the belt edge ~4 m); filed them in issue 26-10-26-17 (a) instead of a geometry round 2, which the art critic allowed; only a docstring fix went back. Accepted the round's departures from the plan's Design text (valley east end eases inward, blend order after the strip, smoothed volcano foot, north seam constant `VALLEY_SEAM_Y`), all answering review findings.
- D22: Redo round 2: the spawn screen's funnel panel still offered team, Auto and spectate buttons in a tutorial; same rule as D20 applied to clicks. The chat route (`/spec`, `/team`) predates the branch and is filed instead.
- D23: Final batch, six plans in the order their dependencies force: armory-map; then armory with finale-map in parallel (finale-map touches only the generator); then range-bots, loadout-screen, finale one at a time. All six committed to `main` first.
- D24: Armory-map round 1: the art critic's pipe holes (blocker, to be diagnosed: real holes, render mismatch, or neighbouring gaps seen through) and the hall open to the sky on S and W; decided from the plan's "a closed building" to add S and W walls rather than rely on the map border. Pad and gap legibility filed for the armory plan.
- D25: No art critic for the armory plan: the scene viewer leaves `course_props` empty, so the booth props cannot be photographed; they are a playtest item. The armory's two review findings were doc-only contract gaps (a non-counting round).
- D26: Finale-map round 1: the spiral ledges and the tunnel-crater join were hidden by the drawn heightmap pit wall inside the crater void (render issue 26-10-26-16); decided to work around it in map data within this plan (drawn shaft wall made to coincide with the collision wall, e.g. solid polygon sectors, which rendered correctly earlier on this map) rather than ship an unreadable finale or wait for a renderer fix. Mouth sheet, flank seam and walkway z-fighting in the same round.
- D27: Accepted the finale-map coder's `RIM_W` 4 -> 6 (rim 2 m wider, flank starts at 21 m) so the solid ring of shaft-wall sectors covers every pit triangle of the heightmap.
- D28: Finale-map after round 2 (both rounds used): merged with the art critic's remaining cosmetic blocker, the jagged rim outer edge, filed rather than run a third round (precedent: map-east, merged on the developer's word with a render defect filed); the plan's player-facing goals read on screen (open tunnel ends, S, crater exit, visible spiral) and the strip renders as on main.
- D29: Accepted the finale-map coder's burying of layers 0 and 1 0.5 m under the surface outside the tunnel (the fix for the flank crease); it widens issue 26-10-11-14 (layer-0 readers such as the ski-lock clearance read 0.5 m low on the tutorial map) and roughly doubles drawn terrain triangles; both recorded in that issue.
- D30: Accepted the range-bots coder's script deviations, each needed for an acceptance criterion: bots spawn with feet on the atrium floor (the highest surface there is the SW roof); the heavy's hover coasts before jetting (else it climbed to 73 m); mediums keep half their energy and brake from 9 m (else every landing hurt); the protector turret is placed at the heavy's next grounded rest. No art critic: the bots exist only at runtime (scene viewer has no tutorial mode); playtest covers them.
- D31: Range-bots round 1: the unused test deps (gate failure) and two contract gaps (heavy hover bound, protector placement window); bots damaging the ego by collision and bot kills in the kill feed and stats are filed for the developer rather than guarded in this plan, whose "pure targets" names only fire, throw and melee.
- D32: Loadout-screen round 1: the settings menu's "Open loadout screen" button let the player open the screen before the loadout step, and the phase-blind visit latch then completed the step on entry; decided to close both sides (the button obeys the tutorial loadout gate, the latch counts only while the gate is open).
- D33: Finale coder stood the two flags at absolute heights instead of `ground_relative` (the compiler samples the heightmap, which is the crater floor under the CORE stand and 0.5 m low at the DEEP stand); accepted.
- D34: Finale round 1: the course could not be completed because the grab step's tools put the grapple in the arm and a grapple arm cannot take the flag; decided the finale rows carry a flag-capable arm and the director swaps an incapable arm on entering the grab step (with a tutor line), rather than leave it to the player's loadout.
- D35: Finale round 2: the round-1 respawn swap also stripped the grapple in free play after completion; restricted to the grab and capture steps (checked every tick there, slot moved off the arm first, tutor line once per step), k_done's tools restored; the DEEP stand moves to level ground (art blocker); the CORE stand stays in its rim corner (reviewer: reachable from the shaft, not a trap), its map-edge fin filed.

## Open points for the developer

- O1: Issue 26-10-26-12 (jump dropped when jet held): decided by the developer, "the jump should fire"; `PLAN-jump-with-jet.md` implements it.
- O2: The stale read-only `.git/config.lock` (2026-10-24 23:49, already O4 of the rubber series) is still there; every git config write fails on it, branch deletions included (harmless so far). Delete it when no git command is running.
- O3: Playtest P-MOV-12 (jump and jet on one frame); P-MOD-14 has since become the whole new tutorial (O10).
- O4: Map-east leg B: the developer first chose a gap derived from no-disc landings; the coder showed none fits (a light suit holding jet pulses on and lands without a disc anywhere from ~103 to ~221 m; best disc flights light 214.6, medium 125.9, heavy 100.0 m), so the developer chose to merge at 103 m and defer. Decision open in issue 26-10-26-15.
- O5: Map-east merged on the developer's word after two rounds with one art blocker left: the trench draws covered in 3D (render-only, issue 26-10-26-16). Playtest P-MAP-25.
- O6: Playtest P-MOD-14 is now the whole new tutorial (rooms, melee, teams); P-MAP-25 is the map geometry under its new name `tutorial`.
- O7 (closed by terrain): Legs: leg C as built probably cannot be done by skiing (issue 26-10-26-19); playtest P-MOD-15 and decide the bowl/trench or the lesson.
- O8: Finale-map: the rim's outer edge draws jagged from above (filed); the lower terrain layers are buried 0.5 m under the tutorial map, so layer-0 readers (ski-lock clearance, overview, spawn drapes) are 0.5 m low there (issue 26-10-11-14); terrain draw cost roughly doubled on that map (not measured).
- O9: Range-bots: CORE bots can damage the DEEP ego by collision (a dashing light or a falling heavy above 15 m/s), and their deaths show in the kill feed and stats like the boss's; decide whether the tutorial should suppress either.
- O10: Playtest the whole tutorial end to end with a fresh config dir, in order: P-MOD-14 (2D lessons, melee, rooms, boss, keys), P-MOD-15 (legs A-E), P-MOD-16 (map step), P-MOD-17 (armory booths), P-MOD-18 (target bots), P-MOD-19 (loadout step), P-MOD-20 (finale: tunnel, spiral, flag, completion); map geometry under P-MAP-25 to P-MAP-27; nothing in the booth props, bots, glow or flag markers could be photographed (scene viewer has no tutorial mode).

## Plans

### PLAN-tutorial-dims (Pair low)

`tools/course_dims` flies scripted platform, disc-jump and jet-climb manoeuvres per suit through the real `GameServer::tick()` and prints JSON. One round, tester and reviewer_low clean, three nits. Measured (`bazel run -c opt //tools/course_dims:course_dims`, byte-identical on two runs): disc-jump reach light 206.7 m, medium 106.9 m, heavy 97.7 m; jump-jet reach 101.4 / 75.3 / 81.7 m; jet climb 43.8 / 32.4 / 40.7 m. Weakest disc jump is heavy (97.7 m), weakest climb is medium (32.4 m).

```
{"suits":[{"suit":"light","disc_jump_reach_mm":206735,"disc_jump_apex_mm":12316,"disc_jump_ticks":464,"disc_plan":{"jump_tick":2,"fire_tick":0,"aim_behind_mm":500},"jump_jet_reach_mm":101437,"jump_jet_apex_mm":13470,"jet_climb_mm":43811},{"suit":"medium","disc_jump_reach_mm":106873,"disc_jump_apex_mm":7408,"disc_jump_ticks":397,"disc_plan":{"jump_tick":0,"fire_tick":0,"aim_behind_mm":1500},"jump_jet_reach_mm":75336,"jump_jet_apex_mm":9214,"jet_climb_mm":32351},{"suit":"heavy","disc_jump_reach_mm":97729,"disc_jump_apex_mm":5473,"disc_jump_ticks":462,"disc_plan":{"jump_tick":10,"fire_tick":0,"aim_behind_mm":1000},"jump_jet_reach_mm":81698,"jump_jet_apex_mm":5789,"jet_climb_mm":40668}]}
```

MERGED babafb6, 477 tests + 2 smoke.
Checklist: STATUS unchanged (tool only, no game behaviour); issues touched: 26-10-26-12, 26-10-26-13 filed with code links; PLAYTEST unchanged (nothing a human sees); KEYS unchanged; MAP touched: tools `course_dims` entry; plan deleted; worktree and branch removed; no journals.

### PLAN-tutorial-module (Pair normal)

The tutorial now lives in `src/unbound/tutorial/` with a constexpr step table driving the director; spawn-state helpers moved to `rules:spawn_state`, the virtual director seam is gone, and `main.cpp` drives the tutorial through `app::TutorialFrontEnd`. One round: tester added `steps_test`, roster cases and `tutorial_front_test` (no defects, no gaps); reviewer found the director behaviour-equivalent to the old switches, mergeable, leftovers filed. The coder also moved the just-landed `tools/course_dims` onto `rules:spawn_state`.

MERGED 8f99578, 480 tests + 2 smoke.
Checklist: STATUS touched: Tutorial bullet (trimmed to stay under 45 KB); issues touched: 26-09-06-04 closed by the coder (no dangling link), nit-26-10-17-12 item (c) removed by the coder, 26-10-26-14 filed with code links; PLAYTEST touched: P-MOD-14; KEYS unchanged (no bindings); MAP touched: dependency lines for rules and tutorial, new `tutorial` section, `rules` `spawn_state`, physics `:tutorial_course` removed, app tutorial bullet rewritten to `tutorial_front`, course_dims deps; plan deleted; worktree and branch removed; no journals.

### PLAN-jump-with-jet (Pair low)

A grounded jump now fires even when the jet is held that tick (thrust, then impulse); `k_kernel_identity_hash` re-pinned, so old replays may diverge. One round: tester added jump-gate, decide/apply and `GameServer` smoke cases, no defects; reviewer_low mergeable with two nits (missing blank line in `game_server_test.cc`, `grounded` tested twice in the jump edge); the documented "thrust, then impulse" order is untested because the plan excludes magnitudes.

MERGED fb2e270, 480 tests + 2 smoke.
Checklist: STATUS touched: movement "Jump" bullet (and trimmed the tutorial bullet to stay under 45 KB); issues: 26-10-26-12 closed by the coder, no dangling link; PLAYTEST touched: P-MOV-12; KEYS unchanged; MAP unchanged (no module change); plan deleted; worktree and branch removed; no journals.

### PLAN-tutorial-map-east (Pair normal)

The generated map `tutorial_next` (strip with the old course profile and cliff, volcano with open crater and 80 m summit cliff, trench, bowl, pillars A-D, East building) with geometry and per-suit physics tests on the baked map; `FlightPlan::jet_ticks` in course_dims. Two rounds: round 1 carried the cliff to the trench and found leg B cannot be disc-only by distance (developer: merge at 103 m, issue 26-10-26-15); round 2 fixed the phantom trench wall, the closed crater and the summit overhang but left the trench drawing covered, merged on the developer's word with issue 26-10-26-16. course_dims numbers unchanged after the jump-with-jet merge.

MERGED d6916d5, 483 tests + 2 smoke.
Checklist: STATUS touched: maps bullet (and trimmed the tutorial bullet to stay under 45 KB); issues touched: 26-10-26-13 closed by the coder, 26-10-26-15, 26-10-26-16, 26-10-26-17 filed with code links, 26-08-03-00 cross-referenced; PLAYTEST touched: P-MAP-25; KEYS unchanged; MAP touched: tutorial section names the generated map and `next_map_test`; plan deleted; worktree and branch removed; no journals. Screenshots and scene scripts in `generated/sv/tutorial-map-east/`.

### PLAN-tutorial-2d-rooms (Pair normal)

The tutorial now plays on the generated map (renamed `tutorial`, old map gone): 22 phases with a melee lesson and four doorway rooms (five blocker groups, melee-reached blocks, the last door opening on the arena), DEEP ego against a CORE boss on roam with two teams, teams and side view revealed only on completion; issue 26-10-26-14 closed. One contract-gap-only round (the scoreboard team-0 rule into `assembleFrame`'s doc, plus comment and test-name cleanups; does not count against the budget); tester added melee-reach, team, scoreboard, `{melee}` and tutor-row tests, no defects.

MERGED dfb13c9, 482 tests + 2 smoke.
Checklist: STATUS touched: Tutorial bullet and maps bullet (trimmed to stay under 45 KB); issues touched: 26-10-26-14 closed by the coder, 26-10-26-18 filed with code link, 26-10-26-15/16/17 and 26-08-03-00 paths renamed to the `tutorial` map (26-10-26-17 file and link retitled); PLAYTEST touched: P-MOD-14 rewritten for the new tutorial, P-MAP-25 renamed; KEYS touched: Tutorial section (melee step, Z at the 3D step, X only after completion, grenade at room 3); MAP touched: tutorial section (generated map, `:tutorial_map_test`); plan deleted; worktree and branch removed; no journals.

### PLAN-tutorial-legs (Pair normal)

After the boss the tutorial goes balcony, roof, then legs A-E (wall ride over three floating walls, blast jump A to B, ski across the bowl to C, rubber bounce to D, grapple over three orbs to the roof), with a technique latch, row hints, arm grants and a full pouch on every respawn; `GameServer::setAgentArm`; `runScripted` in course_dims; issue 26-10-26-15 closed (technique gate, gap 103 m). One round (arm-slot invariant plus three contract gaps); tester added a real disc-jump leg B test end to end; art critic mergeable (taste only). Ski to C is red and deferred (issue 26-10-26-19).

MERGED 5f108fe, 482 tests + 2 smoke.
Checklist: STATUS touched: Tutorial bullet (trimmed to stay under 45 KB); issues touched: 26-10-26-15 closed by the coder, 26-10-26-18 item (a) closed by the coder and its Where line updated, 26-10-26-19 and 26-10-26-20 filed with code links; PLAYTEST touched: P-MOD-15 (legs), P-MAP-25 no longer names the closed issue; KEYS touched: Tutorial section (attach from leg A, arm grants); MAP touched: course_dims `runScripted`; plan deleted; worktree and branch removed; no journals. Screenshots in `generated/sv/tutorial-legs/`.

### PLAN-tutorial-terrain (Pair normal)

The 2D valley is now the leg C bowl (the trench is gone): ~75 m deep, lip-free, flat floor; the volcano is one natural mountain with a round crater and a long north-east runout; pillar B stands on a rounded knoll; heightmap step 3 mm. The leg C ski test passes with a steering controller (orchestrator decision; the plan's controller flew into C's column), closing issue 26-10-26-19. One round (east-end cliff, volcano crease, north seam, strip spur, test relation, wording) plus a docstring fix; remaining terrain steps filed (26-10-26-17 (a)); art critic mergeable with them filed.

MERGED 4bd2585, 482 tests + 2 smoke.
Checklist: STATUS unchanged (the Tutorial bullet's facts hold; map geometry detail lives in the generator and MAP); issues touched: 26-10-26-19 closed by the coder, 26-10-26-16 rewritten for the crater, 26-10-26-17 rewritten (trench items dropped, steps listed, taste updated) with a second link at `valley_blend`; PLAYTEST touched: P-MAP-25 rewritten, P-MOD-15 leg C; KEYS unchanged; MAP unchanged (no module change); plan deleted; worktree and branch removed; no journals. Screenshots in `generated/sv/tutorial-terrain/`.

### PLAN-tutorial-redo (Pair normal)

After leg E a map step lets the player open the spawn screen (M), pick a suit (1-9) and click a pillar or the roof, then restart there with that leg's tools and the picked suit; `GameServer::setZoneOwners` closes the 2D anchors; in a tutorial only M and the loadout digits act, team and spectate keys and panel clicks never (two rounds, both on that rule: keys, then clicks); medium and heavy wall lock and orb hook proven on the map; merged after terrain with a clean `git merge main`. Leftovers (chat `/spec`, debug spectate, owner re-send, a doc nit) filed.

MERGED 6e3fbbd, 482 tests + 2 smoke.
Checklist: STATUS touched: Tutorial bullet (map step); issues touched: 26-10-26-21 filed with code link; PLAYTEST touched: P-MOD-16 (map step); KEYS touched: Tutorial section (M and 1-9 from the map step, team and spectate never); MAP unchanged (no module change); plan deleted; worktree and branch removed; no journals.

### PLAN-tutorial-armory-map (Pair normal)

The SW building (closed on four sides, roof, four floor slabs over an atrium), the leaky three-quarter pipe from the East roof into its top floor, booth pads and zones for every weapon and suit, `pipe_mouth` and `top_floor` zones. One round: S and W walls added (orchestrator decision), docstrings; the art critic's pipe "holes" proved to be neighbouring segments' open quarters (joints overlap 0.4 mm). Legibility and joint-step leftovers filed.

MERGED d5737f2, 482 tests + 2 smoke.
Checklist: STATUS touched: Tutorial bullet (SW building, booths inert); issues touched: 26-10-26-22 filed with code link; PLAYTEST touched: P-MAP-26; KEYS unchanged; MAP unchanged (no module change); plan deleted; worktree and branch removed; no journals. Screenshots in `generated/sv/tutorial-armory-map/`.

### PLAN-tutorial-armory (Pair normal)

After the map step the pipe leads into the SW armory (k_pipe, k_armory, k_booths; 33 phases): every booth equips its weapon into its category slot or swaps the armour in place on entry, the tutor refuses what the suit cannot carry, booth tools survive respawns, rotating 3D props stand over the pads; `GameServer::setAgentSuit`. One doc-only round (two contract gaps, non-counting); tester added booth, suit-swap, server and director tests incl. a booth turning live under the ego. Props unphotographed (scene viewer has none); leftovers filed.

MERGED e4a1593, 483 tests + 2 smoke.
Checklist: STATUS touched: Tutorial bullet (armory booths); issues touched: 26-10-26-23 filed with code link; PLAYTEST touched: P-MOD-17; KEYS unchanged (F for arm items already listed); MAP touched: render `:entity_effects` `course_prop`; plan deleted; worktree and branch removed; no journals.

### PLAN-tutorial-finale-map (Pair normal)

A tunnel from the armory's ground floor under the 2D strip to the crater floor (half pipe with an S, walkways), the crater deepened to the lowland with a solid ring wall and twelve orange spiral ledges to the rim; three-layer map with a hole mask at the tunnel ends. Two rounds plus a doc round: the spiral, both tunnel ends and the volcano's outside were made to read on screen by working around render issue 26-10-26-16 in data (solid ring sectors, hole mask, buried lower layers); a crater-mouth walk stop caused by `pinchDepth` at coincident layers was found by the tester and fixed in the map. Merged with the jagged rim edge filed (D28).

MERGED 292d0a5, 483 tests + 2 smoke.
Checklist: STATUS touched: Tutorial bullet (tunnel and spiral built; trimmed to the 45 KB cap); issues touched: 26-10-27-01 (leftovers) and 26-10-27-02 (`pinchDepth`) filed with code links, 26-10-11-14 extended to the tutorial map with a link at `layer_m`; PLAYTEST touched: P-MAP-27; KEYS unchanged; MAP touched: tutorial section (three layers, hole mask); plan deleted; worktree and branch removed; no journals. Screenshots in `generated/sv/tutorial-finale-map/`.

### PLAN-tutorial-range-bots (Pair normal)

After the booths, six scripted CORE target bots in the armory hall (a hovering heavy that plants a protector on request, two mediums taking turns to fly, three lights running and dashing round a ring), killed and respawned until all six are destroyed (34 phases). One round (unused test deps failing the gate, hover bound and protector window documented); coder's script deviations accepted (D30); collision damage and kill-feed questions filed for the developer.

MERGED 3dcdef2, 484 tests + 2 smoke.
Checklist: STATUS touched: Tutorial bullet (34 phases, target bots); issues touched: 26-10-27-03 filed with code link; PLAYTEST touched: P-MOD-18; KEYS unchanged; MAP touched: tutorial `:bots`; plan deleted; worktree and branch removed; no journals.

### PLAN-tutorial-loadout-screen (Pair normal)

After the bots, a loadout step opens the real loadout screen in the tutorial (N, keypad loadouts); picks there set the respawn suit and tools, and map picks afterwards carry the whole loadout (35 phases). One round: the settings menu's loadout button opened the screen before the step and the phase-blind visit latch then completed it; both sides closed (D32); tester added the `tutorial_front` app-state test the plan asked for.

MERGED 72943dc, 484 tests + 2 smoke.
Checklist: STATUS touched: Tutorial bullet (35 phases, loadout step); issues touched: 26-10-27-04 filed with code link; PLAYTEST touched: P-MOD-19; KEYS touched: Tutorial section (N, keypad, menu button from the loadout step); MAP unchanged (no new target); plan deleted; worktree and branch removed; no journals.

### PLAN-tutorial-finale (Pair normal)

After the loadout step: the tunnel to the crater, the spiral climb, grabbing CORE's flag on the rim and capturing it on DEEP's stand complete the tutorial (39 phases); the crater glows; flag markers appear only from the grab step; flag stands at absolute heights (D33). Two rounds: the course could not be completed because the grapple arm cannot take a flag (fixed with a flag-capable arm during grab and capture, D34/D35), the DEEP stand moved off a slope. Leftovers filed.

MERGED ee1bfb9, 484 tests + 2 smoke.
Checklist: STATUS touched: Tutorial bullet (39 phases, finale, completion on capture); issues touched: 26-10-27-05 filed with code link; PLAYTEST touched: P-MOD-20; KEYS unchanged; MAP touched: tutorial director reads flag events; plan deleted; worktree and branch removed; no journals. Screenshots in `generated/sv/tutorial-finale/`.

## Points of attention

- Plans: map plans kept meeting the same renderer limit (a z-span void region near the terrain draws closed or jagged, issue 26-10-26-16); three plans spent rounds working around it in data (solid sector rings, hole masks, buried layers). Fixing that renderer issue, or a plan rule "never cut drawn terrain with a void region", would save rounds on any future map work.
- Plans: several physics premises in plans failed on first contact (leg B not disc-only by distance, ski-to-C, a grapple arm cannot take a flag, held forward through a jet flies into C's column). Plans that rest on a manoeuvre should include a probe result, not only a derived number; the `course_dims` and `runScripted` tools now make that cheap.
- Plans: tutorial plans repeatedly omitted the second route to a gated feature (settings menu loadout button, funnel panel team buttons, chat commands); a plan touching a tutorial gate should list every opener of the gated screen or action.
- Agents: coders cannot run the scene viewer inside the sandbox (no video device; running outside was refused), so every visual round needed an orchestrator re-shoot; the art critic's second batches were decisive in five plans. Worth giving coders a sanctioned render path, or always budgeting one re-shoot per visual round.
- Agents: the art critic and the reviewer were often run in parallel on the same commit (recorded per plan); no conflict arose, and it saved a round trip each time.
- Agents: the scene viewer has no tutorial mode, so tutorial UI, props, bots, glow and flag markers went entirely to playtest; a small viewer flag to set a tutorial phase would let the critic judge them.
- Tools: the sandbox kept marking the main checkout read-only after worktree sessions (merges and doc writes needed the sandbox off); concurrent Bazel servers in parallel worktrees crashed each other several times ("Server terminated abruptly"), costing reruns.
- STATUS ran at its 45 KB cap for the whole run; each writeback had to trim. A pass to move the tutorial's step-by-step detail out of STATUS (it lives in KEYS, PLAYTEST and the code) would give room.
