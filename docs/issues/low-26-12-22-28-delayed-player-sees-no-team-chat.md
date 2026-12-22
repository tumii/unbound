# A delayed player on a team sees no team chat, its own lines included

Area: network, hud
Where: `src/unbound/session/delayed_spool.cpp` (`DelayedSpool::publish`)

A player on a team whose 60 s without a body are used up sees the delayed match, and of its chat only lines to all: the stream holds both teams' lines without their team, so all team lines are left out, and the host does not send the live ones. Its own team line reaches its team-mates live, but it gets no sign of that and sees no answer until it spawns.
Done when it sees its own team's lines, or the chat says why not, with a client test.
