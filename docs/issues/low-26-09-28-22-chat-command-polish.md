# Chat command wording, silent failures and test gaps

Area: server/modes
Where: src/unbound/server/chat_commands.cpp, k_max_bots, config `bots` range; src/unbound/server/chat_commands.cpp, addBot/assignTeam; session-thread executor, client same-map Welcome rule

Chat command wording, silent failures and test gaps. Done when every item below is fixed, or recorded as a decision where it says developer call.

- [ ] (a) Bot cap refusal wording counts latched spawns; k_max_bots has two sources: The cap refusal counts latched, unexecuted spawns as "present" ("bot limit is 32 (32 present)" with 30 in the world); fix the wording. `k_max_bots` (server) and the config `bots` range literal 32 are two sources; config may not depend on server, so a world-level home would unify them. `teamPlayable` has a private copy in `chat_commands.cpp` for the same reason.
- [ ] (b) Execution-time chat command failures are silent; /bot spawn spams the feed: A `/kick` or `/team` target that left between parse and execution gets no follow-up line although the sender was told "kicking X". `/bot spawn 1 16` puts 16 "joined team" lines on the feed (`addBot` -> `assignTeam`); collapse them.
- [ ] (c) Server commands: executor, roster persistence and same-map Welcome rule untested: The session-thread executor (roster persistence, `/team <bot>` replacement, kick removing a roster entry) and the client's same-map Welcome rule have no test. Add tests (or a smoke).
