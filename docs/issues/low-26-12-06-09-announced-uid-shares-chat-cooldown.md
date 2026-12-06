# A client announcing another player's uid shares, and can stretch, that player's chat cooldown

Area: network, server
Where: `src/unbound/server/game_host.cpp` `GameHost::chatCooldownOf` (cooldowns keyed by the announced uid, `m_chat_cooldowns_by_uid`)

The host keeps a joiner's chat cooldown per non-zero uid so a reconnect does not reset it. The uid is what the client announces and the host does not verify it, so a second client announcing someone else's uid shares that cooldown and can lengthen the victim's silence by sending rated lines, up to the cooldown's maximum. Mutes and bans are keyed the same way. Accepted for now by the developer.
Done when uids are verified (or the cooldown is keyed by something a client cannot claim), or the developer closes this as accepted behaviour.
