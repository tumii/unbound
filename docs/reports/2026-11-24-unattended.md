# Unattended run 2026-11-24

Next: D22, O9

## Decisions
- D1: The secondary lane runs every ready non-backside plan in order; the backside lane follows planner-11-24's ready plans, pinged after each merge.
- D2: The reviewer's two nits on unstructured-band-mesher (a `std::out_of_range` throw when `lipschitz` is too small, which the header calls undefined; one inline comment in a test) were left unfixed.

- D3: merc-fall's hard cavity clip was judged from a reshoot by the orchestrator, not a second critic run (no visible change).
- D4: merc-fall's flames were not photographed; left to P-REN-125.
- D5: unstructured-meshes' crystal draws are self-lit (no scene or local light), a departure from the plan's "lighting unchanged"; accepted.
- D6: unstructured-meshes' highlight shoulder on rocks and cliffs, another departure that also dims gameplay lights on them; accepted for now, filed as 26-11-25-02 and asked in P-MAP-90.
- D7: unstructured-meshes ran no tester after round 2 (constants, shader and Doxygen wording only, no new testable claim); suite green.
- D8: backside-anvil's fix round changed only Doxygen (narrowed the inset and seat clauses instead of changing the code, as the reviewer recommended); the orchestrator read that diff instead of a second review.
- D9: frustum-cap-seams' and backside-anvil's plans both claimed playtest IDs already taken or reserved; filed under the next free numbers.
- D10: raindance_t2's fix round 1 moved kept roof structures 71 and 277 (the plan wanted them byte-equal) so the roofs rise with the raised pagoda bases; accepted.
- D11: raindance_t2's base z-fighting was fixed by lowering each cylinder's top 50 mm (a 5 cm step on the top) rather than editing the kept wings; accepted.
- D12: shoulder-waist-roots keeps a 3.29 mm strip between the CORE light shoulder trunk base and the utility arm's pad cone and a 0.12 mm graze of the heavy shoulder lead-in on its pad (both measured); widening them needs a root change, left for the planner (ISSUE 26-11-25-14).
- D13: raindance_ta-2 merged with the plan's side-tower and ledge geometry although the critic found it contradicts the classic; filed as 26-11-25-13 and asked in P-MAP-95 rather than invented by the coder.
- D14: main-fields came back with two plan gaps (heavy rear trunk 1.48 mm into the lower orb on (1,-1,1); suit_mesh smoke red, the mains' forward-down columns cut leg and pelvis armour). Sent to planner-11-24 for an addendum instead of having the coder narrow the render contracts.
- D15: katabatic-ta-2's centre-tower hollow cut fails the bake (cut plane crosses the host's slope above the hollow); sent back to planner-11-25-aux for a geometry or compiler revision rather than letting coder_low pick one.
- D16: main-fields Amendment 1 left one red case (medium seat form 0.99 mm into the opposite upper main's cell ray); sent to planner-11-24 for Amendment 2 instead of letting the coder widen the seat bound.
- D17: main-fields gave pack_ridge_test the long timeout (about 5 min after the wider exhaust fields) instead of sharding it, as suit_mesh_test and structure_mesh_test already have.
- D18 PLAN-app-icon merged with the plan's glow constants although the critic found the U not hollow; the coder measured it impossible within those constants and probed alternatives; filed as Decide ISSUE 26-11-25-20 (see O6).
- D19 PLAN-mapfixes-arx-2 merged with two rules added in its fix round (pier-detail stubs, pieces left unsupported by the deletions); the second also removed about 17 centre-line pieces the plan kept for part 3 (they would hover 0.55 m over the new rim), and removed N-line outer-face strips whose S twins stay (terrain-lookup frame unverified). Told the part-3 planner.
- D20 PLAN-mapfixes-arx-4: the plan's houses 3107/3687 reached 1.74 m into an aqueduct bay; moved them 1.94 m outward (200 mm clear) instead of changing the arcade test; bridge-row radius 26 m (one buttress at 25.55 m).
- D21 PLAN-backside-foot-art merged with two departures from the plan on the critic's recommendation: DEEP's ridge mailed on one ring (not a cross-body foot axis; the underside draws plain) and a shader change fading plate-mail highlights on every DEEP end cap; ISSUE 26-11-24-17 closed, -19 reopened (the coder closed it on an unseen fix).

## Open points
- O1: An extra tester ran in parallel after the session was cleared, because the handover did not say that one was already running. No harm was done; the handover note should list the running agents.

- O2: The session sat idle about 6 h waiting for a tester's finish notice that never came; it now reads the branch and runs a watcher on every resume.
- O3 (closed: accepted by the developer): unstructured-meshes' crystal light reaches about 10-12 m along the cliff and reads sage-mint on brown rock; the plan's "within a few metres" and "cyan" may need your call (P-MAP-90).
- O4: PLAN-backside-shoulder-waist-roots is implemented but blocked: the light/medium shoulder arm breaks three landed mesh clearances (DEEP medium chevrons 0.41 mm from a stow, MERC medium panel blend 3.43 mm, light inset mesh 0.35 mm past its plane). Sent to planner-11-24 for an amendment; branch worktree-agent-a429779528da2e8f9 waits, unmerged.
- O5 (closed: accepted by the developer): raindance_ta forward towers: side tower plays as a ramp, ledge as an unclimbable block (ISSUE 26-11-25-13, P-MAP-95); the plan's premise was wrong. Your call or the planner's.
- O6 Icon glow: 7/3 (hollow, thinner band), 8/3, or keep 9/6 and drop "hollow" (ISSUE 26-11-25-20; small sizes ISSUE 26-11-25-21).
- O7 Arx ruins: accept the solid blocks where arches were, or ask for arch openings (ISSUE 26-11-25-24).
- O8 DEEP end caps: accept the matte end caps on all DEEP mail, or limit the highlight fade to the ridge (P-REN-132 step 2).

## Plans
### unstructured-band-mesher
`buildSurfaceNetsBand` gives the dense mesher's triangles while sampling only bricks near the surface; tests check the result matches the dense mesher, the reduced call count, and a stadium-wall smoke case.
MERGED b50b8e0, 824 unit + 14 smoke.
Checklist: STATUS unchanged (no behaviour change for players); issues unchanged; PLAYTEST unchanged; KEYS unchanged; MAP touched: render mesh builders; plan deleted; worktree removed; no journals.

### backside-merc-fall
MERC's pack panel ends below the stow floor in a fall into the back, cut out hard round each chest orb; MERC's main stilts start in it. Closes 26-11-24-20. One fix round (Doxygen symbols, chest orb defined, cavity hard clip); art critic: mergeable, taste notes on a faint second lip and the heavy's crowded stilts.
MERGED 443f0d0, 825 unit + 14 smoke.
Checklist: STATUS touched: presentation pack sentence; issues touched: 26-11-02-14 cut to (d) and link retitled, 26-11-24-20 deleted by the coder; PLAYTEST touched: P-REN-125 added, P-REN-124 MERC line points to it; KEYS unchanged; MAP unchanged (no new header); plan deleted; worktree removed; no journals.

### unstructured-meshes
rock_garden's rocks, cliff and crystal draw as weathered surface-nets solids and a faceted, self-lit crystal that throws a static cyan light; feature blocks emit no planar geometry. Two fix rounds (seated block bottoms, crystal/wall light balance, bound documentation); art critic: mergeable after round 2.
MERGED 86cdfb1, 826 unit + 15 smoke.
Checklist: STATUS touched: presentation feature-mesh bullet; issues touched: 26-11-25-01 to -04 filed with code links; PLAYTEST touched: P-MAP-90; KEYS unchanged; MAP touched: render feature_mesh; plan deleted; worktree removed; no journals.

### unstructured-editor
The browser map editor draws, selects, moves and edits capsule structures and rocks, cliffs (with vertex editing) and crystals, and keeps each feature's authored form on save. No tester (the plan has no test contract), no picture (browser tool); the JavaScript was only read, never run. Reviewer: mergeable, two low defects filed.
MERGED b0a57b7, 826 unit + 15 smoke.
Checklist: STATUS touched: maps editor bullet; issues touched: 26-11-25-05 filed with link, 26-09-13-12 gains (d); PLAYTEST touched: P-MAP-91; KEYS unchanged (editor keys live in maps/tools/README.md); MAP unchanged (no C++ module); plan deleted; worktree removed; no journals.

### backside-anvil
The heavy's ridge top widens into an anvil, a rounded box both arm pads sit on, carved clear of the firable columns and the helmet's sweep. One contract-only fix round (inset and seat clauses narrowed to what the code does). Art critic: mergeable; DEEP's shoulder plate runs into the anvil's ends and the top carries no faction skin (filed).
MERGED ab41770, 827 unit + 15 smoke.
Checklist: STATUS touched: presentation ridge sentence; issues touched: 26-11-16-12 rewritten to the shoulder trunk through the pad, 26-11-25-06 and -07 filed with links; PLAYTEST touched: P-REN-126; KEYS unchanged; MAP unchanged (pack_ridge -> neck_form edge only, MAP lists modules); plan deleted; worktree removed; no journals.

### frustum-cap-seams
A box whose top or bottom is coplanar with a frustum cap no longer draws an outline line across the join; the cap's free rim keeps its outline. Stock maps draw no 3D crease outlines, so the art critic judged it on drop with an added box; the plan's raindance playtest was rewritten to drop (P-REN-127).
MERGED 205a483, 827 unit + 15 smoke.
Checklist: STATUS touched: presentation structure-outline bullet; issues touched: 26-11-25-08 (partial edges, linked) and 26-11-25-09 (raindance_t1 roof lune, for the raindance plans, no code link) filed; PLAYTEST touched: P-REN-127; KEYS unchanged; MAP unchanged; plan deleted; worktree removed; no journals.

### mapfixes-raindance-t1
raindance_t1 gets its own hand-edited source: one-piece round-backed bases (closing the roof lune), one-frustum flag towers with a room and balcony, floating-roof pagodas 2 and 3, one-piece slanted bridge pillars. Reviewer and art critic: mergeable, no round.
MERGED b04fb66, 828 unit + 15 smoke.
Checklist: STATUS touched: maps hand-edited sources; issues touched: 26-11-25-09 closed by the coder, 26-11-25-10 filed (map, no code link); PLAYTEST touched: P-MAP-92; KEYS unchanged; MAP unchanged; plan deleted; worktree removed; no journals.

### mapfixes-raindance-t2
raindance_t2 gets its own hand-edited source: closed round-backed bases, one-frustum flag towers with room, door and railed deck, floating-roof pagodas on skirted bevelled bases, a bar-free side tower and single bridge pillars. Two fix rounds (base-top z-fighting, buried then floating pagoda bases, roof B 1 m low); art critic: mergeable after round 2.
MERGED 8bd3fb1, 829 unit + 15 smoke.
Checklist: STATUS touched: maps hand-edited sources; issues touched: 26-11-25-11 filed (stale README, no code link); PLAYTEST touched: P-MAP-93; KEYS unchanged; MAP unchanged; plan deleted; worktree removed; no journals.

### mapfixes-raindance-ta-1
raindance_ta's team areas get a hand-edited source: closed round-backed bases with ramps and antennas, a square tapered flag tower with room, door and railed deck, floating-roof pagodas and bevelled pads. One fix round (base-roof z-fighting, round back lowered 50 mm as on t2), judged by the orchestrator from a reshoot.
MERGED c878209, 830 unit + 15 smoke.
Checklist: STATUS touched: maps hand-edited sources; issues unchanged; PLAYTEST touched: P-MAP-94; KEYS unchanged; MAP unchanged; plan deleted; worktree removed; no journals.

### mapfixes-raindance-ta-2
raindance_ta's mid-field becomes clean pieces: forward towers with sloped roof, antenna, side wedge and ledge, round heaps, and a symmetric bridge with rails, pillars and a barred roof. No fix round; the art critic found no artifacts but a side tower that reads as a ramp and a ledge that lost its stairs, both from the plan's own geometry (filed). The plan's prose count was wrong (83 structures, not 85).
MERGED 02268cd, 830 unit + 15 smoke.
Checklist: STATUS touched: maps hand-edited sources; issues touched: 26-11-25-13 filed (map, no code link); PLAYTEST touched: P-MAP-95; KEYS unchanged; MAP unchanged; plan deleted; worktree removed; no journals.

### backside-shoulder-waist-roots
Shoulder trunks root in the ridge's top corners (a short arm on light and medium, the anvil's rear corner on the heavy) and the heavy's waist trunks leave the ridge's flanks between the stow rows; closes 26-11-16-12. Blocked once on three clearance breaks, unblocked by the planner's Amendment 1 (hard rear cut near the arm); then one round (two over-strong header clauses, the CORE shoulder lead-in hook). Art critic: no blockers; the light trunk bases sit close to the utility arm's root.
MERGED 8c5a885, 831 unit + 15 smoke.
Checklist: STATUS touched: presentation root sentence; issues touched: 26-11-16-12 closed by the coder, 26-11-25-14 filed with its code link in thruster_root.cpp; PLAYTEST touched: P-REN-128, P-REN-92 known-line rewritten; KEYS unchanged; MAP unchanged (two new deps of render:thruster_root, no module change); plan deleted; worktree removed; no journals.

### backside-main-slide-table
The main orbs' firing slides become a header-only data table (`modelling/suit/thruster_slide.hpp`) with per-jet and interpolated lookups; `isMainThruster` moves into `thruster_placement.hpp`. No behaviour change yet (main-fields reads it). No fix round.
MERGED 812062b, 832 unit + 15 smoke.
Checklist: STATUS unchanged (no behaviour change); issues unchanged; PLAYTEST unchanged; KEYS unchanged; MAP touched: modelling thruster_slide; plan deleted; worktree removed; no journals.

### PLAN-mapfixes-katabatic-ta-1
Both katabatic_ta bases are authored pieces (plate, solid building with pylons, tapered arch tower, tilted bridge, bevelled pads), the voxel patch and artefact slab gone. Reviewer mergeable (2 nits: literal geometry pinned by the plan's contract, helpers without Doxygen); critic no blockers, three shots unusable, re-shot and judged by the orchestrator; taste items (team 2 deck in shadow, arches read as windows) in P-MAP-96.
MERGED a63bb4f, 833 + 15 smoke.
Checklist: STATUS unchanged (maps index bullet still holds); status/maps.md touched (seven exceptions, katabatic_ta entry); issues none filed; PLAYTEST P-MAP-96 added; KEYS unchanged (no bindings); MAP unchanged (no headers or targets moved); plan deleted; worktree and branch removed; no journals.

### katabatic_ta side tower fix (developer's request, no plan)
The side tower's block shrank to the pyramid's base and the tapered corner pillars now run up to the pyramid. Tester kept the four rewritten tower tests and added two; reviewer mergeable (nits: pillar inner edge unasserted, one probe 0.16 m from the taper); pictures judged by the orchestrator (generated/sv/kata-tower-fix/), no critic run.
MERGED 9fb4fed, 833 + 15 smoke.
Checklist: STATUS unchanged; status/maps.md touched (tower wording); issues none; PLAYTEST P-MAP-96 tower step rewritten; KEYS, MAP unchanged; no plan; worktree and branch removed.

### PLAN-mapfixes-katabatic-ta-2
Sniper and centre towers are authored tapered boxes with cut rooms; centre towers are two stacked hosts with a closed hall, four doors and a shaft (the revision after D15). Reviewer_low mergeable (nits: literal geometry, inline comments on test struct fields); critic mergeable, seam invisible, terrain no longer in the hall; interior flatness added to ISSUE 26-07-16-00 (e).
MERGED 70dc4d0, 833 + 15 smoke.
Checklist: STATUS unchanged; status/maps.md touched (towers); issues 26-07-16-00 extended; PLAYTEST P-MAP-97 added; KEYS, MAP unchanged; plan deleted; worktrees (this and the failed attempt) removed.


### PLAN-mapfixes-katabatic-ta-3
The voxel heaps in front of both katabatic_ta bases and the stepped pile beside team 2's pad are now rock features of 5, 5 and 2 stacked stones, and the carves under the heaps are gone. The tester added 8 cases, reviewer_low found no defects, and the art critic said mergeable with no blockers. Its taste points: the stones are boxy, and team 2's heap reads as a column from down its gully. I judged the re-shot side views myself and the stones are seated.
MERGED cfc00fa, 833 unit + 15 smoke.
Checklist: STATUS unchanged (summary still holds); touched: status/maps.md katabatic_ta entry; issues: filed 26-11-25-15 (loadMap region index doc), with its code link; touched: PLAYTEST P-MAP-98; KEYS unchanged (no bindings); MAP unchanged (no header or BUILD module change); plan deleted; worktree removed; no journals.

### PLAN-backside-main-fields (Amendments 1 and 2)
Main thrusters now fire along every downward and backward direction and straight out, except three decided pairs. A jet's orb slides where the rest position is blocked, legs no longer block a main's forward-down jet, and the armour checks read only the rays that can actually hit. One fix round:
- the pack carve was made exact during ray selection;
- the smoke test now checks the firing axis;
- Doxygen fixes.

The critic's "upper mains dark" blocker was a misreading (the dark orbs were the shoulder orbs); I settled it from a back shot rather than a second critic run. Flames pass through the thighs until the legs move, as the plan accepts (ISSUE 26-11-25-16).
MERGED aac802a, 833 unit + 15 smoke.
Checklist:
- STATUS: unchanged (summary holds).
- status/presentation.md: touched (thruster firing sentence, seat-form clause).
- Issues: filed 26-11-25-16, -17 and -18 with code links; 26-11-16-13 medium row updated.
- PLAYTEST: unchanged (the plan has no step; the render plan carries it).
- KEYS: unchanged.
- MAP: unchanged (headers modified, none added or moved).
- Plan deleted, worktree removed, journal folded.

### PLAN-backside-heel-orb-rule
Heel orbs no longer block a main's forward-and-down exhaust, closing the medium's dark band; no fix round.
MERGED 2189f03, 833 unit + 15 smoke.
Checklist: STATUS touched presentation main-field sentence; issues -16 extended, -19 filed, -17 closed by coder; PLAYTEST P-REN-129; KEYS, MAP unchanged; plan deleted; worktree removed.

### PLAN-app-icon
The client window carries the unbound shield icon; one contract-gap round (docstring) plus preview sizes; critic mergeable, should-fix on hollowness (D18) and small-size legibility filed.
MERGED d40e0af, 834 unit + 15 smoke.
Checklist: STATUS touched presentation window-icon bullet; issues -20, -21, -22 filed with links; PLAYTEST P-SHELL-08, P-WIN-16; MAP app and tools/logo; KEYS unchanged; plan deleted; worktree removed.

### PLAN-backside-slid-orbs
Drawn orbs, trunks, stilts and flames now start from the slid centre; one tester fix round (the smoke and the 26-direction test now steer down with thrust_z instead of overwriting the sim's thrust); critic mergeable after a second batch showing the heavy back-down-out case.
MERGED a905f9c, 834 unit + 15 smoke.
Checklist: STATUS touched presentation slid-orb clause; issues -18 closed by coder, none filed; PLAYTEST P-REN-130; KEYS, MAP unchanged; plan deleted, umbrella item (a) left to the planner's uncommitted file; worktree removed.

### PLAN-mapfixes-arx-1
arx_novena_ta's bases are authored pieces (podium, main building, inner buildings, towers, annex, kiosks, pagodas, pad); no fix round; critic mergeable after a second batch for the house.
MERGED bc1b19b, 835 unit + 15 smoke.
Checklist: STATUS touched maps hand-edited exceptions (eight); issues -23 filed (openings in shadow); PLAYTEST P-MAP-99 with the podium-skirt question; KEYS, MAP unchanged; plan deleted; worktree removed.

### PLAN-backside-shoulder-waist-fields
Shoulders fire every way without an inward part and slide out for forward-down; the heavy's waist fires outward, back, down and forward; one contract-gap round (the shoulder's zero-slide region stated exactly), not counted.
MERGED f9f5466, 835 unit + 15 smoke.
Checklist: STATUS touched presentation thruster-field sentence; issues none; PLAYTEST P-REN-131; KEYS, MAP unchanged; plan deleted, umbrella item (b) left to the planner; worktree removed.

### PLAN-mapfixes-arx-2
The aqueduct is a 7.5 m half-pipe with ledges, block piers, tube arches, open bends, ends into the hill and four roofed gates; one fix round (C axis typo 54 mm, pier stubs, unsupported leftovers); 3475 structures, 372 regions (plan's counts were off).
MERGED db9bea1, 835 unit + 15 smoke.
Checklist: STATUS touched maps arx entry; issues none; PLAYTEST P-MAP-100; KEYS, MAP unchanged; plan deleted; worktree removed.

### PLAN-classic-map-outlines
All 23 classic and default map sources and the three converters set black structure outlines; no fix round; critic mergeable, closer coverage of three maps and motion left to the playtest.
MERGED 6dcd0bf, 835 unit + 15 smoke.
Checklist: STATUS touched maps (outline sentence); issues 26-09-13-02 (c) extended with the arch strokes; PLAYTEST P-MAP-101; KEYS, MAP unchanged; plan deleted; worktree removed.

### PLAN-mapfixes-arx-3
The three jumps are ramp, flat, ramp over an open trough, and the centre strip is block rows on side arcades with bridges, towers and a central block; no fix round; critic mergeable after a second batch; 2938 structures.
MERGED bc38084, 835 unit + 15 smoke.
Checklist: STATUS touched maps arx entry; issues none (arch strokes already in 26-09-13-02 (c)); PLAYTEST P-MAP-102; KEYS, MAP unchanged; plan deleted; worktree removed.

### PLAN-mapfixes-arx-4
Puddles removed, field houses as body plus gable roof, mini bridges as deck on arch, ruins simplified; one house pair moved off the aqueduct (D20); critic mergeable after a second batch; 1645 structures.
MERGED 9ad2b18, 835 unit + 15 smoke.
Checklist: STATUS touched maps arx entry; issues -24 (ruin arches), -25 (N/S face strips) filed; PLAYTEST P-MAP-103; KEYS, MAP unchanged; plan deleted; worktree removed.

### PLAN-backside-foot-art
The spine foot flares to rounded corners, main trunks leave it through necks, DEEP's ridge keeps its rows on one ring with a matte underside, tube stripes fade at the outline; one fix round (ragged trunk/fillet crossings replaced by necks, D21).
MERGED 53c0d02, 836 unit + 15 smoke.
Checklist: STATUS touched presentation ridge sentence; issues -16/-17 closed, -19 restored with cause, 26-11-26-01 filed; PLAYTEST P-REN-132, P-REN-124 judge note; MAP render spine_foot; KEYS unchanged; plan deleted, umbrella item (c) left to the planner; worktree removed.
