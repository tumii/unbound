# Some net decoders have no Doxygen

Area: net
Where: `src/unbound/net/messages.hpp`, the declarations of `decodeChat`, `decodeChatLine`, `decodeMatchEvent` and `decodeJoinRefused`

Their neighbours state what makes them throw (wrong type tag, truncated payload, out-of-range field); these four state nothing. `decodeMatchEvent` throws `std::runtime_error("net message: bad match event kind")` for a kind byte past the last `MatchEventKind`, so a test written from the header can only check the exception type. Found in review, high confidence.

Done when each of the four carries a `\brief` and a `\detail` naming its failure cases, in the shape of `decodeTeamAssigned`.
