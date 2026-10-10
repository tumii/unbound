# Laser and ballistic test gaps

Area: netcode
Where: `checkAuthoredActions`, `stepWorld` apply path; `BallisticLaunch::muzzle`, renderer blend shift, reuse tests; buildPreviewOverlays, humanArmPoses, laserShown

Laser and ballistic test gaps. Done when every item below is fixed, or recorded as a decision where it says developer call.

- [ ] (a) Ballistic aim over the network tested only indirectly: Network handling of the ballistic aim (authored actions) is tested only through `checkAuthoredActions` and the `stepWorld` apply path, not end to end between client and host. Done when a client/host test exercises it.
- [ ] (b) Laser tilt tests loose or private: `BallisticLaunch::muzzle` is only loosely testable (500 mm bound); the renderer's blend shift and the drawn tilt are private (picture/playtest only); the reuse tests sit 5 mm from a 20 mm tolerance. Done when the muzzle bound is tightened and the blend shift is testable through a pure function.
- [ ] (c) No test that an un-warmed laser_on shows neither beam nor pointing arm: No test pins that an un-warmed `laser_on` gives no beam from `buildPreviewOverlays` and no pointing arm from `humanArmPoses` (the code goes through `laserShown`). Add both.
