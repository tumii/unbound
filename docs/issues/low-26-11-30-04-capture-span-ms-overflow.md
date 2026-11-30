# parseCaptureOptions: --capture-from/--capture-to overflow on huge values

Severity: low. Area: app/replay_capture.

`parseCaptureOptions` (`src/unbound/app/replay_capture.cpp`) converts `--capture-from` and `--capture-to` with `ms * 1'000'000` in `std::int64_t`. A value beyond about ±9.22e12 ms overflows (undefined behaviour); in practice it wraps, so a crafted value can land inside the replay's span and be accepted, or the span error prints a nonsense range.

Fix: refuse a millisecond value whose product would leave int64 (compare against `INT64_MAX / 1'000'000`) with the flag's `invalid` message, and pin it in `replay_capture_test.cc`.
