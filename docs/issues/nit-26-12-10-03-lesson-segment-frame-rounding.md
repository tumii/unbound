# Lesson segments of a non-whole frame count may each come out one frame long

Area: tools
Where: `tools/capture/advent/lesson.py` `main` (each segment rendered with `-t <length>` at 60 fps) and `build_edit`/`expected_length_ms`; `tools/clip_edit/edit.py` trim plus `fps=`

A segment whose length is not a whole number of 60 fps frames (e.g. 1234 ms) is probably rounded up by one frame through clip_edit's trim and `fps=60`, so a lesson with several such segments could end more than a frame past `expected_length_ms`. Unverified: the smoke fixture uses frame-aligned lengths (1500, 1800 ms). Done when a render of a lesson with non-aligned segment lengths is measured against `expected_length_ms` and either matches within one frame or the rounding is fixed (or documented in LESSON.md), and the code link is removed.
