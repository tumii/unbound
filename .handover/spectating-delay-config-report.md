# Fix round 1, delay config

All five fixes are committed as e0d1b2daa on top of c4320c608.
Worktree `/ai/unbound/.claude/worktrees/agent-a0e8969880b83c1a0`, branch `worktree-agent-a0e8969880b83c1a0`.

## Fixes
1. `src/unbound/app/main.cpp`: local play with a shootout config falls back to `modeName(ModeKind::k_duel)`, keeps the configured map; comment updated, printed line now says duel.
2. `fieldDescriptors()` Doxygen: `spectator_delay_s` comes directly after `respawn_delay_s`.
3. `maps/BUILD.bazel`: playtest comment names `dangerous_crossing_ta`, `katabatic_ta`, `rabbit_hole`; `drop` dropped.
4. `serve_full_test.sh`: the shared client config sets `map_path = ubd_drop`.
5. Long lines wrapped in `dist/BUILD.bazel`, the three `dist/*layout_test.py`, `serve_join_test.sh`.

No test expectations changed. No test exercises the duel fallback; the game was not launched.

## Results (all Bazel commands with --jobs=2, cpu=2, memory=3500)
- `bazel build //...`: exit 0.
- `tools/run_tests.sh`: exit 0, 1114/1114; smoke deferred. `voice_samples_test` is the cached pass from the earlier run outside the sandbox.
- serve_join, serve_full, start_errors by label, `--nocache_test_results`: 3/3 pass.
- unused_deps, dependency-graph, check_docs_refs: exit 0.

## For the orchestrator
- File the issue: local play has no launch check of map against mode.
- `configs/ftdm.server.cfg` names `ubd_cave`, which is not in the `playtest` set in `maps/BUILD.bazel`; the set is unchanged.
- Untracked `.vscode` in the worktree is a sandbox placeholder, not staged.
