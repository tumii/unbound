# beamFireOrigin's contract omits normally stepped rounds, slice projection and a live despawning round

Area: network
Where: `unbound/kinematics/beam_origin.hpp` (`beamFireOrigin` `\detail` and `\pre`), `src/unbound/physics/projectile.cpp` (`projectOntoSlice` in `stepProjectile`), `src/unbound/overview/overview.cpp` (`appendBeams`, live beams)

Three gaps, each below a minimap pixel today but each a false promise to the next reader (the 3D beam, when it goes stateless):
- The (n + 1) / 2 mm per-axis bound is stated only for a round stepWorld spawned late; a round stepWorld fires and steps normally rounds its position to whole mm every tick too, so its live start drifts the same way (about 3 mm at age 6). `OverviewBeam::start` calls it the fire origin without qualification.
- In a clamped (slice) session `stepProjectile` projects the slug onto the slice after its spawn tick (velocity y set to 0, position snapped about 230 mm), which breaks the `\pre` "velocity constant since the fire": the live beam start sits on the slice line and jumps to the ledger muzzle when the round ends. Neither `beam_origin.hpp`, `state/rules.hpp` nor `round_ledger.hpp` says so.
- A round published for one tick with `should_despawn` set is outside the `\pre`; `appendBeams` lets that live state win over the ledger entry. In practice `prev_position` is still the start-of-tick position, so the result is the origin for terrain hits; agent hits and out-of-map rounds are unverified.
Done when the header states each case (or the origin is computed in slice space and from the fire for despawning rounds), with a test per case.
