# Grapple rope test and contract gaps

Area: physics/grapple, render, tools/scene_viewer
Where: src/unbound/physics/grapple_step.hpp `updateRopePivots`, `cutRopesByDamage`; src/unbound/render/entity_effects.hpp `addGrappleLine`; tools/scene_viewer/scene_runner.hpp `buildSceneSetup`

Done when each item is tested or written into the header.
- [ ] (a) A rope over a pipe bend gives a `k_point` pivot (only the pipe arc is tested).
- [ ] (b) A rope over a frustum's top or bottom rim gives a `k_point` pivot.
- [ ] (c) The owner leg shortens by about 2 pi (r + rope radius) per lap round a pole (only the wrapped angle is asserted).
- [ ] (d) `cutRopesByDamage` has no rule for a round that starts near the rope's owner end. An owner's round fired away from the rope stays clear today only because the weapon muzzle sits about 370 mm from the launcher muzzle (pinned by `TheOwnersRoundFiredAwayFromAnUpAndBackRopeDoesNotCutIt`); a weapon held closer would cut its owner's rope on firing. Decide whether that is wanted and say so in the header.
- [ ] (e) The hook head and the cord pieces drawn by `addGrappleLine` have no seam a test can observe (a pure helper returning the head's centre and radius would give one).
- [ ] (f) `buildSceneSetup` with `--pole` has no `scene_runner_test` case, and the `--box` case checks only that a structure is added, not the box itself.
