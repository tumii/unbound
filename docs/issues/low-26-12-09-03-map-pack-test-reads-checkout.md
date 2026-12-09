# map_pack_test round-trips whatever *_source folders sit in the checkout

Severity: low
Where: maps/tools/map_pack_test.py `test_every_map_source_round_trips_byte_exact`

The round-trip test follows its runfiles symlinks into the real `maps/` folder and treats every `*_source` directory there as a map source, tracked or not.
A leftover untracked `maps/tutorial_source/` (only `__pycache__`, from before the `ubd_` rename) fails it on the main checkout with `bundle must contain exactly one manifest *.json at its root, found 0`, while a clean worktree passes.
Done when the test enumerates only the declared map sources (its Bazel `data`), so local leftovers cannot fail it.
