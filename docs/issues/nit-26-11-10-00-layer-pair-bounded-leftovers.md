# Bounded layer pair: comment and test leftovers

Area: world, physics tests
Where: `src/unbound/world/volume_sample.cpp` `pairPresentAt` Doxygen; `src/unbound/physics/layer_pair_bounded_test.cc` cliff-stop smoke

- [ ] (a) The `pairPresentAt` Doxygen breaks mid-sentence ("A point outside the map's extent" / "is not clamped by the callers...").
- [ ] (b) The cliff-stop smoke asserts the axis stops one capsule radius out within a 2 mm literal that no header promises; `k_ground_epsilon_mm` is also 2 mm but documents the vertical grounded tolerance. Either a header states a lateral contact tolerance the test can name, or the test widens to a bound derived from documented values.

Done when both are resolved.
