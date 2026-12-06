# clip_edit's dry-run total is not the encoded duration

Area: tools
Where: `tools/clip_edit/edit.py` (`--dry-run` `total_ms`, the `trim=start:end` filter)

ffmpeg's `trim` keeps the source frames whose timestamps fall in [in, out), so each clip whose in or out lies off the 60 fps frame grid comes out up to a frame longer or shorter than its length. The advent 02 gameplay edit list totals 8030 ms (481.8 frames) and encodes to 483 frames (8.05 s); an earlier six-clip list missed a plan's "± 1 frame" criterion by 0.2 frames for this reason alone.
Done when `--dry-run` reports the frame-exact total (the source frames inside each window), or edit lists are checked to lie on the frame grid.
