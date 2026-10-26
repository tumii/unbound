# A jump pressed on a tick with the jet held never fires

Area: physics/movement
Where: `src/unbound/physics/physics_world.cpp` `step()`: the `jetting` branch comes before `else if (grounded)`, and `jump_rising_edge` is computed only in the grounded branch

A grounded agent that presses jump on a tick where jet is held (and enough energy is banked to jet) gets the thrust branch only; the jump impulse is dropped, not queued. A player pressing jump and jet on the same frame (the usual "jump, then jet" opener) loses the jump. `tools/course_dims` works around it by holding jet from the tick after the jump. No doc or CSV row says which is intended.

Done when the developer has decided whether jump+jet on one tick fires the jump, and `step()` and its Doxygen match that decision (with a test pinning it).
