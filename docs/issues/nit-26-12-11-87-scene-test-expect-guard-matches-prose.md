# scene_trace_test's guard accepts a script that only mentions --expect

Area: tools (scene viewer, expectation tests)
Code: `tools/scene_viewer/run_scene_test.sh`

The runner refuses a script that states no `# expect:` line, and one that never passes `--expect`; the second check is `grep -q -e '--expect '` over the whole file, so a script whose comment mentions `--expect ` but whose `scene_trace` call omits it passes the guard, and its test then checks nothing but determinism.

Fix candidates: match `--expect` only on non-comment lines, or have `scene_trace` print a marker line that the runner requires in its output.
