# Replay capture core: small test and doc gaps

Severity: nit. Area: app/replay_capture, app/capture_run, session/replay_capture_feed.

- `CaptureRun`'s "capture: cannot write <path>" error (`src/unbound/app/capture_run.cpp`) has no test; reachable by removing or write-protecting the directory after construction.
- `ReplayCaptureFeed`'s documented `prev_position` chaining ("every round and agent of a publish after the first has prev_position from the publish before it") has no test.
- `captureDirError` reads a filesystem error from `std::filesystem::exists` (a permission failure) as "does not exist" and accepts the path; the later directory creation then fails instead.
- `parseCaptureOptions`' header says both "a later repeat wins" and "the first failure per flag in argv order"; the code validates every occurrence. One sentence ("every occurrence is validated; a later repeat does not excuse an earlier bad value") would remove the ambiguity.
