# Scene viewer: no teamless ego, no laser held on a moving target

Area: tools
Where: `tools/scene_viewer/scene_script.hpp` (`--ego-team`, `--laser`, `aim_at`)

Two scenes the enemy-information HUD needs cannot be scripted. `--ego-team` takes only 1 or 2, so the teamless side (ego on team 0) cannot be shot. `--laser` with `aim_at` on a target 30 m away passes over the target's head (the ego stands on the stage pillar), and a fixed `look` pitch loses a moving target, so the tracked state and its path tube cannot be photographed.
Done when a scene can put the ego on team 0, and a held laser can follow and hit a moving agent.

Also: `--body-color` recolours the name tag and tube-arm highlights but not the suit body or the pack shell, so a bright-primary legibility shot is not possible.
