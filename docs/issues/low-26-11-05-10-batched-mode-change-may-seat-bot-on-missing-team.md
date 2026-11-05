# A bot command drained after a /mode in the same batch may seat a bot on a team the new mode lacks

Area: server commands, bots
Where: `src/unbound/session/host_commands.cpp` (`addRosterBots`, used by `SpawnBotsCommand` and the bot branch of `MoveTeamCommand`); `src/unbound/session/local_commands.cpp` (`addLocalBots`, local play's same two paths)

"Add bots" places each entry on its requested team as is, while every rebuild resolves teams through `resolvedRoster` against `mode_rules.team_count`; `session_world.hpp` says every call site resolves before handing `spawnBots` a team id. The chat parser refuses a team the running mode cannot play (`teamPlayableUnder`) before queuing, so this holds as long as the mode does not change between parse and execution. If one drained batch holds a `/mode` (or a passed map vote with a mode) followed by a `/bot spawn` or a bot `/team` parsed under the old mode, the bot may be placed on a team the new mode lacks, until the next rebuild. Unverified: no trace or test shows such a batch; low confidence, from review.

Done when the add-bots path resolves teams against the running `mode_rules.team_count` (or a test shows the batch cannot occur), and a test pins it.
