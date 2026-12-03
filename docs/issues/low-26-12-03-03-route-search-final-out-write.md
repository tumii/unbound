# route_search: the final --out write is not atomic and close errors go unseen

Area: tools
Where: `tools/route_search/route_search_main.cpp` (`writeFile`, `writeFileAtomic`, the final write after the search)

- Checkpoints go to `<out>.tmp` and are renamed onto `<out>`, but the final write after the search still writes `<out>` directly, so a crash during it can truncate the file after hours of good checkpoints.
- `writeFile` returns the stream state before the `ofstream` closes; a failure on close (disk full) is not seen, and a short `.tmp` is then renamed over `<out>`.
- A failed rename leaves `<out>.tmp` behind.
- Nothing tests "no `<out>.tmp` after a finished run, and `<out>` parses to the final route"; the binary has no header contract.

Done when the final write goes through the same atomic path, close errors count as failures, a failed rename removes the `.tmp`, and a test (e.g. a `sh_test` running the binary seeds-only) pins the end state.
