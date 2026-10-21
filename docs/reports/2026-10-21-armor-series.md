# Armour series run (PLAN-armor-0 .. PLAN-armor-9)

Next: D4, O4

## Decisions taken without the developer

- D1: PLAN-armor-refit and PLAN-deep-heavy-shell deleted from `docs/plans/` (planner's note, PLAN-armor-0 hand-over); their history stays in git and in `docs/backlog/consolidate-armor-chapter.md`.
- D2: Order: armor-0 and armor-1 in parallel (disjoint files), then 2 → 9 strictly one after the other, as each plan's Sequencing says. `.handover/armor-handover.md` and `.handover/armor-probe/` are deleted once armor-0 merges (their subject, `armor_fit`, is gone then).
- D3: `releases.bazel.build` added to the project sandbox's network allowlist (developer's word). The gitignored `.handover/armor-probe/` broke `//...` on main after the merge (it depended on `render:armor_fit`); it was deleted with the journal as D2 planned, no revert needed.

## Open points for the developer

- O1: `docs/art/deep-core-armor-design-language.md` §3.6 still lists the mount frame and the hazard stripes, which the planning settled as obsolete. The file has no agent owner, so the orchestrator left it alone: edit it, or say the word and it gets rewritten. Answer: the developer reworks it separately.
- O2: `CLAUDE.md` says 248 test targets; the suite has 450. Answer: no exact number; the count was dropped from `CLAUDE.md`.
- O3: Sandboxed bazelisk downloads Bazel 9.3.0 again on every new server because `~/.cache/bazelisk` is not readable in the sandbox. Answer: `~/.cache/bazelisk` added to `sandbox.filesystem.allowRead`.

## Plans

### PLAN-armor-0-cleanup
Deleted `render:armor_fit`, `DrapedChevron`/`buildDrapedChevron` and `armorEnvelopeExcessMm` (−1054 lines) and fixed the comment wording; nothing drawn changes. Tester added nothing (no gaps), reviewer_low found nothing, no art critic (nothing visible).
MERGED 0b4d4ab, 450 tests + smoke 2/2, gates green.
Checklist: STATUS unchanged (never named armor_fit); issues touched: 26-10-03-00 retitled, item (c) dropped, link at `suit_mesh.hpp` updated; PLAYTEST, KEYS unchanged (nothing visible, no bindings); MAP touched: render mesh-builder line; plan deleted; worktree and branch removed; journals `.handover/armor-*` deleted.
