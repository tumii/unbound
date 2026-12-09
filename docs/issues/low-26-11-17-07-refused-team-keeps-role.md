# Decide: a refused team switch still sets the requested role

Severity: low
Area: server

`GameHost` applies a `k_join_team` request's role after its team part even when `GameServer::assignTeam` refuses the switch (team full, suit cap, ladder rule) (`src/unbound/server/game_host.cpp`, the joiner-with-id branch of the team request).
The player stays on its old team and the role it picked for the requested team is recorded there.
The role-pick funnel always sends team and role together, so a refused switch silently changes the role on the player's current team.

Decide: keep (the role is the player's wish, whichever team they end on) or apply the role only when the team part succeeded or the team was already the requested one.

Decided: apply the requested role only when the team part succeeded or the team already matched.
