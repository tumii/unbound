# Slice-wars reset re-seeding flags is untested

Area: server/modes
Where: `src/unbound/server/game_server.hpp` `setModeRules` Doxygen (ResetFlags effect)

The header says a ResetFlags fires when the match goes live and at a slice-wars reset, and re-seeds every flag through `seededFlags` under the current rules. Going live is tested; the slice-wars reset is not, since no server test fixture has a map that passes `sliceWarsLayoutError` and moves a front at round end.
Done when a test drives a slice-wars round end and checks the re-seed, or the sentence is narrowed.
