# Chat commands are held by the chat flood cooldown

Area: server, shell, chat
Where: `src/unbound/server/game_host.cpp` (`k_chat` case: `tryChatLine` judges every joiner line before `routeChatOrCommand`); `src/unbound/shell/shell.cpp` (the `chat_send` branch: the local `tryChatLine` keeps the draft); the cooldown display in `src/unbound/app/main.cpp`

Developer, verbatim: "A command is no chat message, the flood protection is only for chat messages other players see"

Today a line `isChatCommand` accepts goes through the same escalating cooldown as chat, on the client and again on the server. A joiner's `/y` or `/n` within 1 s of their previous line is refused ("chat blocked"), a second `/force …` right after a first is held, and every command lengthens the silence before the next real chat line. Several tests send each command from a fresh host to dodge it.

Done when a command line neither waits for nor advances the cooldown on either side (the client sends it at once, the server routes it without judging it), chat lines keep today's cooldown, and the tests that use a fresh host per command line only for the cooldown send from one host. Whether a command flood needs its own limit is a separate question; none is wanted now.
