# Close mesh-mode test gaps and code nits

Area: render-3d
Where: buildFrameScene; body.hpp; addSuitBody, addFirstPersonArms, suitMeshDraws, plate offsets; mesh mode skeleton posing, anatomy_mesh.cpp; arm_mesh_draws_test.cc

Anatomy/arm mesh drawing tests and code nits. Done when each item below is fixed.

- [ ] (a) [buildFrameScene; body.hpp] `scene.suit_model` is set after `buildFrameScene` (through `SceneOverlays` in the shell, directly in `model_shot.cpp`) instead of through `FrameSceneInput`; `body.hpp` mixes data and `buildBody`.
- [ ] (b) [addSuitBody, addFirstPersonArms, suitMeshDraws, plate offsets] The first-person hand was never judged in pictures (hidden behind the gun); the plate offsets are along-ray distances, so only 'plates stand outside the shell' is pinned; debris and `addSuitBody`/`addFirstPersonArms` drawing exactly through `suitMeshDraws` have no test.
- [ ] (c) [mesh mode skeleton posing, anatomy_mesh.cpp] Mesh mode poses the skeleton more than once per suit draw (`posedSkeleton` in `addSuitBody`, again inside `suitMeshDraws`, `humanHandPoses` and `helmetOpticsDraw`); mp-units arithmetic in `anatomy_mesh.cpp`; a namespace-scope `//` comment on the `inflation > plate_thickness` static_asserts in `suit_geometry.hpp` (static_assert cannot carry Doxygen, so either accept `//` there or move the rationale onto a documented constant).
- [ ] (d) [arm_mesh_draws_test.cc] The tau samples assume `armSlotReadyProgress` is linear in time.
