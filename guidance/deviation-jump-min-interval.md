# Jumps are rate-limited to one per 800 ms

CSV: `unbound - movement.csv` — remark: "there is no hard delay between landing and jumping again"
Code: two jump triggers are at least `k_jump_min_interval` = 800 ms apart for every suit (a jump's hang time is about 940 ms, so a landing can be followed by a jump almost at once, but jumps cannot be chained faster); where: `src/unbound/physics/suit.hpp` (`k_jump_min_interval`), decayed in `physics_world.cpp`'s `step()` via `PlayerState::body.jump_cooldown_remaining`
Why: a rate limit so that speed gained by repeated jumps builds only gradually
Confirmed by the developer: yes (the code is the truth; may be revisited)
