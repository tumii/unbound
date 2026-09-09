this will be a big plan that could lead to being split into multiple, since there might be prerequisites to make the tutorial working as expected.

- at first launch, the player should always go to tutorial. web based browser will later still have the start tutorial button (play is grayed out until first launch)
- game will launch in 2d mode and prompt the player to use the movement keys => we will need a rendition of the movement keys in the gui (left, down, right and up (in the row above, centered), where each key has the currently bound key (from config) as symbol at its lower left edge)
  => these symbols shall be optionally enableable also for the weapons widget (key next to weapon), also overlay of movement keys later for 3d with forward, backward, up, down, left, right, up, down, jet, ski that optionally has the keys next to them

alright, Start in 2d, game features are restricted (just keys not bound, so we do not need to do something programmatically.)
I will write the steps, each takes has to be completed so that  the next phase is unlocked. Tasks are drawn as checklist and marked once  done (checkmark, text green).
Prompt player to move around (left right Arrow)
Prompt player to jump (up arrow)
Prompt player to walk to the slope on the right (he needs to jump over a step to get there)
Prompt player to ski down the slope (down key) and encourage them to play around in the small valley -> if they are done, they shall move further to the right:
Next there is a straight wall up (structure), player shall jump and jet (right mouse) to go ontop that building.
After the building, there is a steep ramp leading to a ramp/kicker over and a deep valley after it. Player is told to ski down use the upward ramp and jet to the other side (make sure simple sliding does not suffice and simply jetting up from the valley is also not possible)
Next, the player gets the ball launcher equipped and is told to aim and fire. Add a couple of destructible (1hp) blocks that block the players path. Place vertical wall above so they must destroy them to proceed. Once they are through, there are blocks with shields. After the player did some date with the balls, there is a message that they should use something more serious. They get a light chain gun and medium disc launcher and are told how to switch weapons (pgdn, home for slot 1,2).
After the shielded blocks are destroyed, five a short message regarding shield vs hit point mechanics (regenerating vs not, regeneration is indicated and stopped by damage), next message is about passive reload (slower than in hand but powerful tool)
Next,  heavy armor is spawned at the right wall of the cave that jump jets to the ceiling and falls down and shoots straight: mortar, medium disc, light grenade, shotgun repeat. Player gets message to defeat the 2d boss to proceed to the next dimension. 
Once the heavy armor is dead, the player is told to press z, 3d side view, then  X - he now is in 3d 3rd person, told to press x again, 3s 1st person.
Now comes the: configure your actual keys part where the player is asked if he wants the was preset or be walked through the keys. If they want the preset, default keys are loaded into his player input config, else, he is asked to press his left, right, forward etc. Keys. Those are then parsed and saved to his config. All keys that are bound in the default config are asked. Attaching is not yet described and not asked, but in the process we mention, oh, and there is melee (klick) and there are grenades (explain limited amount, hold to cook,..)
Next comes a 3d Parcours part where the player basically moves back to where they came from, there is a exit zone, next to their initial spawn (i.e., if they would have been able to walk out of their plane, they could have gone directly.)
Regarding spawning: if a player falls down the initial ramp into the valley, they are told to press k to respawn on top of the building. After that, the respawn point is always the start of their section. (So for the Parcour it is the beginning of the Parcour).
The 3d part is vague for now, but I guess the plan is enough work for the 2d part including the map making and scripting involves.