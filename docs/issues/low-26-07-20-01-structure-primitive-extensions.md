# Structure primitives: 3-axis orientation and prefabs

Area: maps/world
Where: structure primitives; map manifest format

Extend the manifest structure model; done when the acceptance tests for each item pass.

- [ ] (a) Pipes of different pitch: box and wedge take pitch and roll (`pitch_deg`, `roll_deg`); level corners and bowls (`k_bend`) and a sloped pipe (`slope`) exist. Still missing: a corner between pipes of different pitch, and a sloped pipe joining anything (the bake joins level ends only).
- [ ] (b) Named groups of primitives in a local frame, instanced with position/yaw (and optionally a local mirror). The flat structure list suffices to ship; design prefab semantics with real authored maps in hand. Acceptance: instancing round-trip tests; a house expressed as a prefab matches its hand-placed primitive list.
