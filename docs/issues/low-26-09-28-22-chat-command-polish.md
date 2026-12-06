# Chat command wording, silent failures and test gaps

Area: server/modes
Where: src/unbound/server/chat_commands.cpp, k_max_bots, config `bots` range; src/unbound/server/chat_commands.cpp, addBot/assignTeam; session-thread executor, client same-map Welcome rule

Chat command wording, silent failures and test gaps. Done when every item below is fixed, or recorded as a decision where it says developer call.

- [ ] (b) Execution-time chat command failures are silent; /bot spawn spams the feed: A `/kick` or `/team` target that left between parse and execution gets no follow-up line although the sender was told "kicking X". `/bot spawn 1 16` puts 16 "joined team" lines on the feed (`addBot` -> `assignTeam`); collapse them.
