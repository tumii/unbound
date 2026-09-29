server and clients shall be able to record a replay.

the replay shall be able to reproduce the players view as exactly as possible
since we have the snapshots, the play shall also be fast-fowardable, slowable, pausable, reversable and jumpable.

there shall be a tab in the configure html view where we can select reviews we recorded and replay them.

bonus: preview (like server preview) with bar to spool back and forth the minimap view, to skim a replay before actually looking into it in-game

in-game replay view: like spectator (if we add a feature here, it shall be added for spectators too)
- selecting players, getting their hud, view from 1st, 3rd or freelook around them.
- switch between players instantly, or via "fly to" which slerps the spectator view in a digestable manner (limited speed, turnrate, acceleration)
- free fly mode with graceful controls (current F5 has ridiculous speeds)
- top view (fixed camera from above), click one player to follow them (default 1st person), but slerp into them (digestable)
- spectator hud shows one line per player showing:
  * player name
  * symbol for armor class (or simply L/M/H)
  * bars for current health/shield/energy
  * symbol for held-weapon 
  * speed (in configured unit) as a 3-digit number
  * symbol for status (dead (skull), holding flag (flay w/ colored cloth), nothing)
  => clickable if current view has free mouse to slerp into player (digestable)
  => players are grouped by team (colored border around each block)

... coming to think of it, review mode shall always have mouse for clicking the reviewer hud (and maybe pinpoint details for spectators if streaming etc.)

- spectator hud also has play/pause buttons, a timeline where one can click to jump to that point in time (for live spectating this is a bonus to work, for offline replay review a must)
- spectator hud also has a speed dial, allowing to set virtual tick rate slower/faster (faster only if behind current server now) and also set the tick rate to reverse to spool back, look at a scene forward/backwards

- spectator hud disables compass by default and keys pressed overlay
- spectator hud by default has no speed bars, instead: left and right the player lists for the two teams with stats.
- timeline is at the bottom center of the screen, play etc. buttons above that

- default keys:
  - as single-player tick rate changes, but allowing for negative tick rates
  - num_1, num_2 for next player in team 1/2, num4/5 for prev player in team 1/2, num_0 for overview cam
  - if following player: num_deci for 1st person, num_3 for 3rd person, num_6 for freelook

It could make sense to review the netcode/messages before this step, walk through all messages in the planning process and also judge the size of a replay and feasibility of the live stopping, spooling on client side as spectator.
