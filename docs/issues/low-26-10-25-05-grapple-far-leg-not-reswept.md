# An attached rope's far leg is not re-swept when a pivot's contact shifts

Area: physics/grapple
Where: src/unbound/physics/grapple_step.cpp `updateRopePivots` (step 4 runs only when the far end moves; step 6 checks that leg for terrain and deployables only)

When the stored pivots are re-solved, a pivot's far contact can slide (along an edge, or up the helix on a pole). The leg from that contact to a `k_world` anchor then sweeps across space nobody checks against structures, so it can pass through a structure, against the rule that no leg passes through geometry. Done when the far leg is swept against structures whenever its near point moves (or a test shows it cannot cross one), with a test that shifts a pivot so the far leg would cross a second structure.
