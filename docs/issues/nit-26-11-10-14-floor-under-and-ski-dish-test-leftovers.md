# Ski dish rim-point no-floor branch untested

Area: render
Where: `src/unbound/render/ski_dish_test.cc`, `src/unbound/render/ski_dish.hpp` (`skiDiscGroundFit`)

- (c) `skiDiscGroundFit`'s \detail says a rim point without floor clears, but no test reaches that branch: it needs a floor under the lens top within tolerance and no floor under a rim point (an unclosed ceiling or a bottomless column beside the lens), which no map fixture builds. The layerless-map branches (world-up `up`, `skiDiscOverGround` returning the pose, no lift, the gate falling back) are tested.

Done when a fixture with a floor under the top and none under a rim point exercises the branch.
