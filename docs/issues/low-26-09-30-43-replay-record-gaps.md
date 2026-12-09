# Local-play recording, client record failures and file start order

Area: replay
Where: /record; runPhysicsThread, SnapshotBuffer<ChatRequest>; replay recording, ring files

Local-play recording, client record failures and file start order. Done when every item below is fixed, or recorded as a decision where it says developer call.

- [ ] (a) Local play does not record replays: Local play does not record (plan follow-up).
- [ ] (b) Client F9/F10 failures go to stdout only: a joined client's F9/F10 record failures are printed, never shown in the chat overlay or a HUD toast (developer call: a local chat line, as the `/record` replies, is the likely fit). Decided: show the failure as a local chat line.
- [ ] (c) Replay: old-map chat can land at time 0 of the new file; client files start with messages before the first key: On the listen host, up to one tick of old-map chat can land at time 0 of the new map's file. Client files start with messages at time 0 before the first world key (tick 1 high, 5 low); the reader must tolerate records before the first key; ring files keep their original times and `started_unix_s` of a ring save is the save time. Decided: accept the ordering: document it in the recorder header and add a reader test for records before the first key.
