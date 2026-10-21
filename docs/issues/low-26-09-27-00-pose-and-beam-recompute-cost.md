# Remove repeated pose/beam work per frame

Area: render-3d
Where: 3D beam caches; ended-round list; humanArmPoses; addCarrierArms; largeArmPose; tube poses; armPose; largeArmPose, largeGripperPose

Per-frame recomputation (beam caches, humanArmPoses, largeArmPose, tube poses). Done when each is measured and either computed once or declined with numbers.

- [ ] (a) [3D beam caches; ended-round list] 3D beam caches are re-created and pruned every snapshot while the ledger still lists the beam round (churn, invisible). The ended list is copied three times per frame and walked per snapshot in each renderer; unmeasured under sustained chaingun fire. Measure and avoid the copies.
- [ ] (b) [humanArmPoses; addCarrierArms; largeArmPose; armPose; tube poses] Nested poses rebuild the torso skeleton per call; `humanArmPoses` is solved three times per drawn suit per frame (body, hands, laser box); `addCarrierArms` runs `largeArmPose` twice per agent per frame; mid-switch, `tubeSwitchPoses` runs again in `weaponBoxPoses`, `humanArmPoses` (plus two `tubeSwitchPosesAt`), `tubeCurves` and `tubeLiftWeight`, each `tubeKeyPose` rebuilding `torsoSkeletonPose` and `legPose` allocating and sampling up to 96 spline points; `addArm`/`drawArm` re-run `armPose` and the held-item poses. All unmeasured. Measure, then compute once per agent per frame.
- [ ] (d) [largeArmPose, largeGripperPose] In mesh mode `largeArmPose`/`largeGripperPose` run twice per frame for the large arm. Solve once and share. Also an inline comment in `arm_mesh_test.cc:273`.
