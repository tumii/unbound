# Document jump level, ski hover band and state.hpp nits

Area: docs
Where: `step()` / `jump_pressed` in src/unbound/physics; `state.hpp` ~178, `checkedNonNegativeNanos`, downhill test; ski header in src/unbound/physics (hover, `skiSurface`)

Done when the physics headers state each point below.

- [ ] (a) `step()` reads `jump_pressed` as a level: a press still asserted when the cooldown clears fires. The keymap's rising edge makes that one tick in play, but no header says so. Done when the header states it.
- [ ] (b) `state.hpp` ~178 splits `k_shared_jump_min_interval_ns` across a line inside backticks. `checkedNonNegativeNanos` throws "negative spawn_hold_remaining_ns" for all three of its fields (name the failing field). The downhill test runs Light only and its comment names the wrong axis; acceptance criteria 2 and 3 are pinned at the unit level only.
- [ ] (c) The header states neither the +-10 mm hover band nor a bound on a falling lock's sink; flat and structure-top hover settle exactly 5 mm below the layer (1 mm grid dead band). Done when the header states them.
