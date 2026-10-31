# Ski lock pins the height: no steering up or down in pipes

Area: physics
Where: `physics_world` step rule 11b; `tools/scene_viewer/scenes/ski_board_c_rising_wall.sh`

The lock holds a constant height, which was not intended. Developer: "you should be able to still steer up/down in pipes, currently you get locked in one height witch was not intended". With a ramp under a long wall the lock lets go at about 5 to 6 s, once the ramp reaches the board; it does not ride up, and P-MOV-05 says it should.

Done when a locked player can steer up and down in pipes; the behaviour is set by a plan from `docs/backlog/ASAP-ski-lock-steering.md`.
