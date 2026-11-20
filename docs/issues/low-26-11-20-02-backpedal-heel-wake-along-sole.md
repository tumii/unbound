# Backpedal heel wake runs along the sole

Area: render (thruster flames, translucent wake puffs)
Where: `src/unbound/render/entity_renderer.hpp` (translucent trail puffs); the heel flames' wake as drawn for a moving suit

When a medium or heavy suit jets backward with lift, the pale wake starts at the heel orb and runs just under the sole past the toe; its top edge lines up with the bottom of the sole, so it reads as a heel streak toward the toe (`generated/sv/heel-fire-cone/extra/team{0,1}/{medium,heavy}_side_b_up/600.png`, `generated/sv/heel-fire-cone/team*/*_jet_b_front/600.png`). The heel flames themselves stay within their cone; the look is unchanged by the narrowed heel field.

Done when the wake starts below or behind the heel with visible space between it and the sole.
