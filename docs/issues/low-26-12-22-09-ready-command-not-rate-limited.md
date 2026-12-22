# The /ready chat command has no rate limit

Area: server
Where: `src/unbound/server/game_host.cpp` (`toggleReady`, the `k_chat` handler, `chatLineRated`), `host_commands.cpp`

Command lines skip the chat cooldown, and `/ready` goes through `queueCommand`, which has no limit. In warmup every accepted toggle sends a chat line to every joiner with an id and to the record. About 100 fit into one datagram, so one joiner can flood everyone's chat and reliable stream; the ready key's poll action is limited (`last_poll_action_ns`), the chat path is not. The delayed stream protects itself (`DelayRing::observe`), live joiners are not protected.
Done when `/ready` from chat takes the poll action's limit, with a test that floods it.
