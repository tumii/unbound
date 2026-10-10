# Jet gravity gating: record it once, document it, test it

Area: movement
Where: physics/state.hpp thrust_z; src/unbound/physics/physics_world.cpp step(): jet_cancels_gravity; src/unbound/physics/physics_world.hpp step(); ctf smoke test

Clean up how `step()` gates gravity/thrust in the jet branch; done when the gating is decided once at the dispatch, documented in the headers, and tested.
- [ ] (a) state.hpp thrust_z comment should say the sim gates it: The key mapper sets `thrust_z` from up/down alone; `step()` reads it only while `jet_held`. The field comment in `physics/state.hpp` ("vertical thrust component while jetting") should say the sim gates it, not the mapper.
- [ ] (b) step() re-derives the jetting branch to gate gravity: `step()` decides whether gravity is in the tick's dv by re-deriving the jetting dispatch's branch choice (`jet_cancels_gravity = jetting && (face_support_active || (!walk_direction_engaged && dir_z == 0.0))`) about 200 lines below the dispatch. A fifth jetting branch must update both places. Make the dispatch record `gravity_in_accel` where it decides and drop the re-derivation. `FlagCarrierGravityGatingTest` (5 mm/s tolerance against an 8.9 mm/s error) covers it today.
- [ ] (c) Flag-carrier-load: face-attachment gravity undocumented, smoke weak: `step()`'s Doxygen names "a face attachment" as a no-gravity state, but no header says which input produces it without `jet_hold`; only the `jet_hold` case is tested. Also the ctf smoke test crosses the map by running, so it mostly exercises the drag term, not the carrier load. State which input yields the face-attachment state and add a test; make the smoke carry the flag through a gravity-sensitive path.
