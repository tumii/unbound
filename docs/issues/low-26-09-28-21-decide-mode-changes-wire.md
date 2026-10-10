# Decide: MatchStateData::mode_changes wire field beyond plan budget

Area: netcode
Where: MatchStateData::mode_changes (src/unbound/net/messages.hpp)

`MatchStateData::mode_changes` (u32 after `zone_owners`) is the only client signal for `/mode <current mode>` and was a second wire change. Developer to approve. It rides the unreliable `k_match_state` rebroadcast: a lost datagram delays the joiner's funnel reset to the next rebroadcast; a reconnect to a restarted host gives one spurious (harmless) reset.
