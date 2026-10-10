# Render-2D and HUD comment/parameter nits

Area: render-2d
Where: render/hud.cpp:drawProgressOverlay; remote_projectile_reconstructor_test; drawArm (render/renderer.hpp), drawWeaponBoxes, drawHeldPlaceable, drawArmWeaponBox (renderer.cpp)

One unit of work: render-2D and HUD comment/parameter nits. Done when every item below is fixed or explicitly decided, and tests cover the changed behaviour where practical.

- [ ] (a) **Prenet-visual nits: drawProgressOverlay brief, test fixtures**: `drawProgressOverlay` has a plain comment, no `\brief` (file convention). The remote projectile reconstructor's 500-tick catch-up cap now bites one tick earlier. `TrajectoryParityWithStepProjectile` runs under the default y-clamping `MovementConstraint`, which flattens its y = 500 mm fixture; use an unconstrained one. `remote_projectile_reconstructor_test` depends on `//src/unbound/render:visuals` (test-only, documented in the BUILD file).
- [ ] (b) **2D draw helpers keep an always-empty BodyMotion parameter**: `drawArm` and the file-local `drawWeaponBoxes`, `drawHeldPlaceable`, `drawArmWeaponBox` keep a `BodyMotion` parameter that is always `BodyMotion{}`. Dropping it cuts the 2D backend's last tie to `BodyMotion`.
