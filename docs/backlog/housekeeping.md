more human-recorded issues than a plan base, but maybe we can cluster from here:

* grappling hook physics
  * TODO: consolidate status quo and then get generate a plan
  * tether goes right through objects
    -> shall instead correctly wrap around corners (max two, break at third point)
    -> i.e., in a case where there are three pillars, if you grapple the middle and pass them on the right side, you would be redirected by the right one (turns you in a circle around), but once the one on the left touches the rope, it is lost.
  * if no target was hit (hit ground or open space), this should be visibly clear
    * open space => grapple flies of, i.e., player end is cut and the whole role leaves your view (flies away)
    * ground => grapple has nothing to grap, is retraced, i.e., grapple's front end comes back to player.
  * feature: grappling hook: model physically correctly like a rubber band that can stretch to a maximum length and exerts a force to the suit attached (assume structures have infinite weight and are not moveable by it); other objects (suits, the flag) have correct Kino dynamic behavior, factoring in the weights and speeds of the involved objects and the acceleration towards each other as well as the hard constraints of the maximum length.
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

* animations (after remodel)
  * add reload animations for all weapons

* mini features:
  * adapt dash balance again (from 80% for all to 50/65/80)
  * raise chaingun sound a bit, shall be more basedrum like
  * shapes for maps:
    * add extrusion tool for map making: you shall be able to extrude a shape from another to, e.g., generate tunnels. Test on dangerous_crossing_t2.
    * add trapezoid rectangles (i.e., with one face smaller than its opposite), test on same map, towers are 10% smaller on top than on bottom
  * debug overlay only drawn with F3 (the moveable window with the stat tabs, too)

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
