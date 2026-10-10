# Replay browser listing, inconsistencies and /overview docs

Area: replay
Where: /replays, /replay_terrain; replay browser panel; /overview

Replay browser listing, inconsistencies and /overview docs. Done when every item below is fixed, or recorded as a decision where it says developer call.

- [ ] (a) /replays reads each changed file whole before scanning (~50 MB per file): `/replays` reads each changed file whole before scanning (about 50 MB per file on the first listing) and `/replay_terrain` too unless just listed; a header-only streaming scan would avoid it. The single-threaded panel blocks while the first preview of a large file decodes.
- [ ] (b) Replay browser: list vs preview duration differ; stale preview after reload; dead broken rows; replays_dir validation: The list's duration is over all records, the preview's over rebuildable worlds; the two can differ for one file. Broken rows show a pointer cursor but do nothing; a list reload leaves a stale preview and a running play timer. A non-empty `replays_dir` (tests only) is validated against a different directory than the launcher uses.
- [ ] (c) The /overview JSON field names are undocumented and it does not mark the viewer: The `/overview` JSON field names are undocumented and it does not mark the viewer, so a client file's viewer is invisible in the preview; tests match agents by substring.
