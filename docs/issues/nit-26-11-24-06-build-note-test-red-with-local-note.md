# Build-note test goes red when a note is set in .bazelrc.local

Area: app/build stamp
Where: `src/unbound/app/build_stamp_test.cc` `NoteIsEmptyWithoutTheFlag`

The test asserts `buildNote() == ""`. A developer who puts `--//src/unbound/app:build_note=...` into `.bazelrc.local` for playtest builds gets a red `tools/run_tests.sh`. The flag is meant for exactly such builds.
Done when the test reads the note the build was configured with (or is skipped when one is set), or the docs say the note belongs on the command line only.
