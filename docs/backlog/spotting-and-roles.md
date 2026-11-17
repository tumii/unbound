for CTF only:
* in the spawn funnel, after the pick team, in the same spot, there is a "pick role" dialog:
  - options: capper, offense, defense, on flag, AUTO/FLEX
  - if a role is chosen, that is known on server, scoring is used regarding role (today everybody is flex and it is later decided what they are, not anymore! (except the ones taking the flex spot, which get's 30% of the all role-specific points for their actions))
  - role is shown on score board (we may need to extend the width at this point, don't if we do not have to)
* when spotting an enemy with the wrist laser (or by the marker turret)
  - auto generate team-chat message: "Spotted <Speed (if applies)> <Damage (if applies)> <Armor Type> <Role (if any)> <Where>
  - Speed: if > 100 "fast", if > 200 "very fast", if > 300 "ludicrously fast"; between 20 and 100 "slow", < 20: nothing
  - Damage: if > 90% "full", if <33% "low", if <10% "very low" >, between 90 and 33 nothing
  - Armor Type: Heavy, Medium, Light
  - Role: Capper, Offense, Defense, On Flag, Flex
  - Where: NW, N, NE, W, Center, E, SW, S, E (written out)
    -> for now we only have 9 quadrants on each map, but it should be extendable to maps defining regions (west aqueduct, north hill, ...) in a follow up
    => we should already just add this to the map and default it to the nine regions (if no region is specified)
  - Examples: "Spotted low Heavy On Flag North", "Spotted very fast full Light Capper South West"
* this enables the spotting and role-dependent scoring that was prepared, check what landed of that
* the spotting auto chat works also in non-role dependent modes (all but CTF), then without the role field.
