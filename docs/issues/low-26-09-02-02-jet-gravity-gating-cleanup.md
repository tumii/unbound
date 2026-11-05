# Jet gravity gating: record it once, document it, test it

Area: movement
Where: src/unbound/physics/flag_step_test.cc `ACtfCaptureRunCompletesWithTheCarrierNeverFasterThanItsTwin`; src/unbound/physics/agent_drive.cpp `flagCarryLoad` and the `gravity_carried` share computed in `step()` (src/unbound/physics/physics_world.cpp)

The flag carrier's gravity share is decided once at the jet dispatch (`jet_hovers`) and pinned by `FlagCarrierGravityGatingTest`, but the ctf smoke test crosses the map by running, so it mostly exercises the drag term, not the carrier load.
Done when the ctf smoke carries the flag through a gravity-sensitive path (a jet climb or a fall).
