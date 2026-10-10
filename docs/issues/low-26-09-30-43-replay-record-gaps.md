# Local-play recording, /record reply tests and file start order

Area: replay
Where: /record; runPhysicsThread, SnapshotBuffer<ChatRequest>; replay recording, ring files

Local-play recording, /record reply tests and file start order. Done when every item below is fixed, or recorded as a decision where it says developer call.

- [ ] (a) Local play does not record replays: Local play does not record (plan follow-up).
- [ ] (b) Local-play /record reply untested; client F9/F10 failures go to stdout only: Local-play `/record` reply is untested (`runPhysicsThread` is testable via `SnapshotBuffer<ChatRequest>`, not done); a joined client's F9/F10 failures go to stdout only.
- [ ] (c) Replay: old-map chat can land at time 0 of the new file; client files start with messages before the first key: On the listen host, up to one tick of old-map chat can land at time 0 of the new map's file. Client files start with messages at time 0 before the first world key (tick 1 high, 5 low); the reader must tolerate records before the first key; ring files keep their original times and `started_unix_s` of a ring save is the save time.
