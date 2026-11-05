# The rebuild-recording smoke passes without the fix it guards

Area: session, tests
Where: `src/unbound/session/rebuild_recording_smoke_test.cc` (`AHighlightOfTheRebuiltWorldStartsAndItsAwardIsReplayable`)

From the reviewer (medium-high confidence, reasoned, not run): the world before `/restart` and the rebuilt world both start at tick 0 (`botsOnlyWorld` builds a default `WorldState`), so without the same-map restart the mixed live buffer still has a first tick at or below the mark, `awardReplayable` holds and `startHighlight` finds the bot. The assertion `worldAt(start()).tick >= rebuilt` holds in both cases. The regression is caught by `HostCommandsLiveTest` (live clears, reader reset) and `ClientReplayRecordingTest`, not by this smoke.

Done when the smoke fails on a buffer that still holds the pre-rebuild world: for example, assert the buffer spans no more than the time played since the restart plus one tick, or run the host a while before `beginMap` so the old first tick lies above the mark.
