# Remove repeated pose/beam work per frame

Area: render-3d
Where: 3D beam caches; ended-round list; humanArmPoses; addCarrierArms; carrierArmPoses; armPose; app/ballistic_tilt.cpp, preview_overlays.cpp, clearanceAlong; carrierArmPoses, carrierGripperPoses

Per-frame recomputation (beam caches, humanArmPoses, carrierArmPoses, clearanceAlong). Done when each is measured and either computed once or declined with numbers.

- [ ] (a) [3D beam caches; ended-round list] 3D beam caches are re-created and pruned every snapshot while the ledger still lists the beam round (churn, invisible). The ended list is copied three times per frame and walked per snapshot in each renderer; unmeasured under sustained chaingun fire. Measure and avoid the copies.
- [ ] (b) [humanArmPoses; addCarrierArms; carrierArmPoses; armPose] Nested poses rebuild the torso skeleton per call; `humanArmPoses` is solved three times per drawn suit per frame (body, hands, laser box); `addCarrierArms` runs `carrierArmPoses` twice per agent per frame; `addArm`/`drawArm` re-run `armPose` and the held-item poses. All unmeasured. Measure, then compute once per agent per frame.
- [ ] (c) [app/ballistic_tilt.cpp, preview_overlays.cpp, clearanceAlong] The 1 km laser doubles the `clearanceAlong` samples per cast (about 4000). The cast runs every frame in `app/ballistic_tilt.cpp` and once per agent in `preview_overlays.cpp`. Measure the frame time with many agents and cut the sample count (coarser step, or cache per tick) if it shows.
- [ ] (d) [carrierArmPoses, carrierGripperPoses] In mesh mode `carrierArmPoses`/`carrierGripperPoses` run twice per frame for the large arm. Solve once and share. Also an inline comment in `arm_mesh_test.cc:273`.
