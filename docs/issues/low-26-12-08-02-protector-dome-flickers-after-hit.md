# A hit protector dome alternates teal and black frame to frame

Area: render-effects
Where: `src/unbound/render/entity_effects.cpp`, `k_protector_turret` (`deployableColor(owner_team, hitpoint_fraction)`)

In the 12-02 drop replay of 21:24, after an imploder round bursts on hendrik's turret at 631600 (a real-replay render the advent 05 tools no longer build), the dome turns black for about 20 frames and alternates with teal; it reads as flicker, not as damage.
Done when a hit dome shows its damage as a steady change.
