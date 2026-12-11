# Lesson grids: the top row starts moving before rows 2 and 3

Area: tools
Where: `tools/capture/advent/lesson.py` `_segment_command` (grid branch: per-tile `trim=start=in_ms`, `fps=60`, `tpad`, then `xstack`)

In video 06's render, the first frame of the up grid (about 6.12 s) and of the sideways grid (about 8.4 s) shows the top row already jetting while rows 2 and 3 still stand idle; the down grid (about 9.4 s) starts in step. All tiles of a grid use the same `in_ms` (100) and come from captures with the same timing, so the offset comes from the composer, not the scenes. Seen by the art critic on 1920x1080 frames at the grid cuts.

Done when every tile of a grid shows the same scene time on the grid's first frame (a frame-step check of the three video 06 grids shows the nine agents start their jet on the same frame).
