# Voice: a malformed delivered call reaches voiceChatText against its precondition

Area: network, presentation
Where: `src/unbound/session/voice_feed.cpp` (`voiceChatLine`), `unbound/game/voice_rules.hpp` (`voiceCallText`), `src/unbound/ui/voice_menu.hpp` (`voiceChatText`)

`decodeVoiceLine` range-checks every byte but not the line's argument shape, so a client can decode a `VoiceDelivery` that is not `voiceCallWellFormed` (from a server outside the contract). `voiceChatLine` passes it to `voiceChatText`, whose `\pre` is `voiceCallWellFormed(call)`. What happens is benign but undocumented: a `k_none` line with `time_step >= 1` picks the empty `timed_text` and shows an empty text (or "[VGS] " with a path); a missing direction leaves an empty word.

The well-formed server never sends such a call (`acceptsVoiceCall` refuses it).

Done when either the client drops a delivery that is not `voiceCallWellFormed` before it becomes a chat line and a sound, or `voiceCallText` and `voiceChatText` document their result for a malformed call; with a test either way.
