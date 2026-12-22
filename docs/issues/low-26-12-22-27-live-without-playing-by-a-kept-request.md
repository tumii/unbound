# A spawn request on record keeps a player live without ever playing

Area: network
Where: `src/unbound/server/game_host.cpp` (`owedBody`)

With a spectator delay a player on a team is delayed after 60 s without a body, but time in which the server could give it none does not count once it has asked for one. By reading, three ways use that: in shootout, a player that changes its team each time its turn comes near is dropped from the line and never owed a body; with a configured suit cap in shootout, a request for a suit that is full when the turn comes ends as "eliminated"; in tdm a newcomer that joins a team without lives and asks once watches live until the match ends.
Done when each of the three is delayed after the limit, with host tests, or the developer accepts them.
