# Decide: opening the spectators group moves its line away from the cursor

Area: ui
Where: `src/unbound/render/hud_common.cpp` `drawScoreboard`

At 16v16 on 1280x720 the open group takes six rows from the teams (each shows 9 of 16 players instead of 12), so its line moves up by about 100 px, and long names make the board about 200 px wider, so the line also moves left. A second click at the same spot meets a name and closes nothing. The group stays open in play, where it cannot be closed.
Options: accept; keep the line where it is and open the names above it; show the open names only while the cursor is free.
Done when the developer has chosen.
