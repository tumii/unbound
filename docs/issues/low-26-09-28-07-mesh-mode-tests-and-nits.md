# Close mesh-mode test gaps and code nits

Area: render-3d
Where: buildFrameScene; modelling bodyLandmarks/derived*/makeSuitGeometry; body.hpp; addSuitBody, addFirstPersonArms, suitMeshDraws, plate offsets; mesh mode skeleton posing, addDebris, anatomy_mesh.cpp; ...

Anatomy/arm mesh drawing tests and code nits. Done when each item below is fixed.

- [ ] (a) [buildFrameScene; modelling bodyLandmarks/derived*/makeSuitGeometry; body.hpp] `scene.suit_model` is set after `buildFrameScene` instead of through `FrameSceneInput`; unrequested public helpers in modelling (`bodyLandmarks`, `derived*`, `makeSuitGeometry`) are kept as good factoring; `body.hpp` mixes data and `buildBody`.
- [ ] (b) [addSuitBody, addFirstPersonArms, suitMeshDraws, plate offsets] The first-person hand was never judged in pictures (hidden behind the gun); the plate offsets are along-ray distances, so only 'plates stand outside the shell' is pinned; debris and `addSuitBody`/`addFirstPersonArms` drawing exactly through `suitMeshDraws` have no test; the neck's 7/10 share is pinned as a literal.
- [ ] (c) [mesh mode skeleton posing, addDebris, anatomy_mesh.cpp] Mesh mode poses the skeleton twice per suit draw and `addDebris` allocates a vector per piece per frame; mp-units arithmetic in `anatomy_mesh.cpp`; a namespace-scope `//` comment on the plate static_asserts.
- [ ] (d) [arm_mesh_draws_test.cc, flagPullInGrip, armReachJoints] The carried-flag pose (`flagPullInGrip` -> `armReachJoints`) and the reach blend toward a standing flag are not in the no-fallback set (flags are always empty); the rail-claw count 5 and the weapon-arm segment count are literals in `arm_mesh_draws_test.cc`; the tau samples assume `armSlotReadyProgress` is linear in time.
