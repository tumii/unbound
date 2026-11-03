The allowlist line is in and both checks now pass.

- Commit 270fa73 "unused deps allowlist: left_hand_laser_test links :sim" on branch worktree-agent-abaf10d9d774abf61. The only change is the given line, added to scripts/unused_deps_allow.txt.
- `python3 scripts/unused_deps.py --check`: exit 0 ("clean (994 targets)").
- `scripts/dependency-graph.sh --check`: exit 0.

I did not run tools/run_tests.sh again, since the commit only touches the allowlist.
