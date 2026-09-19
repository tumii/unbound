weapon pass
* loadout screen improvements
  * web-version shall be refined to resemble in-game loadout screen more.
  * esc-menu version (raw cfg viewer/editor) shall hint at loadout screen (N by default)
  * in-game loadout screen shall get a visual overhaul
    - two column layout, choose things left, see stats right
    - if you select the armor, you see the hitpoints, energy, mass, available weapon capacity... on the right
    - then you have the number of slots -> remember the slots are not bound to the weapon size
    - the counter on the right shows, e.g., 0/1 heavy weapons (for a heavy that did not select a heavy weapon in any slot)
    - the stats of the last selected weapon is shown below the armor stats on the right
    - arm defaults to "utility" and then has the grenade submenus, if it is de-selected there is a warning on the right that says: you cannot carry/return the flag without utility arm    
* weapons balance theoretical baselining (make sure the values in game represent roughly the following)
  * baseline for dps is the disc launcher (500 dmg light explosive disc damage)
  * weapons are always rated relatively to it.
  * weight dps (rough values in percent):
    - sa: 75%
    - small: 100%
    - medium: 125%
    - large: 150%
  * kind-of dps (rough values in percent):
    - explosive: 100%
    - direct-impact (e.g., shuriken version, soon to come): 133%
    - sustained damage (e.g., chainguns): 66%
    - alpha striker (e.g., shotgun): 50%
* add shuriken launcher (white-blue (i.e., very bright blue, almost white) disc that only does direct hit damage) in s/m/l
* add impaler (and explosive tip impaler), a new weapon type
  - has magazine size, i.e., can shoot n times rather rapidly, then needs to reload
  - add manual reload key "r" by default, to trigger this on non-empty magazine, empty or off-hand triggers automatic reload
  - projectiles are small arrows, take values from csv (numbers weapons)
  - visually, hints are also in the csv (public summary), crossbows can be approximated as long flat boxes, overhanging perpendicular to the main box
  - use red for ex-tip and white-red for direct-hit variant
* add shock payload to grenade, check if forced flag drop mechanic is implemented for kinetic, make sure shock and kinetic drop the flag on enemies, both differently, as described in the csv.
* fix the standing mine findings:
  - no friend or foe detection
  - arm after 3s (blink red once, beep once)
  - after being armed: once somebody comes into capture radius: blink red repeteadly, double beep once
  - the hover variant shall really hover in mid air. => throw as usual but grenade has no gravity affecting it (like disc) and slows down rapidly (huge air drag); stays mid air in its position (may have bounced of a surface/wall) and activates as described for "normal" mine
  - mine color is dark brown

frameworking:
* increase self-testing capabilities
  * target: issues that are now only testable/verifyable by a human and should be testable by an agent
  * idea: enable scene-viewer to capture dynamic scenes with any initial state and an input trajectory (commands over time) to enact any dynamic behavior (including multi-agent behavior, i.e., commands from multiple "connected" agents that also start at given initial states)
  * logical pre-requisite (deterministic recomputablity) should be given, if not, this identifies issues in the architecture that need to be tackled anyhow!
