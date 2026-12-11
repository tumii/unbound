# ski_board_b header states stale lock-start times

Severity: nit. Area: tools (scene viewer scripts).

`tools/scene_viewer/scenes/ski_board_b_wall_lock.sh` says the lock forms at about 200 / 400 / 600 ms (light / medium / heavy); `scene_trace` on the built tree shows 180 / 300 / 410 ms. Rewrite the prose from a fresh trace (or turn it into `# expect:` bands).
