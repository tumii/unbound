# Host all-scope chat skips joiners that have only sent Hello

Area: server, chat.
`GameHost::postLocalChat(k_all)` reaches no joiner without an agent id, while the class Doxygen (`game_host.hpp`, the chat bullet and `postLocalChat`'s brief) says "every admitted joiner".
Either the behaviour or the sentence is wrong; nothing decided which. Found by a tester's live-events test, which had to give both joiners bodies before a host chat line reached them.

Done when: the docs and `chatVisibleTo` agree on whether a Hello-only joiner receives host chat, and a test pins it.
