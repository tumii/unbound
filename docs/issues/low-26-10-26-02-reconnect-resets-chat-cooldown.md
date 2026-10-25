# A reconnect resets the chat cooldown

Area: server, chat
Where: `src/unbound/server/game_host.cpp` chat routing (`Joiner::chat_cooldown`, `tryChatLine`)

The cooldown lives on the `Joiner`, so a peer that drops and reconnects starts with a fresh cooldown: about one extra line per reconnect.

Done when the cooldown survives a reconnect of the same player (for example keyed by `player_uid`).
