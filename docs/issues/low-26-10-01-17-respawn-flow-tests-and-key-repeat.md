# Respawn flow: tautological smoke half, untested main.cpp wiring, held-key rep...

Area: build/hygiene
Where: main.cpp kill-cam and K wiring

The smoke case's second half re-tests the server's held spawn and asserts `afterDeathView(true)` (a tautology); main.cpp's kill-cam and K wiring is still untested; held-key repeats of K and N outside a kill-cam still reach their handlers (pre-existing); new inline comments in main.cpp (`/*over_hud_action=*/` etc.).
