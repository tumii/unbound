# The scene viewer's smoke test outruns its time limit on a real display

Area: tools/scene_viewer
Where: `tools/scene_viewer/BUILD.bazel` (`:scene_viewer_smoke_test`), `scene_viewer_smoke_test.cc`

The test has no `size` or `timeout`, so it gets 300 s. Without a display its GPU cases skip and it passes in seconds; on a real display (RX 7700 XT) it was stopped after 6 of 39 cases without a failure. One viewer start takes about 28 s there, nearly all of it CPU, and three later cases add about 160 s. So the GPU cases have run only one by one, with a filter.
Done when the whole test finishes on a machine with a display: shards, a longer limit, or several scenes per viewer start.
