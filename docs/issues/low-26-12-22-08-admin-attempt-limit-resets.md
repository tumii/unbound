# The /admin attempt limit starts over with a new uid or a new connection

Area: server
Where: `src/unbound/server/game_host.cpp` (`GameHost::admitAdminAttempt`), the `k_player_info` handler

The limit counts attempts per uid, and the uid is what the client declares in `k_player_info`: no proof, no rate limit. Three attempts, another uid, three more, and so on; without a uid the count lives in the joiner's slot, so a reconnect starts it over. Each uid also adds an entry to `m_admin_attempts_by_uid` that nothing removes, and declaring another player's uid uses up that player's attempts. A joiner needs no spawn to try.
The generated password (`k_generated_admin_password_length` characters) cannot be guessed this way; a short configured `admin_password` can.
Done when a client cannot raise its number of attempts by changing its uid or reconnecting (for example a count per address, or for the server as a whole), the entries are bounded, and a test shows both.
