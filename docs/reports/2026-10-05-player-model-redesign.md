# Run log 2026-10-05: player-model redesign

Next: D7, O4

Source: `docs/backlog/remodelling-prompt.md` (five steps). The developer refines each step with the planner, one step at a time, and the planner is reset between steps. The orchestrator holds the big picture, hands each step to the planner, and runs the resulting plans one subagent at a time.
Steps handed to the planner:
- Step 1 → PLAN-mannequin-skeleton, PLAN-joint-limits
- Step 2 → PLAN-thruster-orbs, PLAN-thruster-layout
- Step 3 → PLAN-utility-arm-layout, PLAN-arm-weapon-ready
- Step 4 → handed over 2026-10-05 (to planner-recovered, with the step 1 round-3 decisions and the art critic taste points)

Developer rule (2026-10-05): 3D scenes without HUD are shot and judged at 720p only; 1080p is for HUD only (STATUS "Scene viewer").

## Decisions (D)

- D1 (PLAN-mannequin-skeleton): the mesh cost is must-fix in round 1, beyond the plan's literal `k_mannequin_cell_mm = 4.0`. The 4 mm cell gave 0.77M / 1.32M / 2.15M triangles per suit and about 1 s to build the heavy. Round 1 replaces it with reviewer_high's curvature-based per-part cell (`mannequinCellMm`), a documented budget of about 60k triangles per suit, and the stand-in vertex cap restored.
- D2 (PLAN-mannequin-skeleton, reviewer G1): the heavy's first-person windup frame (hand at 0.567 against the frame's 0.5625) is accepted as a family (b) demotion, not stop condition 2. It is 0.4 % over the edge, and step 3 re-derives the arm.
- D3 (PLAN-mannequin-skeleton): the art critic runs after round 1, so it judges the meshes at the resolution that lands.
- D4 (PLAN-mannequin-skeleton, art critic): in mesh mode the eye orbs float in front of the core helmet. Accepted under the plan's D4 (mesh-mode artifacts) and handed to step 4. Round 2 fixes the joint-ball blocker, the eye-orb hue and the scripts' `--suit-model body`.
- D5 (PLAN-mannequin-skeleton): the orchestrator session crashed (machine hang) after round 2's coder and tester commits (50421e5, 3b0cadb). The new session started a fresh reviewer and art critic on round 2 and reshot all six scenes into `/tmp/unbound_sv/mannequin-skeleton/r2/`. The earlier findings text, the tester's lists and the coder's Demoted/tuning-knob notes were lost; they are rebuilt from the commit bodies and the HEAD test logs at write-back (reviewer F2).
- D6 (PLAN-mannequin-skeleton): the round 2 re-review ran on the plain `reviewer` although the plan is a High pair; round 3 was re-reviewed by `reviewer_high` over the whole branch. Clearance consumers keep the full-inflation envelope (`envelopePart`), so the developer's per-part inflation changes only the picture and not the sim. The reviewer_high guideline finding (stale reach figures in `weapon_pose.hpp`'s Doxygen) and the art critic's should-fix items (side-view joint patches, jagged band edges) were filed rather than sent to a fourth round.

## Open points (O)

- O1 (PLAN-mannequin-skeleton, reviewer G2): the kernel change is larger than the plan's "no other kernel change". Thrown items spawn from `derivedThrowOffset(derivedArmRoot)`, which reads the backpack landmarks and so moved 10 / 15 / 5 mm back and 18 / 15 / 25 mm down (light / medium / heavy). Implied by D2 of the plan; recorded here and in STATUS at write-back.
- O2 (PLAN-mannequin-skeleton, art critic, taste): the helmet does not read as a helmet. From the side it is a near-sphere and the jaw disappears; from the front the jaw box reads as a snout. The heavy's neck is as wide as its head, the heavy's hands read as boxing gloves, the pelvis underside reads as trunks, and the medium's V-taper is faint. Pictures `/tmp/unbound_sv/mannequin-skeleton/r1/mannequin_b_heads/`. Developer's call: an art round now, or with step 4.
- O3 (PLAN-mannequin-skeleton): two rounds are spent and two must-fix items remain. Reviewer F1: light `thigh_radius.start` is 66 mm against a 15 % floor of 66.3. Art critic A3: the eye-orb cores still clip to white, because the shader adds the glow on top of the lit colour, so `k_faint` changed only the halo. Taste: the heavy arm reads as beads after the joint retune, and the heavy hip ball dominates the side view. Third round or accept: developer's call. Answered 2026-10-05: third round (coder_high). Head and feet keep the full inflation and every other part gets half. Joints may be smaller than the limbs, so only a hint of the colour shows. The deflation is for looks only. Done and merged.

## Plans

### PLAN-mannequin-skeleton

- Tuning-knob move (plan §Tuning knobs, coder): heavy `abdomen.rounding` 55 → 50 mm; the rounding must stay below the 55 mm half height.
- Result: athletic 176/192/208 cm skeletons drawn as a 30-part rounded mannequin in two layers. The core carries the no-clip promise and mesh mode; the drawn layer inflates the helmet and feet fully and everything else by half. Joints show as a player-colour band and the eye orbs take the player colour. Three fix rounds (the third approved by the developer); reviewer_high and art critic mergeable, with no blockers.
- MERGED `6b21e70`, main green: `bazel test //...` 333/333, `//:smoke` 1/1, unused deps clean (601 targets).
- Write-back:
  - STATUS: touched (§What works today, the suit-body bullets: new "Mannequin skeleton" entry; the stale `bodyPartTone` tone sentence removed).
  - ISSUES: touched ("Mannequin-skeleton leftovers": art should-fix, orb taste, stale `weapon_pose.hpp` figures, Demoted table and tuning moves rebuilt from the coder's round 3 report, nits, three pre-existing items). It closes no entry.
  - PLAYTEST: touched (§HG, steps 1131-1134).
  - KEYS: unchanged (no bindings).
  - MAP: touched (modelling `:body_solid` and `body.hpp` additions, animation `:body_overlap`, render `:mannequin_mesh`; no header moved or deleted).
  - Plan file: deleted (design in `git show 6b21e70^2:docs/plans/PLAN-mannequin-skeleton.md`).
  - Worktree and branch: removed.
  - Journals: `.handover/PLAN-mannequin-skeleton.md` folded into ISSUES (f)-(g) and STATUS, deleted with the worktree.
