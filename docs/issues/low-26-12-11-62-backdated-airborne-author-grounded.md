# A back-dated author that started the tick airborne keeps a `grounded` that can disagree with its back-dated pose

Area: physics
Where: `src/unbound/physics/world_step.cpp` `backDateAgent` (the `grounded` re-judge), `src/unbound/physics/world_state.hpp` (stepWorld's back-dating paragraph)

`backDateAgent` re-judges `grounded` only for an author grounded at the start of the produced tick P. An author that starts P airborne and lands during P, so that step() stores `true`, keeps `true` when a counted late lift sweeps it back up. Such a lift is a downward shot's recoil or an upward dash fired just before landing. In the reverse case, an airborne author swept down onto the floor keeps `false`. The next tick's `stepWorld` reads the flag as `backDate`'s `started_supported`, so a further late impulse of that author gets ground friction and the lag's gravity term while it is in the air, or loses them while it stands. Presentation and the replay's midair highlights read the stale flag too.

Related gaps on the same rule:
- `lifted_off` clears the flag from the model, not from the swept feet. An upward sweep blocked by a ceiling right above the author leaves its feet on the support with `grounded = false`.
- A skiing author keeps a stored `true` even when that came from walk support rather than the ski field's bearing. The header's wording ("the ski field bore") claims more than the code checks.
- No test covers the `walk_grounded` re-judge after a horizontal sweep (a late level dash or recoil off a ledge), or the skiing exception.

Done when every swept author's `grounded` follows its back-dated feet, with a world test for an author that lands during P and is swept up by a late lift, for a late sweep off a ledge, and for a skiing author. Alternatively, when the planner narrows the contract to authors that started grounded and the header says so.
