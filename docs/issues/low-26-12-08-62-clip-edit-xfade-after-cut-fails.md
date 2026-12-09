# clip_edit fails when a crossfade follows a hard cut

Area: tools
Where: `tools/clip_edit/edit.py` (`build_command`, the join chain: `concat` then `xfade`)

An edit list with a hard cut (xfade_ms 0) followed later by a crossfade join makes ffmpeg exit with "Error reinitializing filters": `concat` outputs time base 1/1000000 while each clip chain ends in `fps=<fps>` (time base 1/fps), and `xfade` refuses inputs whose time bases differ ("First input link main timebase (1/1000000) do not match the corresponding second input link xfade timebase (1/60)"). Seen with synthetic 60 fps sources, e.g. two video clips cut together, then an image clip crossfaded in. Lists that only crossfade, or cut only after the last crossfade, encode.
Done when a cut followed by a crossfade encodes (e.g. `settb` or `fps` after each `concat`), with an argv test.
