This backlog item will lead to multiple plans.
Cut them for optimal context size and re-use.

The bigger picture: 
* The tutorial shall showcase all movement and weapon mechanics
* This means, the tutorials' "tutor" will manipulate the game state outside the rules, to streamline the process
* Tutorial needs to be well capsulated from normal game (own module, not swamp main)

General phases of the tutorial:
* we start with 2d movement keys (wsad) + up/down/jet/ski in the current fashion
  -> it is after the boss2d that the main body of the overhaul takes place (note that we let the player switch once to 3d and never back now)
* second phase is movement in 3d:
  * a) attaching/wall-riding
  * b) disc/grenade jumping
  * c) a speed section for teaching conserving energy 
  * d) a bounce section introducing the rubber grenades
  * e) a swing section introducing the grappling hook
* possibility to re-do the second phase with any armor (teach N and respawn position; no weapon select yet)
* intermezzo: a short joy ride into the weapon section:
* third phase is shooting/weapon familiarity in 3:
  * five story building with side-arm+melee/small/medium/large weapons/grenades+deployables (one per floor)
  * has some re-spawning bots to shoot at
* intermezzo: underground passage to climbing section
* final phase: take the flag, capture finishes the tutorial.

Map layout:
NW corner holds the largest mountain/volcano, too steep to climb, in the very edge of the map, there is a flag stand with the CORE flag.
The volcano crater is perfectly round 30m diameter, orange glowing hole that sits 1m away from the map border N and W (center at 16/16).
The steep slope gradually becomes less steep and plateaus 5m before the map center before falling rapidly after the next 5 m (i.e., there is a roughly 10m broad almost flat ridge).
In the SW quadrant, wen do not need any more terrain modelling, since it is dominated by a huge, multi-story building.
The rest of the valley will be modelled according to the needs of the Parcour. The hight of the vulcano and belt around it also depends on some physics calculations.

The central East building:
• Stands on 9 tall pillars (it's NW, N,...)
• has a flat "balcony" around it's perimeter (where the 2d agent lands) and entrances on the west and north north east
• has a series of small rooms connected via blocked-by boxes entries.
• change in teaching: first entry one box -> melee, small room, get pistol, clear next box in next entry, small room, shielded box blocks, teach shield, give disc, medium sized room  with low wall in the middle, teach grenade -> large room with boss
• all rooms are 3d cubic rooms with their center in the 2d plane, only he last room has an exit to the north .

Leg A:
* Slightly above the height of the roof of the East building, there are 3 flying walls in N-S direction, left, right, left that allow to land on a tall pillar (same height as East building roof). The lower edge of the first wall shall be at least 5m above the ceiling level to enforce getting height first (since the jumping passage will cost some height)
* the target pillar is 10m in diameter has a flat top and a round wall from its 12 to 3 o'clock  of 5m height extending its N to E side

Leg B:
* to the west of the A pillar, there is an analogous pillar, but this time with a 20m diameter flat top on the 10m pillar; wall ontop has 10m height and is 9 to 12 o'clock (W to N)
* distance between A and B is such that it is barely reachable by all armors when they perform a disc jump from A and burn all their jet (i.e., jump impulse + small disc boost + jet up-forward until apex)
* note, this distance should not be larger than half the map width, if it is, increase map size.

Leg C:
* all the way to the south, mirrored along the W-E axis, there is the third pillar with the same dimensions (and height) as the B pillar, its additional stopper wall is 6 to 9 o'clock
* the terrain between MUST form a bowl in N-S direction that can be used to ski down and jet up. It should be the same valley that the 2d trial is using (where we learn to fly over)

LEG D:
* again mirrored, now forming a square we have the SE pillar.
* it is important that the ground between these two is nearly flat, or at least has a nearly flat area in the middle 2/3s of the way when connecting both.

LEG E:
* let there be 3 flying orbs (of slightly lowering hight) on the connecting line between pillar D (SE) and the rooftop of the East building

INTERMEZZO 2 guns:

From the East building rooftops SW corner, add a 3/quarter pipe, where 1 quarter is missing (starting at the top, but then every 5m randomly at any of the 12 clock directions). this leaky pipe is angled down to the NE corner of the SE building.

SE building:
* the whole south east corner of the map (spanning from 2d starting plateau southwards) is separated by 2 walls (N and E), with only one entrance: the just described pipe
* within, there are 5 floors that span the east third of the building, the other 2/3s are just an open atrium.
* on the top floor (where we arrive with the tunnel), there is a booth for each small weapon in the game. -> put a rotating render of the weapon into the booth -> if the player walks over it, he equips the weapon in his first slot
* on the next floor down, there is a booth for each medium weapon in game, aswell as in central position, a medium armor (player switches to medium armor when he has another one -> also add a light armor on top, as soon as the player is not light anymore); weapons are equipped in the second slot, if the player is medium or heavier armored.
* on the next floor down, there is a booth for each large weapon, aswell as the heavy armor.
* the next floor down is the ground floor and it has a booth for all melee weapons and thrown weapons + deployables
  -> special case protector turret, if you walk there, an enemy protector turret spawns next to the heavy bot

Bots in SE building:
* in the atrium, there are 3 clusters of bots.
* one heavy-suit bot in the south of the atrium that jumps, hovers at low height until its energy is depleted and lands, waits until the e is full again; repeat. If it dies, it respawns 5s later (in spawn hold, then releases)
* two medium-suit bots in the middle of the atrium standing 8m apart. These jump and jet up until depleted, fall down (jet a bit before landing for no fall damage). Once the one has landed, the other flies up. If they are shot of place, they return to their position and repeat the jumping ritual. Also do respawn as the heavy once dead.
* three light-suit bots in the north of the atrium running in a 10m diameter circle (one every 60 degree as target position); they are dashing sporadically in one of the 6 forward/forward upward directions (not all at once, and not the same directions, just roughly one every 2s, bee-lining afterwards towards the target position)

* INTERMEZZO 2 flag:
  * there is a 5-m wide and high tunnel from the ground floor of the SE building to the north right into the volcan's crater whole.
  * on the floor in the tunnel (earth-like ceiling, see skatepart map), there is a sunken-in half pipe 2m radius on the right of the tunnel that in the middle crosses to the left side (with two 90 deg connectors)
  * within the volcano, there are 2m-wide platforms in a spiraling pattern upwards along the rim of the crater, always covering 30 degrees, then 10m higher and 10 degree further the next 30 degrees, 

Flag and finale:
* enemy flagstand is, as described, in the NW corner
* own flagstand is right next to the staring position, just north of it, so it is not part of the initial slice.

The target zones and respawn positions are 
* after boss:
    respawn in boss chamber, target on north balcony,
    then roof, box hanging  the roof so we see it from the outside
* leg A:
    respawn on the roof, target pillar A
* leg B: 
    respawn on pillar A, target pillar B
* ...
* once we finished leg E, respawn is on roof, target tunnel entrance, then top floor
* shooting part: respawn is always top floor, target will be north-tunnel entrance once every bot was destroyed once.
* then, target is bottom of volcano, becomes last respawn
* target enemy flag
* target capture flag -> done.

Learning nugget once E was done:
* press M for map, now respawn positions are choosable, L/M/H is choosable -> player is encouraged to re-try parcour with medium/heavy

Learning nugget once all bots were destroyed once:
* press N for loadout menu, see dps numbers and comparison

Things to consider when building the map:
* dimensions must be derived from physics
* how to represent the SE building: does it stand on the lower floor level -> we need to levels due to the tunnel, right?

Things that needs figuring out:
* pickup mechanic not part of the game -> tutor may overwrite player loadout -> what's the best way to introduce this with minimal invasiveness to the normal game

