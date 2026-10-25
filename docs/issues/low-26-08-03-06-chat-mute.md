# Chat mute

Area: server/modes
Where: chat send path (server routing in `GameHost`, client UI); `src/unbound/world/chat.hpp`

There is no way to mute a player's chat (and, since voice lines exist, their voice lines). The rate limit and the team backlog are done.

Done when a player can mute another player's chat and voice lines for themselves, client-side, for the session.
