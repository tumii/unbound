# scene_replay leftovers: MERC-flag map check, header include, undocumented row and id facts

Area: tools (scene replay)
Where: `tools/scene_replay/scene_replay_args.cpp` (check 17), `tools/scene_replay/scene_replay_run.cpp`

- [ ] Check 17 asks only whether the rules score a MERC flag, not whether the map has a team-0 stand; on such a map the run throws "agent <i>: no home MERC flag to carry" after the parse instead of exit 2 up front. The throw is untested.
- [ ] `scene_replay_args.hpp` includes `ui/voice_menu.hpp`, which only the `.cpp` needs; every dependent of `scene_replay_args` picks up the ui header.
- [ ] `scene_replay_run.hpp` does not say which agents have a stats row (the `score` trace lines) or that agent i of the scene is speaker id i.
