# scene_replay: argument checks and the run read different rules, unguarded

Severity: low. Area: tools/scene_replay.

`parseSceneReplayArgs` (`tools/scene_replay/scene_replay_args.cpp`) checks team scores, the clock and flag carries against `rulesFor(mode)`, while `runSceneReplay` hosts the match with `sceneReplayRules(mode)` (calling it from the parser would be a dependency cycle). Today `sceneReplayRules` changes only `warmup_s` and `suit_cap_thirds`, so `team_count`, `scoring`, `score_limit` and `time_limit_s` agree, but no test guards that: if `sceneReplayRules` ever changed one of those four fields, the parser would accept values the run refuses (or the reverse) without a failing test. Related nit: `FlagTeamBeyondTheModesTeamCountIsRefused` hard-codes ctf's team count of 2.

Fix: a test in `scene_replay_run_test.cc` that asserts the four fields equal between `rulesFor` and `sceneReplayRules` for every mode, and read the team count in the refusal test from `rulesFor`.
