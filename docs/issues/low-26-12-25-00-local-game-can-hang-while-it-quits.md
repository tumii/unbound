# A local game can hang while it quits

Area: app
Where: `src/unbound/app/main.cpp`, the end of `main` after the `[profile] wrote` line (the sound thread's join, `renderer.reset()`, the SDL teardown and the destructors); test `tests/two_process/start_errors_test.sh`, case `local_load_lines`

Seen once, in cloud gate run 51672311225: `--play --profile-seconds 5` wrote its profile and then did not exit within the test's 30 s (exit status 124).
Twenty runs of the test on the developer's machine passed, in 10 to 15 s each.
The log does not say which step hangs, or whether the runner was only slow.
Done when the cause is known and fixed, or when a hang prints where it stands (for example the test sends SIGABRT and keeps the threads' stacks) and it has not come back.
