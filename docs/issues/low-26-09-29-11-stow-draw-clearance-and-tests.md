# Stow/draw clearance, look nits and test gaps

Area: arms/animation
Where: weapon stow/draw poses (large draw, impaler M, stow table); k_outgoing_hand_pass; stow/equip tests; hangingMeetsStow

Stow and draw pose items; done when each is cleared, accepted with a pinned bound, or tested.
- [ ] (a) Weapon draw and stow clearance overlaps with body and stowed guns: (1) The large draw's gap to the heavy's head is 0-1 cm at 440 ms (touch, no pass-through); the large gun passes through the left shoulder joint at steep down aims (6-68 mm after the bow). (2) An incoming impaler M's open limbs overlap a stowed flat S launcher by 10-20 mm at -45 degrees (medium). (3) Small/medium stow overlap on oversize combinations is accepted at 118 mm (medium) and 66 mm (heavy); revisit only if the stow layout changes. Done when (1) and (2) are cleared or consciously accepted with a pinned bound.
- [ ] (b) Stow look nits and k_outgoing_hand_pass doc: Stows read as flat plates (the light's small stow is wider than its pack); the combined jet flames read as one sheet; the `k_outgoing_hand_pass` doc says 0.08 where the pass is at 1/12. Fix the doc; the look items are taste.
- [ ] (c) Stow/equip tests do not pin outgoing lerp, left-hand reach, rail grip precision: The per-hand outgoing lerp formulas and the left-hand reach to medium guns (probe: >= 18 mm margin) are neither promised nor tested exactly; the large arm's rail grip is promised only to 1e-6 mm (intended 1e-9). Add exact tests and tighten the promise.
- [ ] (d) hangingMeetsStow rail exception keys on the ' (rail)' name suffix: The rail exception in `hangingMeetsStow` keys on the " (rail)" name suffix. Use a typed flag. Also `carrierArmPoses` Doxygen quotes table values ("`g` 300 mm, `s` 70 mm") that will go stale.
