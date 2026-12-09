# Render geometry helper gaps

Area: build/hygiene
Where: `src/unbound/render/entity_effects.hpp` (arm-slot weapon parts), `src/unbound/physics/grapple_step.hpp` (the cast's aim derivation)

Done when each item below is fixed.

- [ ] (a) Arm-slot weapon parts are drawn with spin 0.
- [ ] (b) No stepWorld smoke checks 'cast origin == grappleMuzzlePoint', because the cast's aim derivation is undocumented in a public header.
