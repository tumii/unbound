# Profiling tests lean on wall clock and scene assumptions

Area: tests, profiling
Where: `app/session_test.cc` `PausedIterationsKeepPublishingTheLiveProfile`; `tools/bench/bench_runner_test.cc` `EightByteViewerPayloadNamesTheAgent`; `tools/bench/client_frame_work.hpp` `knowledge()`

- [ ] (a) The paused-publish test sleeps 800 ms against the 500 ms publish period (~300 ms slack); a loaded machine can starve the thread.
- [ ] (b) The 8-byte viewer test assumes agent id 1 exists in all 12 recorded ticks, which no header promises.
- [ ] (c) "A run whose team has no side leaves the tracker untouched" is untested; the scene grammar's `--ego-team` accepts 0..4, so a test could build a no-side run.
