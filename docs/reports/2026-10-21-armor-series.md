# Armour series run (PLAN-armor-0 .. PLAN-armor-9)

Next: D9, O10

## Decisions taken without the developer

- D1: PLAN-armor-refit and PLAN-deep-heavy-shell deleted from `docs/plans/` (planner's note, PLAN-armor-0 hand-over); their history stays in git and in `docs/backlog/consolidate-armor-chapter.md`.
- D2: Order: armor-0 and armor-1 in parallel (disjoint files), then 2 → 9 strictly one after the other, as each plan's Sequencing says. `.handover/armor-handover.md` and `.handover/armor-probe/` are deleted once armor-0 merges (their subject, `armor_fit`, is gone then).
- D3: `releases.bazel.build` added to the project sandbox's network allowlist (developer's word). The gitignored `.handover/armor-probe/` broke `//...` on main after the merge (it depended on `render:armor_fit`); it was deleted with the journal as D2 planned, no revert needed.
- D4: armor-1 merged with the art critic's two should-fix findings (the optic cluster reads as a smile; the heavy's corner optics nearly touch) filed as a `Decide:` issue (26-10-21-14) rather than sent back: both follow from the plan's numbers, not the code. The critic's "optics render pure white" is left to the existing P-REN-04 colour check (the viewer may draw a white player colour).
- D5: Issue 26-10-21-15 (googletest's CaptureStderr hardcodes /tmp, unwritable in the agents' sandbox; Bazel there only has processwrapper-sandbox, so no flag can remap /tmp) fixed on the developer's word by a coder_low outside the plan series, reviewed by reviewer_low without a tester pass (only the capture mechanism changed).
- D6: armor-2 merged with the art critic's two should-fix items (ribs at 5 m; mail visible on the chest plate's top face) filed as issue 26-10-21-16 rather than a further round; issue 26-10-10-04 (dark leg patches) closed on the critic's back, side and look-89 shots; issue 26-10-11-00 reworded (its "chest rings" are gone, the chest overshoot remains for the chest plan).
- D7: armor-3 merged although the art critic found the foot housings read as thin rings rather than cups (and the heavy's outer orb as a ball on a stalk): no blocker, nothing broken, and armor-4 and armor-5 reuse the housing; filed as issue 26-10-21-17 rather than a counted fix round. Foot-flame clearance could not be photographed (ground-effect domes, short jet) and became a P-REN-24 in-game step.
- D8: armor-4 round 1 makes the thruster firing rule refuse the dropped foot-orb directions too (the reviewer found a foot orb could still fire along a dropped column, through the heavy's shin shell): read as part of the developer's "drop those rays" decision; the coder stops if it reaches the simulation.

## Open points for the developer

- O1: `docs/art/deep-core-armor-design-language.md` §3.6 still lists the mount frame and the hazard stripes, which the planning settled as obsolete. The file has no agent owner, so the orchestrator left it alone: edit it, or say the word and it gets rewritten. Answer: the developer reworks it separately.
- O2: `CLAUDE.md` says 248 test targets; the suite has 450. Answer: no exact number; the count was dropped from `CLAUDE.md`.
- O3: Sandboxed bazelisk downloads Bazel 9.3.0 again on every new server because `~/.cache/bazelisk` is not readable in the sandbox. Answer: `~/.cache/bazelisk` added to `sandbox.filesystem.allowRead`.
- O4: Look at `generated/sv/armor-1-eyes/heavy-mesh-front-1m2/100.png` (issue 26-10-21-14): do the optics read as insect eyes or as a grin? Best judged again after armor-9 puts the mandible chin plates below them. The backlog draft `consolidate-armor-chapter.md` still says "6 on the light, 8 on the me..." (stale; backlog is yours).
- O5: A fresh worktree's first Bazel call fetches the module registry from `bcr.bazel.build` (and GitHub); the coder allowed them per command. Add them to the sandbox's network allowlist? Answer: yes; `bcr.bazel.build`, `github.com`, `codeload.github.com` and `*.githubusercontent.com` added to `sandbox.network.allowedDomains`.
- O6: Taste on the scale mail (art critic, `generated/sv/armor-2-mail/`): each scale gets its own round highlight, so the mail reads as domed honeycomb or sequins rather than angular carapace (a "string of pearls" down each thigh in motion); mail and plates are about equally bright at 1.5 m, so the plates no longer stand out and the mailed pelvis loses the dark hip gap; the mail cannot be switched off without the plates (`--mesh-armor off`).
- O7: For the planner: PLAN-armor-3's test-contract line "no ray of an orb points in a direction `thrusterForbidden` forbids" contradicted its own ray rule (an open cell's representative may lie in a forbidden cone); the header now documents that such rays are kept. Also: should the foot cups (issue 26-10-21-17) get a fix before armor-5 builds on the housing?
- O8: armor-4 stopped on a plan defect: the heavy's shin shell cut up to 10.6 mm into two diagonal exhaust columns of the outer foot orb (`k_foot_outer`, rays climbing inward/forward/up past the shin). Answer: drop those rays from the rest exhaust set (developer's choice over shifting or narrowing the shell arc, or re-planning); the coder states the rule in `suitExhaustRays`' contract and reports the knock-on on the armor-3 housing carve and flames.
- O9: For the planner (armor-4 review): the greave's cone is offset from the shin's (wider by up to ~3 mm at its top on the medium, its front corner poking ~1 mm into the lowest chevrons); the boot's base guarantee was loosened from "inside the drawn foot" to within 0.5 mm though the base did not change; the two-layer shell plates' outer layer floats `layer_gap` above the inner with nothing joining them.

## Plans

### PLAN-armor-0-cleanup
Deleted `render:armor_fit`, `DrapedChevron`/`buildDrapedChevron` and `armorEnvelopeExcessMm` (−1054 lines) and fixed the comment wording; nothing drawn changes. Tester added nothing (no gaps), reviewer_low found nothing, no art critic (nothing visible).
MERGED 0b4d4ab, 450 tests + smoke 2/2, gates green.
Checklist: STATUS unchanged (never named armor_fit); issues touched: 26-10-03-00 retitled, item (c) dropped, link at `suit_mesh.hpp` updated; PLAYTEST, KEYS unchanged (nothing visible, no bindings); MAP touched: render mesh-builder line; plan deleted; worktree and branch removed; journals `.handover/armor-*` deleted.

### PLAN-armor-1-eyes
The helmet optics are two falling lines per side, 3 / 4 / 5 for light / medium / heavy; `armorLayoutExtends` replaces the heavy-equals-medium assert. Round 1 closed one contract gap (`buildEyeOrbs` now returns no optics for a negative seat inflation, pinned by the tester) and did not count against the budget; reviewer_low mergeable, art critic no blockers, two should-fix items filed (D4).
MERGED c657161, 450 tests + smoke 2/2 (model_shot_test outside the sandbox, issue 26-10-21-15), gates green.
Checklist: STATUS touched: `suit_model` bullet (optics, `armorLayoutExtends`), and the scene viewer, profiling and bench bullets condensed to stay under 45 KB; issues touched: 26-10-21-14 (optics look), 26-10-21-15 (model_shot_test /tmp) filed with code links; PLAYTEST touched: P-REN-04 eye sub-step; KEYS unchanged (no bindings); MAP unchanged (no header added, moved or deleted); plan deleted; worktree and branch removed; journals none.

### Issue 26-10-21-15 (stderr capture)
`runModelShot` and `bakeMap` write their diagnostics to a passed `std::ostream`; no test uses googletest's stream capture any more, so the whole suite runs inside the sandbox. Review nit, not acted on: `map_compile_lib.hpp` includes `<iostream>` only for `bakeMap`'s `std::cerr` default.
MERGED 6140f3a, 450 tests + smoke 2/2 inside the sandbox, gates green.
Checklist: STATUS, PLAYTEST, KEYS, MAP unchanged (no behaviour, binding or module change); issue 26-10-21-15 and its link deleted on the branch; worktree and branch removed; journals none.

### PLAN-armor-2-mail-shader
Medium and heavy scale mail is now a pattern the entity shaders draw on the mailed undersuit parts (neck to ankle, yoke and pelvis included); the geometric scales, `buildScaleMail`, `undersuitRings` and `podScaleKeepOuts` are deleted. Round 1 closed one contract gap (`mailPatternAt`'s periods hold away from cell edges) plus a stale comment and three test-side items, and did not count against the budget; reviewer mergeable, art critic no blockers after a second batch (shimmer-free in motion, backpack marks pre-existing), two should-fix filed (D6), taste in O6.
MERGED 25c8dea, 452 tests + smoke 2/2, gates and shader check green.
Checklist: STATUS touched: `suit_model` bullet (mail), Tests bullet condensed (gate detail lives in MAP) to stay under 45 KB; issues touched: 26-10-10-04 closed with its link, 26-10-11-00 reworded, 26-10-21-16 filed with a link at `mailPatternAt`; PLAYTEST touched: P-REN-05 mail sub-step; KEYS unchanged (no bindings); MAP touched: render mesh builders (`mail_pattern.hpp`, mail tone); plan deleted; worktree and branch removed; journals none.

### PLAN-armor-3-feet
Foot orbs sit at ankle height in housings carved around their exhaust columns (`animation:thruster_housing`, `buildThrusterHousingMesh`, bridged into the ankle); boots grow 8 / 20 / 30 mm. The reviewer accepted all four coder deviations (light boot growth, rounded carve, grid-shift search, mirrored ray order) as the plan being wrong; round 1 (a test dependency failing the unused-deps gate, criterion 6's missing test, Doxygen and test nits, two header clauses the new tests rely on) changed no behaviour and did not count; art critic no blockers after two extra batches (D7).
MERGED 4f9276d, 453 tests + smoke 2/2, gates green.
Checklist: STATUS touched: `suit_model` bullet (feet), profiling, bench and scene-viewer bullets condensed to stay under 45 KB; issues touched: 26-10-05-00 (b) first half closed, 26-10-21-17 (housing look) and 26-10-21-18 (fold fallback, build time) filed with links; PLAYTEST touched: P-REN-24 new with an in-game flame sub-step; KEYS unchanged (no bindings); MAP touched: animation thrusters (`thruster_housing.hpp`), render mesh builders (`mount_mesh` housings); plan deleted; worktree and branch removed; journals none.
