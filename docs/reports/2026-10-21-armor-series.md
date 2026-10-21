# Armour series run (PLAN-armor-0 .. PLAN-armor-9)

Next: D6, O6

## Decisions taken without the developer

- D1: PLAN-armor-refit and PLAN-deep-heavy-shell deleted from `docs/plans/` (planner's note, PLAN-armor-0 hand-over); their history stays in git and in `docs/backlog/consolidate-armor-chapter.md`.
- D2: Order: armor-0 and armor-1 in parallel (disjoint files), then 2 → 9 strictly one after the other, as each plan's Sequencing says. `.handover/armor-handover.md` and `.handover/armor-probe/` are deleted once armor-0 merges (their subject, `armor_fit`, is gone then).
- D3: `releases.bazel.build` added to the project sandbox's network allowlist (developer's word). The gitignored `.handover/armor-probe/` broke `//...` on main after the merge (it depended on `render:armor_fit`); it was deleted with the journal as D2 planned, no revert needed.
- D4: armor-1 merged with the art critic's two should-fix findings (the optic cluster reads as a smile; the heavy's corner optics nearly touch) filed as a `Decide:` issue (26-10-21-14) rather than sent back: both follow from the plan's numbers, not the code. The critic's "optics render pure white" is left to the existing P-REN-04 colour check (the viewer may draw a white player colour).
- D5: Issue 26-10-21-15 (googletest's CaptureStderr hardcodes /tmp, unwritable in the agents' sandbox; Bazel there only has processwrapper-sandbox, so no flag can remap /tmp) fixed on the developer's word by a coder_low outside the plan series, reviewed by reviewer_low without a tester pass (only the capture mechanism changed).

## Open points for the developer

- O1: `docs/art/deep-core-armor-design-language.md` §3.6 still lists the mount frame and the hazard stripes, which the planning settled as obsolete. The file has no agent owner, so the orchestrator left it alone: edit it, or say the word and it gets rewritten. Answer: the developer reworks it separately.
- O2: `CLAUDE.md` says 248 test targets; the suite has 450. Answer: no exact number; the count was dropped from `CLAUDE.md`.
- O3: Sandboxed bazelisk downloads Bazel 9.3.0 again on every new server because `~/.cache/bazelisk` is not readable in the sandbox. Answer: `~/.cache/bazelisk` added to `sandbox.filesystem.allowRead`.
- O4: Look at `generated/sv/armor-1-eyes/heavy-mesh-front-1m2/100.png` (issue 26-10-21-14): do the optics read as insect eyes or as a grin? Best judged again after armor-9 puts the mandible chin plates below them. The backlog draft `consolidate-armor-chapter.md` still says "6 on the light, 8 on the me..." (stale; backlog is yours).
- O5: A fresh worktree's first Bazel call fetches the module registry from `bcr.bazel.build` (and GitHub); the coder allowed them per command. Add them to the sandbox's network allowlist?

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
