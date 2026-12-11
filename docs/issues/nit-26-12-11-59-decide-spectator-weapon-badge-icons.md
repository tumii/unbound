# Decide: Should the spectator HUD's weapon badges become icons?
Area: hud/spectator
Where: the spectator player rows (`src/unbound/render/hud.hpp`, spectator layout `spectator_element_*`)

A spectator reads each player's weapons in the team lists as three-letter badges; some share a badge ("SHO" is both the shock baton and the shotgun).
The rows draw text badges per weapon. P-REP-06 checks they are readable.
Options: (1) keep text badges; (2) give colliding weapons distinct badges; (3) draw weapon icons.
