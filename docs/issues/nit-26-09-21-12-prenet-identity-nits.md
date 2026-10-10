# Prenet nits: scores() row timing, isPresent folded id, test assumption

Area: server/modes
Where: GameHost::scores(), isPresent, reliable_events_test

`GameHost::scores()` has no row for an agent baked into the starting world until the first `tick()` (documented and pinned). `isPresent` reads true for a folded-away id (pinned). `reliable_events_test` `DecodeRejectsAnOutOfRangePayloadByte` assumes the payload is a single-event batch's trailing byte (not promised by the header).
