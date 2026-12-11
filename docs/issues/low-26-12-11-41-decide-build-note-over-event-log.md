# Decide: May the build stamp's note line print over the event log's text?
Area: render/hud, app
Where: `src/unbound/app/build_stamp_text.hpp`; the stamp's placement (`render/build_stamp_layout_test.cc` `BuildStampOriginTest`); `src/unbound/app/BUILD.bazel` `build_note`

A playtester or video viewer running a build made with `--//src/unbound/app:build_note=...` sees a third stamp line right of the score panel; at 1280x720 a 30-character note sits on the event log's second entry row, letters over letters.
The stamp's origin follows the score element (right of it, at its top) and its three lines stack downward; nothing moves the note clear of the event log, and line 2 running into the log's panel is accepted.
Options: (1) accept the overlap: notes are for builds handed out, read once; (2) cap the note's length so it ends before the log; (3) draw the stamp's lines on a plate above the log.
