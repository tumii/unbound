# The vote test rig still waits out the chat cooldown before every command

Area: network, server, tests
Where: `src/unbound/server/game_host_commands_test.cc` `VoteRig::sayLater`

`sayLater` pumps twice the base chat cooldown before every line, and its comment says a joiner's next line comes only after the cooldown has lapsed. Command lines no longer wait for or advance the cooldown, and all but two of its call sites send commands, so the wait is dead time and the comment contradicts the contract. Some waits may carry vote timing; that was not checked.
Done when commands go out without the cooldown wait (keeping any wait the vote timing needs, named as such), and the comment says the wait is for rated lines only.
