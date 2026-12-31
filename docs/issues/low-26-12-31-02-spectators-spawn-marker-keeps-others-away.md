# A spectator's old spawn marker still keeps others away

Area: netcode, spawn
Where: `src/unbound/server/game_host.cpp` (`applyTeamRequest`, `forceSpectate`, `refusePlayerPlace`, `reservationsExcept`, `spawnMarkers`)

By reading, not reproduced. A player's spawn marker is removed only by a map change, a mode change or when the player leaves. A player who becomes a spectator, by its own wish or by `/spec`, keeps it, the listen host's own marker included. The marker still counts as a reservation:

- In a mode without teams every player is on team 0, and a team 0 viewer sees and respects every marker. Nobody can pick a spot within the reservation distance (5 m by default) of the place the spectator last picked, and the host moves requests away from it.
- In a mode with teams a joiner without an agent id whose first spawn was refused (a full suit cap) has a marker too. When it then chooses to spectate, its team pick is cleared, so the marker counts as team 0 and both teams are kept away from it.

A player who waits on a ladder needs its remembered spawn request for the promotion; whether its marker should stay is part of the fix.
Done when a player who becomes a spectator outside a ladder no longer appears in `spawnMarkers()` and no longer blocks or moves another player's spawn, with a host test for a teamless mode and for a joiner without an id.
