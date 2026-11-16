# Two slow tests time out in an uncached full run

Area: tests, tooling
Where: `//src/unbound/world:region_test`, `//src/unbound/render:suit_mesh_test`

In a full `bazel test --nocache_test_results //...` both hit Bazel's 300 s per-test timeout when the whole suite runs at once; each passes when run alone. This is the likely cause of a one-off unnamed failure seen during a full run. Done when both finish well inside their timeout under a full parallel run (shard them, mark them large, or make them faster).
