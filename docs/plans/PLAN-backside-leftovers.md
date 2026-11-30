# PLAN-backside-leftovers: what is still open from the backside series (umbrella)

Status: draft (umbrella; three sub-plans below, none planned yet)
Pair: per sub-plan (L1 and L2 `art-ultra`, L3 normal)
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

## L1 `backside-leftovers-deep`: the ridge and pack skin on DEEP and the heavy's anvil (art-ultra)

Closes ISSUE 26-11-24-11, 26-11-25-06, 26-11-25-07, 26-11-26-01.

- Roots: DEEP's medium-slot tube roots show full end discs standing clear of the ridge; the small rows already disappear below the chevrons. Target: inner ends vanish into the ridge with at most a sliver of rim, or the developer accepts the look in P-ARM-65. Shots: `generated/sv/backside-tube-roots/x_t2_medium_smallroot`, `x_t2_medium_mediumroot`, `x_t2_heavy_smallroot_12m`.
- Pauldron: on the heavy DEEP the plate's inner rim meets the anvil's rounded outer end (about 260 to 300 mm out, 1790 to 1830 mm up) with no air between them. Shots `generated/sv/backside-anvil/x2_pauldron_{front,rear,level}`. The anvil's clearances were measured to stows, orbs and helmet, not to DEEP's plates.
- Anvil top: CORE's hex and DEEP's scales stop at the rear face and edge. Shots `generated/sv/backside-anvil/t{1,2}_{empty,full}_top`.
- Foot: under the wearer's-right lower launcher a patch of scale lines compresses to vertical comb streaks, with two white glints in the cusps between brim plates (`generated/sv/backside-foot-art/g2_heavy_foot`, about (653-680, 303-330), (590, 340), (640, 345); visible from about 0.9 m). Done when the rows read as down-lapping scales from every camera, no streak or glint larger than a scale.
- Where: `render/pack_ridge.cpp` (`anvilOutsideMm`, `buildSpineRidgeMesh`), `render/suit_mesh.cpp` (DEEP ridge mail), `render/spine_foot.hpp`, `render/thruster_root.hpp`.
- Probe lesson: `pack_ridge_test`, `mount_mesh_test`, `suit_mesh_test` and four more render targets are tagged `manual`, so `//...` skips them. A brief names them explicitly or runs `//:smoke`.
- Art-critic notes from the shoulder step, to look at here: the top and back cameras cannot see the shoulder bases (the arm tubes hide them), so use close above-behind shots; from the heavy's rear-right quarter the shoulder pod still reads as touching the pad in projection; a small grey blob sits at the heavy trunk's cyan-trim end.

## L2 `backside-leftovers-shading`: tube slivers and the heavy's blobs (art-ultra)

Closes ISSUE 26-11-24-19, 26-11-16-18, 26-11-17-02 (b), 26-11-29-02. Item (a) of 26-11-17-02 is L3's.

- Slivers: a stripe covers two of a tube skin's 24 sides; the near stripe side seen edge-on within the last 15 to 30 degrees of the outline projects under a pixel and rasterizes as a broken bright line (55 to 100 % cyan, pale grey under an effect colour override, flickering in motion). `tubeStripeEdgeWeight` fades by one view direction per tube piece, not per fragment, and ends at facing 0.17 where a side can still be a pixel wide. Done when no stripe shows along a tube's outline from any camera: fade per fragment, or leave the edge-on sides out of the skin. Shots `generated/sv/backside-foot-art/{o_medium_rest_back,o_heavy_rest_back,e1_medium_quarter,s_medium_-800_-1400}`.
- Blobs: the heavy's chest dome as a soft white blob in front_left frames, a bright blob on the gun at the hand-over (`tools/scene_viewer/scenes/tubes_b_hand_back.sh`, `generated/sv/tube-handover-low/after/heavy/`), and large white specular patches on chest, shoulder and knees (`generated/sv/sidearm-reload-pose/heavy/pistol/p-70/frontleft/430.png`). Light and medium do not show them. Probably one cause (`entity_lighting.hpp` `tone_specular`, the heavy mesh material); the planner decides by probe whether it is one step. Done when the heavy's highlights are no larger or brighter than the light's and medium's under the same light.
- Where: `render/shaders/entity.frag` (`k_tube_stripe` branch), `render/tube_skin.hpp`, `render/entity_renderer.cpp` (`addSkinnedTube`), `render/entity_lighting.hpp`.
- Blast radius: `entity.frag` and `suit_mesh.cpp` are shared by every suit. The sliver fix and the blob fix are separate steps.

## L3 `backside-leftovers-paths`: tube switch paths against guns and arms (normal)

Needs the developer's direction before it is planned (see Open questions).

- ISSUE 26-11-28-01: the light's and medium's utility-arm gun hangs straight back, then straight down (`arm_hang` 90/180), and the switching tube gun meets it (`measureTubeArmGun`, measured not promised):
  - medium, medium slot: -79.0 mm for every arm gun; impaler S and EX S -88.4;
  - light small slot: impaler S and EX S -10.0; medium small slot: impaler S and EX S -5.0; every other arm gun clears.
  The heavy was cleared by holding both segments straight back (90/90); bent hangs that keep the arm inside its soft reach cost the heavy's medium-slot paths 16 to 46 mm, so the same move needs measuring per suit. Done when each is cleared, or accepted with its depth recorded and asserted in `measureTubeArmGun`'s Doxygen. The heavy's impaler S/EX S -15.0 is already recorded there.
- ISSUE 26-11-17-12 (gun against gun on switch paths), items still open: (a) two guns stowing at once interpenetrate for about 20 ms in front of the chest, (b) an outgoing gun through the incoming one on a plain switch, (c) a stowing gun through a stowed gun and its tubes at the waist, (d) a stowing gun through the large gun being drawn. Scenes are in the issue file. The pivot rework changed the paths these were recorded against, so the first step is a measurement of whether each still happens. It changes path geometry, hence the developer's direction.
- ISSUE 26-11-17-02 (a): chaingun barrels through the right forearm and elbow on the stow and draw legs (medium and heavy, front_left, about 860 to 880). Re-check after the pivot; it may be gone.
- ISSUE 26-11-26-02: the stowed disc launcher S's sight block against the stowed disc launcher M (medium; `stowFitDepthMm` is 0 on every suit but measures the stow solids, not the drawn sight block). Measure it; clear or accept it with the depth recorded. Shot `generated/sv/handover-stow-turn/medium-disc/back-close/300.png`.
- Where: `animation/tube_layout.hpp`, `animation/tube_switch.hpp`, `animation/thruster_layout_check.hpp`, `unbound/modelling/suit/tube_arms.hpp` (`k_tube_rows`), `unbound/modelling/suit/suit_geometry.hpp`; `bazel run //tools/arm_layout:search -- --tubes --report`.
- Derived data: any change to `k_tube_rows` or `arm_hang` invalidates the recorded figures in `measureTubePaths`', `measureTubeRightArm`'s and `measureTubeArmGun`'s Doxygen, and ISSUE 26-10-19-02's list.

## Housekeeping (orchestrator, with this plan)

- Delete the closed issue files and code links as each sub-plan lands; delete ISSUE 26-11-24-07 and 26-11-16-01 now.
- `docs/backlog/ZZZ-housekeeping.md` line 4 ("finish backside leftovers") points here.
- Rename leftovers in thruster code are done (slide rows); nothing remains from that list.

## Open questions

- L3: does the developer want the utility arm to change its hang on the light and medium (as on the heavy), or accept the -5 to -88 mm figures as recorded deviations?
- L3: for ISSUE 26-11-17-12, do gun-against-gun clips on overlapping switches get new path geometry, or is a rule that a second switch waits for the first's stow acceptable?
- L1/L2: P-REN and P-ARM step numbers (P-ARM-65 exists).
- L2: whether the heavy's three blobs are one cause (planner's probe).
