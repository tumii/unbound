# PLAN-backside-leftovers: what is still open from the backside series (umbrella)

Status: ready (umbrella). Landed: L1 skin and deep, L3 paths, L4 caps. Open: L2 slivers (revision 4 ready; the coder continues on the kept branch `worktree-agent-aafc13d737f5f62bc`)
Pair: per sub-plan (L1 and L4 `art-ultra`, L2 and L3 normal)
Backlog source: docs/backlog/final-backside-redesign.md, "all thruster, utility and aux arm roots shall be embedded into the back ridge, nothing shall float" and "handover animations should not be blocked or clip".
Concept sources: none beyond the backlog draft (render look and hand-over paths).
Replaces: `PLAN-backside-finish`, `PLAN-backside-thruster-fields` and `PLAN-backside-handover`, whose landed steps are in git. When this plan is committed the three are deleted.

## Series state

Everything else has landed: slide table, main fields, heel-orb rule, slid orbs, shoulder/waist fields, foot art, heavy bends, slide rows, the hand-over measure, re-key, tubes, pivot, left grip and large hang, and the shoulder roots (ISSUE 26-11-25-14, 18ef6ca).
This plan holds only what a coder can still pick up. Each sub-plan is planned in its own planner session; probes are the planner's.

## Decided with the developer (carried over)

- ISSUE 26-11-25-07 (anvil top bare): the faction skin (CORE hex, DEEP scales) continues over the anvil's top face.
- ISSUE 26-11-24-11 (DEEP resting tube roots stand off its shallower ridge): fixed on DEEP's render side by covering or socketing the root region of its ridge. `k_tube_rows` roots stay: the rows are per suit, not per faction, and CORE's roots read right.
- ISSUE 26-11-25-06 (DEEP pauldron against the anvil): the plate clears the anvil or visibly rests on it.
- ISSUE 26-11-26-01 (DEEP heavy foot scale streaks and glints) and 26-11-24-19 (cyan slivers): fixed in the render, not accepted.
- The heavy's specular blobs are render shading, in scope here (ISSUE 26-11-16-18 (a), 26-11-17-02 (b), 26-11-29-02).
- Large-gun lift for a tube switch: measured and dropped. Do not revisit it as a lift; the pivot rework already moved the stowing gun's path.
- The heavy's bundle look (ISSUE 26-11-24-18) is accepted: no layout on the foot separates the trunks.
- Accepted and closed, files and links to delete (the orchestrator does it with this plan): ISSUE 26-11-24-07 (heavy mortar-active M launcher hip hold), ISSUE 26-11-16-01 (the whole issue).
- Out of scope: ISSUE 26-11-25-16 (legs and hip tassets do not move for the down-forward jets) is leg animation. ISSUE 26-10-19-02 stays with `docs/backlog/clear-arm-ready-paths.md`, except where L3 changes its figures.

## L1: planned, in two plans (status ready)

- `docs/plans/PLAN-backside-leftovers-skin.md` (first): flat skin mapping on every up-facing torso surface and the heavy's anvil, DEEP's heavy ridge ring baked without the anvil. Closes ISSUE 26-11-25-07, 26-11-26-01. P-REN-140.
- `docs/plans/PLAN-backside-leftovers-deep.md` (second; shares `suit_mesh.cpp`): DEEP tube-root sockets on the inset ridge, the heavy's shoulder chevrons' backward wrap 0.9. Closes ISSUE 26-11-24-11, 26-11-25-06. P-REN-141.
- Decided in planning: socketing, not covering (nothing can cover a root from behind without entering the stow gap); trimming the plates, not carving the anvil (a carve that clears every arm pose cuts 68 mm and both arm pads); every up-facing torso skin maps flat, not only the anvil's top.
- Probes `generated/probe/backside-leftovers-deep-{1..4}/`. The prober's sandbox has no GPU: scene-viewer renders fail there, so shots stay with the art coder.
- Moved to L2: the art-critic note on a small grey blob at the heavy trunk's cyan-trim end. Dropped as camera advice for the art coder (in the deep plan's shot list): the shoulder bases need close above-behind shots.

## L2: planned, implemented, revised three times (status ready)

- Revision 4 (2026-12-05): revision 3 failed the art check, with outline lines at weight 0.45 to 0.8 and blocks where its per-facet facing steps over bends. New rule:
  - an exact per-fragment facing from the smooth tube normal and the camera position, which both vertex shaders derive from their mvp as a new flat varying;
  - the facing fade runs from sin 50° to sin 65°;
  - it is multiplied by a fade on the stripe's face-on width.

  Probes `generated/probe/backside-leftovers-slivers-{3,4}/` (BASE 14e4309):
  - no stripe weight within 1 px of the outline out to 5 m;
  - no drawn band under 0.75 px;
  - face-on weight 1.0 out to 5 m;
  - no step at facet boundaries.

  Accepted: at 1 to 3 m, about a quarter of tube rotations show no stripe, and far stripes fade out.
- Revision 3 (2026-12-05): on the regenerated SPIR-V the branch's width rule still drew 1 px and dashed lines at orbit range: it counts a two-side stripe's width from one facet. The developer chose a second per-fragment fade by the facet's own facing, estimated from the screen derivatives of the model position: 0 at sin 15°, full at sin 30°. Probes `generated/probe/backside-leftovers-slivers-{1,2}/` (BASE 71a687c):
  - no drawn band under 0.75 px (the branch: 4121 pixels);
  - face-on stripes keep at least 0.954 of their weight;
  - range fade unchanged.

  The close 2 to 3 px outermost-side bands accepted in revision 2 go too. The coder continues on the kept branch. The older notes below are history.

- `docs/plans/PLAN-backside-leftovers-slivers.md`: a stripe fades by its own projected width in pixels (screen-space derivatives of the skin angle), per fragment; closes ISSUE 26-11-24-19. P-REN-142. Disjoint from L1's files.
- Revised after the first round. The art critic found close-range lines along the outlines still there: the outermost visible side of a 24-side tube projects 2 to 3 px wide, so it is a real band, not a sliver. The developer accepted such bands, and criterion 5 now rejects only sub-pixel, broken or flickering lines. The kept branch `worktree-agent-a2868d2398732e328` merges as is after a before set from `main` and the art critic's re-judgement. Its merge conflicts on one line of `tubes_a_switch.sh` (resolution: delete the line), and it also closes ISSUE 26-11-17-02, whose item (a) the paths plan closed.
- Decided in planning: the heavy's "blobs" are the CORE heavy's dome shells (`k_milk_shell` on chest, shoulders, shins, feet; `docs/background/core.md` "Grows translucent shells"; P-REN-46 "a smooth milky body with soft edges"), white in the scene viewer's default palette. Every suit draws with the same `k_suit_lighting`, so there is no shading fault to fix: ISSUE 26-11-29-02, 26-11-16-18 and 26-11-17-02 (b) close as by design, the finding goes to ISSUE 26-11-02-08 as item (m). The developer's "shared lighting change is fine" was not needed.
- The grey blob at the heavy trunk's cyan-trim end has no shot path; it is a follow-up for the art critic in the slivers plan's shots.

The original L2 notes, kept for reference:

- Slivers: a stripe covers two of a tube skin's 24 sides; the near stripe side seen edge-on within the last 15 to 30 degrees of the outline projects under a pixel and rasterizes as a broken bright line (55 to 100 % cyan, pale grey under an effect colour override, flickering in motion). `tubeStripeEdgeWeight` fades by one view direction per tube piece, not per fragment, and ends at facing 0.17 where a side can still be a pixel wide. Done when no stripe shows along a tube's outline from any camera: fade per fragment, or leave the edge-on sides out of the skin. Shots `generated/sv/backside-foot-art/{o_medium_rest_back,o_heavy_rest_back,e1_medium_quarter,s_medium_-800_-1400}`.
- Blobs: the heavy's chest dome as a soft white blob in front_left frames, a bright blob on the gun at the hand-over (`tools/scene_viewer/scenes/tubes_b_hand_back.sh`, `generated/sv/tube-handover-low/after/heavy/`), and large white specular patches on chest, shoulder and knees (`generated/sv/sidearm-reload-pose/heavy/pistol/p-70/frontleft/430.png`). Light and medium do not show them. Probably one cause (`entity_lighting.hpp` `tone_specular`, the heavy mesh material); the planner decides by probe whether it is one step. Done when the heavy's highlights are no larger or brighter than the light's and medium's under the same light.
- Also (art critic, shoulder step): a small grey blob at the heavy trunk's cyan-trim end.
- Probe lesson: `pack_ridge_test`, `mount_mesh_test`, `suit_mesh_test` and four more render targets are tagged `manual`, so `//...` skips them; a brief names them or runs `//:smoke`. The prober cannot render (no GPU in its sandbox).
- Where: `render/shaders/entity.frag` (`k_tube_stripe` branch), `render/tube_skin.hpp`, `render/entity_renderer.cpp` (`addSkinnedTube`), `render/entity_lighting.hpp`.
- Blast radius: `entity.frag` and `suit_mesh.cpp` are shared by every suit. The sliver fix and the blob fix are separate steps.

## L3: planned (status ready)

- `docs/plans/PLAN-backside-leftovers-paths.md` (after the slivers plan):
  - the medium's arm hangs straight back (90/90);
  - the light keeps 90/180 with its impaler residual -10.0 asserted;
  - a new part-level measure `measureSwitchParts` bounds every single-switch clip to at most 50 ms and records the overlap and interrupted ones;
  - closes ISSUE 26-11-28-01, 26-11-17-12, 26-11-26-02 and 26-11-17-02 (a);
  - P-ARM-81.
- Decided in planning:
  - the light keeps 90/180 because at 90/90 its railgun's top stands 185 mm above the helmet (probe -1, decision rule fixed before the run);
  - no switch-path geometry change: on single switches every clip is a moving one of at most 16 ms, so the residual rule accepts it, and (b) and (c) as recorded occur only in overlapping switches (probe -2).
- Probes `generated/probe/backside-leftovers-paths-{1,2}/` (BASE e51d346).

The original L3 notes, kept for reference:

- ISSUE 26-11-28-01: the light's and medium's utility-arm gun hangs straight back, then straight down (`arm_hang` 90/180), and the switching tube gun meets it (`measureTubeArmGun`, measured not promised):
  - medium, medium slot: -79.0 mm for every arm gun; impaler S and EX S -88.4;
  - light small slot: impaler S and EX S -10.0; medium small slot: impaler S and EX S -5.0; every other arm gun clears.
  The heavy was cleared by holding both segments straight back (90/90); bent hangs that keep the arm inside its soft reach cost the heavy's medium-slot paths 16 to 46 mm, so the same move needs measuring per suit. Done when each is cleared, or accepted with its depth recorded and asserted in `measureTubeArmGun`'s Doxygen. The heavy's impaler S/EX S -15.0 is already recorded there.
- ISSUE 26-11-17-12 (gun against gun on switch paths), items still open: (a) two guns stowing at once interpenetrate for about 20 ms in front of the chest, (b) an outgoing gun through the incoming one on a plain switch, (c) a stowing gun through a stowed gun and its tubes at the waist, (d) a stowing gun through the large gun being drawn. Scenes are in the issue file. The pivot rework changed the paths these were recorded against, so the first step is a measurement of whether each still happens. It changes path geometry, hence the developer's direction.
- ISSUE 26-11-17-02 (a): chaingun barrels through the right forearm and elbow on the stow and draw legs (medium and heavy, front_left, about 860 to 880). Re-check after the pivot; it may be gone.
- ISSUE 26-11-26-02: the stowed disc launcher S's sight block against the stowed disc launcher M (medium; `stowFitDepthMm` is 0 on every suit but measures the stow solids, not the drawn sight block). Measure it; clear or accept it with the depth recorded. Shot `generated/sv/handover-stow-turn/medium-disc/back-close/300.png`.
- Where: `animation/tube_layout.hpp`, `animation/tube_switch.hpp`, `animation/thruster_layout_check.hpp`, `unbound/modelling/suit/tube_arms.hpp` (`k_tube_rows`), `unbound/modelling/suit/suit_geometry.hpp`; `bazel run //tools/arm_layout:search -- --tubes --report`.
- Derived data: any change to `k_tube_rows` or `arm_hang` invalidates the recorded figures in `measureTubePaths`', `measureTubeRightArm`'s and `measureTubeArmGun`'s Doxygen, and ISSUE 26-10-19-02's list.

## L4: landed

The upper arms' up-facing faces map flat like the yoke top (P-REN-143).

## Housekeeping (orchestrator, with this plan)

- Delete the closed issue files and code links as each sub-plan lands.
- When L2 and L4 have landed, delete this umbrella.
- `docs/backlog/ZZZ-housekeeping.md` line 4 ("finish backside leftovers") points here.
- Rename leftovers in thruster code are done (slide rows); nothing remains from that list.

## Decided with the developer (L2, L3)

- L3, ISSUE 26-11-28-01: try the heavy's straight-back hang (90/90) on the light and medium; take it per suit where it clears without new clips, else record and assert the depth in `measureTubeArmGun`'s Doxygen.
- L3, ISSUE 26-11-17-12: measure all four after the pivot; fix (b) and (c) (single switches) with path geometry; accept (a) and (d) (overlapping switches) with depth and duration recorded.
- Residual policy (L3, also ISSUE 26-11-26-02 and 26-11-17-02 (a)): a residual the chosen fix cannot clear is accepted and asserted when at most 10 mm deep, or at most 50 ms for a moving clip; anything larger becomes a follow-up plan with the measurement attached.
- L2 blobs: a shared lighting change is allowed; the light and medium may shade differently afterwards.
- L2 revision: accept the 1.5 px and wider stripe bands on a close tube's outermost visible side, and merge the kept branch as is. Not chosen: a second per-fragment facing fade (recorded as a follow-up in the slivers plan).
- L4: plan the shoulder caps now (the art run's open point O1).
- L2 revision 3 (2026-12-05): the facet-facing fade (Gram estimate, no new shader input). Not chosen: an exact facing from a camera input, a one-side width rule (stripes would vanish at the default 5 m camera), accepting 1 px lines.
- L2 revision 4 (2026-12-05): an exact facing from a camera input (a flat varying derived from the mvp), fade sin 50° to sin 65°, times a face-on width fade. Face-on stripes about 2 px wide stay; far stripes may fade out; tubes may show no stripe from some sides. Not chosen: a fourth stripe (left as a follow-up), a wider fade (the outline lines return).
- L4 revision 2 (2026-12-05): skin the upper arm's shoulder end by the flat top mapping; drop the shoulder-ball branch.

## Open questions

None.
