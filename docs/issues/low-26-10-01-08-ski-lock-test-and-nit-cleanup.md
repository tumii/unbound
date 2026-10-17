# Ski remodel test gaps and nits

Area: movement
Where: `skiSurface`, `EgoContext::skiing`, keymap_test, `common/vec3.hpp` `cross`, smoke; SkiLockLineTest.AWallCurvingIntoTheFloor...

Test/nit cleanup of the ski remodel; done when each is covered or fixed.
- [ ] (a) Ski remodel nits: Raw pointer loop in `skiSurface`; `EgoContext::skiing` unread; keymap_test's 50/70 degrees should derive from `k_side_attach_min_cos`; `common/vec3.hpp` `cross` untested; the smoke's entry-drop bound only says "above the floor" and its jump `dvy < -1000` is a literal.
- [ ] (b) SkiLockLineTest curve case tests only the easy side of the outer-edge probe: `SkiLockLineTest.AWallCurvingIntoTheFloor...` tests the easy side of the outer-edge probe. It proves the lock holds over a curve, but the hard side (wall curving away) is covered only by `ski_field_test`. Add a case for the hard side.
