# The replay map-load error path is untested

Area: replay
Where: app/main.cpp loadMap (the `--replay` branch)

- [ ] `./play --replay <file>` whose map is missing prints `replay: map '<stem>' failed to load` and exits 1; no test runs it. The `--serve` and local-play map-load errors are covered by the two-process smoke (`tests/two_process/start_errors_test.sh`).

Done when a test runs `--replay` on a file whose map is missing and checks the message and exit code 1.
