# Undetected enemies are hidden only by the client

Area: network
Where: `src/unbound/visibility/knowledge.hpp` (the client's own update), `src/unbound/server/game_host.cpp` (snapshots)

A client works out for itself which enemies its side knows of and hides the rest: nameplates and minimap marks while playing, bodies, rounds and sounds while a dead player watches. Every snapshot still holds the whole world, so a modified client can show all of it. The update is a pure function that a server can run once per team.
A server-side filter must still send living players the beams and trails of undetected enemies, because those are drawn for them.
Done when the server withholds what a client's side does not know, or the developer accepts the client-side rule.
