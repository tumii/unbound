# Sound feed copies `jetting` the client already carries

Area: app, audio
Where: `src/unbound/session/sound_feed.hpp` (`withSnapshotLoopFields`)

`withSnapshotLoopFields` copies each remote's `body.jetting` from the snapshot, which `GameClient` now carries itself; the copy is redundant on the client path but correct. Done when it is dropped in a sound-feed pass, or kept on purpose with a note.
