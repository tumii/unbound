# Pouch session smoke and the dead no-reload branch

Area: docs
Where: the pouch session smoke; `carriedArmPouch` (unbound/game/arm.hpp)

Done when the pouch session behaviour has a deterministic test and the no-reload branch is decided.

- [ ] The session smoke is timing-based (1 s held throw, spin-up constant) and runs in roam.
- [ ] `carriedArmPouch`'s "`r <= 0` gives `{cap, 0}`" branch is dead for every current item. Decide: keep it documented as future-proofing (recommended: it costs nothing and an item without reload would otherwise divide by zero), or remove it.
