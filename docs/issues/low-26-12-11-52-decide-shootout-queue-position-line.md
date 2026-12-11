# Decide: Should a player waiting for their shootout turn see their place in line?
Area: hud, rules
Where: `src/unbound/rules/shootout.hpp` (fighter order); the spectator HUD (`src/unbound/render/hud.hpp`)

In a shootout, a player who is not one of the round's two fighters watches from a camera behind their team's fighter and does not know how many rounds remain before their turn.
The waiting view shows the round and follows the next fighter; no HUD line says "waiting, #n in line". P-MOD-65 covers the waiting view.
Options: (1) leave it out; (2) add a "waiting, #n in line" line to the waiting player's HUD.
