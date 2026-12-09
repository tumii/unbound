# Replay browser listing, inconsistencies and the unmarked viewer

Area: replay
Where: /replays, /replay_terrain; replay browser panel; /overview

Replay browser listing, inconsistencies and /overview docs. Done when every item below is fixed, or recorded as a decision where it says developer call.

- [ ] (a) /replays reads each changed file whole before scanning (~50 MB per file): `/replays` reads each changed file whole before scanning (about 50 MB per file on the first listing) and `/replay_terrain` too unless just listed; a header-only streaming scan would avoid it. The single-threaded panel blocks while the first preview of a large file decodes.
- [ ] (b) A non-empty `replays_dir` is validated against a different directory than the launcher uses: `servePanel`'s `replays_dir` (set by tests only) decides which files the replay routes list and accept, while the Watch button's `replay <file>` start action is resolved by the launched game against its own runtime replays directory.
- [ ] (c) The /overview JSON does not mark the viewer: `OverviewAgent::is_viewer` is not sent, so a client file's viewer is invisible in the preview.
