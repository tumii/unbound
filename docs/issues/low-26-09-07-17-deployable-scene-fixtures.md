# Deployable scenes: camera range and cosmetic fixtures

Area: tools
Where: deployables.sh scene, chase camera; tools/scene_viewer --deployables, world.deployables

Make the deployable scenes show deployables at range; done when each item below is resolved.

- [ ] (a) The checked-in `deployables.sh` scene puts the barrel behind the agent's held weapon - the side camera is the shot that shows it. The chase camera clamps at 20 m so no viewer shot shows a deployable at 40 m+.
- [ ] (b) `--deployables` fixtures are cosmetic only - a trace that needs deployables wants them promoted into `world.deployables` (a real physics change: collidable).
