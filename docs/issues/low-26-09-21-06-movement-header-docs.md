# Ski hover band, spawn-hold error text and downhill test

Area: docs
Where: `step()` / `jump_pressed` in src/unbound/physics; `checkedNonNegativeNanos` (src/unbound/sync/serialization.cpp), downhill test; ski header in src/unbound/physics (hover, `skiSurface`)

Done when the physics headers state each point below.

- [ ] (a) `checkedNonNegativeNanos` throws "negative spawn_hold_remaining_ns" for all three of its fields (name the failing field). The downhill test runs Light only and its comment names the wrong axis; acceptance criteria 2 and 3 are pinned at the unit level only.
- [ ] (b) The header states neither the +-10 mm hover band nor a bound on a falling lock's sink; flat and structure-top hover settle exactly 5 mm below the layer (1 mm grid dead band). Done when the header states them.
