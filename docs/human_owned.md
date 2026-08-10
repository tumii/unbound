
## Human-owned Backlog -> to feed the ORCHESTRATOR

NOTE: AI may never write this file
If issues are done, they will be marked as done in ISSUES and a human will remove both after review.

- spectator not seeing projectiles still not fixed
- joiner seeing own projectile stuttering (and explosion stuttering) still not fixed
- joiner sometimes does not see projectiles either
- joiner sometimes sends chat messages (empty) without user prompting (mismatch of messages?)

- add task (this one can be done in addition to the single task you should usually schedule) for one simple agent to scour every single line of code with the following simple set of instructions
  - read every function
  - make sure it does not use pointers if not strictly necessary (prefer references or optionals)
  - add doxygen-style comments.
  - Comments must be short and concise
  - Take special care to add @pre preconditions if the function has some assumptions
  - make sure all internal comments are pruned to a functional minimum, do refactors only if they are guaranteed to not have functional changes, but do them if they improve readability without comments
  - use pragma once instead of custom include guards
  - make sure no test tests a pinned fixed value (we do not want to pin a value, but make sure a function works, so a getter shall just be tested to get a value, maybe the exact value we put in with a setter, but never test any constants, this is just noise)

- add weapon-model mockups
  - blue box for disc launcher, yellow box for chaingun, red box for test-ball launcher etc.
  - they are only a rectangular box, but held below the ego vision such that they render also in ego view.
  - projectile spawn from them exactly.
  - while not active, the boxes are still present at the back of the capsule (changing to them moves them forward, holstering them moves them back)

- add "arm" weapon:
  - read csvs/ for loadouts, gunplay, numbers
  - throws a grenade as first mockup (akin to grenade launcher, but hoists them over the shoulder with less force (they are thrown by the robotic arm, not launched by a weapon))
  - key defaults to "e"
  - needs spinup of .5s before it is launched. When keydown is held for longer than that, release is instantaneous on release of throw key.
  - does not interfere with other weapons (we could fire the chaingun continuously while charging and throwing (it is another weapon, handled by the suit))
  - note that the thrown item may change during play: if a flag (ctf) or ball (roughball) is caught, the throw launches that item rather than one of the suit's grenades

- add proper melee weapon slot:
  - read csvs/ for loadouts, gunplay, numbers
  - default to "q"
  - damage small arc in front of ego, add some mockup effect that shows the area affected (minimal but well visible)
  - during melee, no other weapon can fire
  - note that there will be different weapons in this slot at some point, some may have effects based on the current state, but for now, keep it simple (but do not block future changes with bad design)

- add inventory system
  - read csvs/ for loadouts, gunplay, numbers
  - generate small/medium/large variants of current weapons
  - add pistol, shotgun and thumper for side-arms

- add loadout screen
  - read csvs/ for loadouts, gunplay, numbers, armors
  - add default "n" for changing to loadout screen
  - make sure the web version can also configure this (as always for configuration)
  - loadouts are saved as files (a named set of 9 loadouts -- named by user (aking to other config files) --- 9 slots (keys 1-9), where each slot defines a name, which suit type and which weapons in which slot)

- add advanced customizable color handling
  - there shall be a default color for everything (like teams, weapons, player set their own colors via config,...) but there shall also be the option to override them locally via config.
  - make sure that it is possible, to e.g., config all enemies to always be painted red and all enemy projectiles always have certain colors (rather than their canonical blue, orange, green,...)
  - add option to config to overwrite enemy and friendly colors.
