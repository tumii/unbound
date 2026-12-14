# Remove repeated pose/beam work per frame

Area: render-3d
Where: 3D beam caches; ended-round list; humanArmPoses; tube poses; armPose

Per-frame recomputation (beam caches, humanArmPoses, tube poses). Done when each is measured and either computed once or declined with numbers.

- [ ] (a) [3D beam caches; ended-round list] 3D beam caches are re-created and pruned every snapshot while the ledger still lists the beam round (churn, invisible). The ended list is copied three times per frame and walked per snapshot in each renderer; unmeasured under sustained chaingun fire. Measure and avoid the copies.
- [ ] (b) [weaponBoxPoses; tube poses; thrusterPodPoses; humanArmPoses] Each drawn suit still re-solves the torso and arms inside weaponBoxPoses (idleWeaponPose's melee and side-arm rests, meleeSlotBox, tubeSwitchPoses' key poses), in thrusterPodPoses, largeArmPose and tubeCurves, in the buckler projector while the buckler is up, and in resolveHandFollow; about 25 torso and 7 arm solves per suit and frame before the shared SuitPoseFrame. Measure, then pass the solved torso and arms down.
