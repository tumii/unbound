# Route search: depth stage with several bases and the failed final write are untested

Area: maps
Where: `tools/route_search/route_search_test.cc` (`SearchRouteVariantsDepth`), `tools/route_search/route_search_out_test.py` (`test_failed_rename_removes_the_tmp`)

Every depth-stage test uses one family and one grid, so only base 1 runs. Untested header promises: bases ordered by `betterScore`, a base whose route equals an earlier one dropped, and `depth_base = b` for b >= 2 together with that base's family and grid taken over. The code matches the Doxygen on reading.

`test_failed_rename_removes_the_tmp` discards the process result: a regression that swallows the rename error and exits 0 passes as long as `<out>.tmp` is removed. The close-failure path of the final `--out` write is untested (impractical to force).

Done when a test runs the stage over at least two families or grids and pins the base ordering, the duplicate drop and `depth_base` >= 2, and the failed-rename test asserts a non-zero exit and the "cannot write" message.
