# Flag pushes: shock drop and grapple drag

Area: physics
Where: applyFlagHits; grapple drag on planted flag

Two flag-physics inexactness items; done when each is exact or documented and tested.
- [ ] (a) In-place flag drop is moved ~64 mm by the direct-hit per-hit push: The direct-hit `DamageEvent` that forced the in-place flag drop also passes `applyFlagHits`' per-hit push (`event.velocity * m/(m+flag_mass)`), so the flag moves ~64 mm over 50 ticks (inside the 500 mm bound). Exempting that one event would make the drop exact.
- [ ] (b) Grapple drag moves a planted flag every other tick: Grapple drag moves a planted flag only every other tick (a trade-off from un-landing the grapple). Make the effect continuous or document and test the cadence.
