more human-recorded issues than a plan base, but maybe we can cluster from here:

* grappling hook physics
  * TODO: consolidate status quo and then get generate a plan
  * tether goes right through objects
    -> shall instead correctly wrap around corners (max two, break at third point)
    -> i.e., in a case where there are three pillars, if you grapple the middle and pass them on the right side, you would be redirected by the right one (turns you in a circle around), but once the one on the left touches the rope, it is lost.
  * if no target was hit (hit ground or open space), this should be visibly clear
    * open space => grapple flies of, i.e., player end is cut and the whole role leaves your view (flies away)
    * ground => grapple has nothing to grap, is retraced, i.e., grapple's front end comes back to player.
  * feature: grappling hook: model physically correctly like a rubber band that can stretch to a maximum length and excerts a force to the suit attached (assume structures have infinite weight and are not moveable by it); other objects (suits, the flag) have correct Kino dynamic behavior, factoring in the weights and speeds of the involved objects and the acceleration towards each other as well as the hard constraints of the maximum length.
  I.e., attaching to a fix point while moving past it will lead to a circular turn with radius = max length, two moving bodies will circle each other etc.
  Hooks is assumed to exert it's force to the center of the player capsule (approximated center of mass) - the attachment point at the end of the arm (top right shoulder slot) is purely visual.

* map pass:
  * flagstands are not accessible on all maps, make a pass over all maps and add accessible flagstands
  * buildings on classic maps? at least try to match the outlines

* balance pass (maybe do that manually...):
  * weapon rating shall factor in splash vs non-splash and knockback.
    Currently, gren launchers have full dps of disc with larger and more powerful blast => OP
  * decide whether direct hit variant shall have higher rof or higher d per hit
  * increase melee range to (playtest this...) 2m (may scale with suite size?)
  * move weapon damage profile (burst etc.) out of "production code" but rather have them as guidelines enforced in tests

* mini features:
  * chaingun L has no laser interaction -> add
  * revisit fall damage -> some dampening or better / easier speed conservation would lead to less damage and more flow


* animations (after remodel)
  * add reload animations for all weapons

* playtest findings 10-01:
  * spinup
    * hud re-design: spinning up shall look as follows (apply also to arm priming a throw etc.) grayed out overlay over selected weapon, when fire is held (throw is charged), the overlay clears from left to right (inverse from the current charge overlay). chaingun now behaves like other weapons reload-wise (quickly back and forth of yellow bar, but that is accepted)
    * spinup for rail/grapple/arm slot weapons: weapon deployment takes 0.5s (animation from idle to ready position)
     => decouple that from the stow away animation of the other weapon, that shall work as normal.
     => apply same for faster side-arm draw: stowing the actual weapon is played with normal speed, just the side-arm hand let's go of the weapon "immediately" and does the quick weapon setup.

  * revisit spawning loop and ensure:
    * if player has no team (e.g., joins), always go to M screen (map/team select)
    * once player chose a team and a spawn position (improve direction drawer to show an arrow rather than a row of spheres), that one is locked in and he does not return to this screen if not pressing M (or F1 or F2)
    * if a player dies and has killcam enabled, his last max(0,min(2s, time-to-spawn minus 1s)) are shown. If he had a killer, from that persons 1st person; if he k-ed out slowly zoom out to the orbital view; if he cratered (no killer, e.g. fall damage), show the last (same time as above) from his perspective and after, from looking at that place on the ground, slowly zoom out to the orbital view
    * while player is dead he always has the prompt to press K for respawn or M for spawn select (take keys from config and style them as keys, obviously), it has a respawn timer ticking down.
    * if the player uses the killcam to rewind, rewatch his position, the k/m dialog blinks.
    * return from killcam to 3d view is by any button that is not bound by spectator hud
    * return from killcam to 3d view by keys other than k and m is blocked for min(1s, time-to-respawn-1s); i.e., not on a 1s respawn timer, 1s for 2s respawn and upwards.
    * You may close M screen with M if a spawn position is selected, you are then waiting in the spawn capsule if you are dead (or return to the body if alive). If no spawn position is selected, any attempt to exit prompt the select a spawn position dialog and the viable spawn zones to blink.
    * ESC also closes M if you have a viable spawn position selected.
    * When in spawn hold, any key (except menu keys) release you. this selection is latched, so once you pressed something, you are not held in place. This is only a measure to protect people browsing they kill cam or the menus while dead.

  * add guard to default play script
    -> if no active, assume no config, ask to go tutorial or skip
    -> in any case, dialog name and colors first, dialog for default keys (simplified or advanced) or ===>
  * add a input wizard (that then explains the simplifications/convenience factors for the keys) (same used in tutorial)
  * initial config wizard also asks for resolution -> adapts default hud config accordingly

findings to improve workflow:
* add model viewer
  * for html page, for each entity, with stats etc. 
  * for visual inspection of elements (like armor) during development / for art critique
  * features: select model, turn, zoom, set render flag (min fideltiy = capsule, medium = body, high = mesh) where it applies 
  * play animation (reload, walk direction, jet direction,...)
  * for player model: select ground plane (with inclination), add wall (where), equip weapon x

Ongoing currently:
  * redesign plates (ongoing)
  * redesign ski/attach (ongoing)
  * redesign sound (ongoing)
