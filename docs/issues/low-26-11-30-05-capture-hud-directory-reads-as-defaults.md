# applyCaptureHud: a <set>.hud.cfg that is a directory applies the default HUD

Severity: low. Area: app/replay_capture.

`applyCaptureHud` (`src/unbound/app/replay_capture.cpp`) opens `<config_dir>/<set>.hud.cfg` with `std::ifstream` and reads it with `text << file.rdbuf()`, then checks `file.bad()`. When the path is a directory the open succeeds on Linux and the read fails, but `operator<<(streambuf*)` sets failbit on `text`, not on `file`, so the text is empty and every HUD field silently takes its default. The header promises "cannot read <path>" for a file that cannot be read. Reasoned from the library behaviour, not run.

Fix: refuse a path that is not a regular file (or check the read's success on `text`) with the documented message, and pin it with a directory in `replay_capture_test.cc`.
