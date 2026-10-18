# Side-arm draw hand jump and ready-arm lengths

Area: arms/animation
Where: src/unbound/animation/human_arm_pose.hpp (side-arm draw from a steadied gun), src/unbound/animation/arm_ready_pose.hpp (heavy ready segments)

- [ ] (f) Pistol draw from a steadied gun: the right hand leaves the outgoing grip for the ready wrist in one frame at t=0 (about 286 mm) before the pistol blends in; a free hand should blend from where it was.
- [ ] (e) The heavy's ready-pose arm segments differ from `body_proportions` (384.68 vs 385, 306.47 vs 305 mm), a mm-sized jump between ready and a solved hold.

Done when each item is fixed or accepted with a pinned bound.
