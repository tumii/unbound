# cli_args_test: stdout capture is POSIX-only and ignores its errors

Severity: low. Area: app tests.

`stdoutOf` in `src/unbound/app/cli_args_test.cc` captures file descriptor 1 with `dup`, `dup2` and `open` from `fcntl.h` and `unistd.h` (gtest's `CaptureStdout` needs `/tmp`, which the sandbox refuses). Outside `platform/` nothing else includes `unistd.h`, so the target would not build on a Windows toolchain. The return values of `dup`, `open` and `dup2` are ignored: if one fails the captured text is empty and the "no warning on stdout" assertion passes vacuously.

Fix: check each call and fail the test on error; move the capture behind a small testonly helper with a POSIX and a Windows branch, or into `platform/`.
