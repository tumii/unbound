# Spooling untested paths and unmeasured tick cost

Area: replay
Where: publishLiveOrSpooled, nextSpoolState, RecordingSession; spooling on listen host; one-shot window (`k_one_shot_window_ns`, 50 s) copy, segment decode

Spooling untested paths and unmeasured tick cost. Done when every item below is fixed, or recorded as a decision where it says developer call.

- [ ] (a) Live spooling: state table through real threads and host buffer untested: Acceptance 2, 5, 6, 7 (the state table through the real threads, spawning/joining while spooled, clearing on reconnect, `spectator_rewind_buffer = false`) are tested only through the pure `nextSpoolState`, `RecordingSession` and `publishLiveOrSpooled` (`session/live_spool_test.cc`), not through the real threads. The host (server-role) buffer is not compared against `worldAt`; the server-role rebuild test checks the agent id only.
- [ ] (b) Spooling cost on the 100 Hz host tick is unmeasured: Spooling runs on the listen host's authoritative 100 Hz tick: a jump into an uncached segment decodes up to 100 worlds and the one-shot window (`k_one_shot_window_ns`, 50 s) is re-applied every tick; a timeline drag sends a jump per mouse move (2-segment cache). Measure host tick time while scrubbing and reduce.
- [ ] (c) Replay playback per-iteration cost not measured: Per-iteration cost not measured: every 10 ms the one-shot window (`k_one_shot_window_ns`, 50 s) is copied, and crossing a key decodes a whole segment (up to 500 worlds in a high file) in one iteration.
- Highlights: a highlight started while a spectator spools the buffer by hand replaces the clock; when both clocks have one jump, `SpoolPublisher` does not reset across the jump (stale trails or sounds). A failed decode of the buffer's first world is retried every session-thread iteration (the first-tick cache clears on failure). A highlight start costs up to about 20 `worldAt` decodes in one iteration, unmeasured on a listen host.
