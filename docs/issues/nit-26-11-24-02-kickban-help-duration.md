# Kickban help line's "10 min" not tied to k_kickban_duration_s

Area: server
Where: `src/unbound/server/chat_commands.hpp` `k_chat_command_help` ("/kickban <player>  kick, banned 10 min")

The `static_assert(k_kickban_duration_s == 600)` sits next to the reply text in `chat_commands.cpp`, not next to the help literal in the header; no test checks the help text against the constant. A duration change would leave the help line stale without an error.
Done when the help literal is guarded (a `static_assert` beside `k_chat_command_help`, or a test).
