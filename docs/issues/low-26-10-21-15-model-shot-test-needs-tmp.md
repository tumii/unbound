# model_shot_test aborts in the Claude sandbox: googletest captures stderr through /tmp

Area: tools
Where: `src/unbound/app/model_shot_test.cc` (`::testing::internal::CaptureStderr`)

- [ ] Inside the agents' sandbox `/tmp` is not writable, and googletest's `CaptureStderr` opens `/tmp/gtest_captured_stream.*` regardless of `TEST_TMPDIR`, so `//src/unbound/app:model_shot_test` aborts ("Failed to open tmp file ... for capturing stream") and `tools/run_tests.sh` stops before `//:smoke`. Outside the sandbox it passes. Either check the message without `CaptureStderr` (e.g. have the runner take an output stream) or make the sandbox's `/tmp` writable for tests.
