# scene_replay: --merc-flag on a map without a MERC stand fails in the run, not the parser

Area: tools (scene replay)
Where: `tools/scene_replay/scene_replay_args.cpp` (check 17), `tools/scene_replay/scene_replay_run.cpp`

- [ ] Check 17 asks only whether the rules score a MERC flag, not whether the map has a team-0 stand; on such a map the run throws "agent <i>: no home MERC flag to carry" after the parse instead of exit 2 up front. The throw is untested.
