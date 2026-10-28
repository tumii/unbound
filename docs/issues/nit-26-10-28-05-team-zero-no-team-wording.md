# Comments outside the colour code still call team 0 "no team"

Area: server, physics, net, render, ui
Where: `k_merc_team` (`unbound/game/game_mode.hpp`); comments in `server/game_server.hpp` (around 392, 413, 562), `physics/physics_world.hpp` (619, 627), `render/view_state.hpp` (357, 398), `render/session_types.hpp` (40), `net/messages.hpp` (145, 179, 211, 272), `sync/serialization.cpp` (141, 231), `shell/session_datums.hpp` (103), `ui/join_flow.hpp` (42), `unbound/state/projectile.hpp` (56)

Team 0 is MERC, the free-for-all faction, and has its own colours and name. These comments still describe team 0 as "no team". The wording is still true about membership (the FFA bucket, world-owned objects), so nothing is wrong at runtime. Done when the comments say MERC / `k_merc_team` where they mean team 0, or the developer decides to keep "no team" for membership. Leave "teamless" where it means `team_count == 0`; a chat text "no team <n>" meaning "no such team" is correct as it is.
