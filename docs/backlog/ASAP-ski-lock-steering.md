# Ski lock: steer up and down in pipes

Major point. To be planned in a fresh session as soon as possible. Written down from the bookkeeping audit (docs/reports/2026-10-31-debt-critic.md).

## Developer's word

"The lock is not desired as it is ATM, you should be able to still steer up/down in pipes, currently you get locked in one height witch was not intended"

## Current state

- The lock holds a constant height. Over a rising floor it lets go at about 5 s, once the ramp reaches the board, and does not ride up (`tools/scene_viewer/scenes/ski_board_c_rising_wall.sh`).
- PLAYTEST P-MOV-05 expects "a rising floor raises the lock line without a snap".

## Absorbs

- [26-10-30-03](../issues/low-26-10-30-03-ski-lock-over-rising-floor.md): Decide: should the ski lock's line climb a rising floor?

Related: [26-10-01-07](../issues/low-26-10-01-07-ski-lock-behaviour.md): Ski lock behaviour: heading slide, jump-off, edge cases

## To clarify with the planner

- How the player steers height while locked, in pipes and on flat walls, and what happens to the lock then.
- Whether the height follows the floor on its own, as P-MOV-05 expects.
- What the steering costs in energy and speed.
- The six walls and the half-pipe and structure-pipe cases of P-MOV-05, rewritten to the new rule.
