more human-recorded issues than a plan base, but maybe we can cluster from here:

* grappling hook physics
  * TODO: consolidate status quo and then get generate a plan
  * tether goes right through objects
    -> shall instead correctly wrap around corners (max two, break at third point)
    -> i.e., in a case where there are three pillars, if you grapple the middle and pass them on the right side, you would be redirected by the right one (turns you in a circle around), but once the one on the left touches the rope, it is lost.
  * if no target was hit (hit ground or open space), this should be visibly clear
    * open space => grapple flies of, i.e., player end is cut and the whole role leaves your view (flies away)
    * ground => grapple has nothing to grap, is retraced, i.e., grapple's front end comes back to player.
  * feature: grappling hook: model physically correctly like a rubber band that can stretch to a maximum length and excerts a force to the suit attached (assume structures have infinite weight and are not moveable by it; other objects (suits, the flag) have correct Kino dynamic behavior, factoring in the weights and speeds of the involved objects and the acceleration towards each other as well as the hard constraints of the maximum length. I.e., attaching to a fix point while moving past it will lead to a circular turn with radius = max length, two moving bodies will circle each other etc. Hooks is assumed to excert it's force to the center of the player capsule (approximated center of mass) - the attachment point at the end of the arm (top right shoulder slot) is purely visual.

* increase self-testing capabilities
  * TODO: check status quo and identify gaps, then generate a plan
  * target: issues that are now only testable/verifyable by a human and should be testable by an agent
  * idea: enable scene-viewer to capture dynamic scenes with any initial state and an input trajectory (commands over time) to enact any dynamic behavior (including multi-agent behavior, i.e., commands from multiple "connected" agents that also start at given initial states)
  * logical pre-requisite (deterministic recomputablity) should be given, if not, this identifies issues in the architecture that need to be tackled anyhow!

* feature: movement predictor
  * drawer that shows a players trajectory if they do not change their key pressed.
  * used for debugging, special mode "if player presses this button at that time" for scene viewer such that physics code can be evaluated (e.g., ego trajectory from different angles trying to stick to a wall)

* return trajectory of throwing arm (after the throw) looks implausible, make sure it is a valid animation. if possible, allow transitioning directly into the next throwing position (setting the target position and letting the algorithm get you the correct transition from any starting position?)

* map pass:
  * flagstands are not accessible on all maps, make a pass over all maps and add accessible flagstands
  * buildings on classic maps? at least try to match the outlines

* dash balance:
  * currently FAR to strong (esp. for light), needs to go back to "as much impulse as X energy would have brought" (light could dash 3 times, medium 2 times, heavy 1 time)
  * the overcharge must stop the regeneration for minimum the time the regen would have taken to recharge as much energy as it took to dash)

* balance pass (maybe do that manually...):
  * weapon rating shall factor in splash vs non-splash and knockback. Currently, gren launchers have full dps of disc with larger and more powerful blast => OP
  * decide whether direct hit variant shall have higher rof or higher d per hit
  * increase melee range to (playtest this...) 2m (may scale with suite size?)

* major issue: any shot projectile behaves unexpected for the user.
  * we have the realistic fireing starting position (at the weapon) and perfect final position (crosshair hits targets exactly in infinite distance) BUT
  * a user expects to hit in the close vicinity if the crosshair is on target.
  * => all weapons shall be handled more centrally -> this hints at defects due to capsule over-estimation => make plan for better suit approx first
* better suit approx
  * provide some (very preliminary) art work
  * model suits as set of capsules
    * arms and legs are two capsules
    * all joints are orbs
    * lower and upper torso maybe blocks (or rounded blocks, if we want to add a primitive...), 
    * head as orb, neck as cylinder
    * feet as lying capsules? (or blocks, or rounded blocks even)
  * adapt positions of thrusters and utility arm
  * no animations for the suit in the first pass, utility arm stays animated, but parameter might change
  * adapt fireing position to fit new model, i.e.
    * over the shoulder positions are just to the side and of the head (=viewport) and slightly above eye level (screen center)
    * normal fireing position in suit's arm reach almost central, slightly to one side (right by default, extension to configurability out of scope)
    * sidearm fireing position mirrored on the other side

• tutorial: major rework (once again):
  • map shall model all zones (and their respective spawn zones) directly, tutor only uses these zones
  • target zones are also visible in 2d
  • use a pop-up dialog to set name rather than chat (user where overwhelmed by too much happening and missed the chat)
  • once the name is set (and colors, plus maybe some more in initial settings) write down the names configs (all copies from default) and set it s the active set
  • split first left, then right as tasks (with visible target zones), then jump (as is), ski (as is), jet (as is), then jump over valley (as is, geometry might change and zone, but if it is editable from the map editor, the tutor shall not require any change)
  • ego shall get the pistol as first weapon, first entrance shall be blocked by 3 boxes w/o shield, then a hall; second entrance is blocked by a shielded box, after first damage: popup with explanation regarding shield regeneration -> player gets disc launcher; through the cleared next entrance, next empty hall, next entry is blocked with multiple non-shielded and shielded boxes, after first damage to those: popup with grenade arm explanation (hold to charge, release to throw, n carried), player gets their grenades; boss is then in next room (fix shotgun not firing bug that persists still)

* minor stuff
  * loadout manager:
    * add description for explosive types
    * taken slots can read, e.g., 2/1 light; visualization could be improved:
      ```
      sa o
      s  o o
      m  o o o
      l  o o o o
      ```
      and then x out the blibs, e.g., with 2 m weapons, the first three signs in the last 2 rows
      (may use utf8 signs rather than "o" and "x" )
      could also draw the slot number 
  * stats menu: reconnecting player is still grayed out
  * for magazine-based weapons: disrupt off-hand reload when switching from off-hand to in-hand if (and only if) the magazine was not completely empty (i.e., if there are 10 of 12 bullets in the magazine, right now I switch to another weapon, passive reload start, I switch back, and cannot fire due to reload in process => this is unexpected. simply cancel the reload while swapping the weapon, if the magazine is not empty; if it is empty, keep reloading (with in-hand speed))

  architecture pass:
  * checker red for quite some time, needs to be fixed
  * first add some manual leave headers and make a blueprint for better dispatch
    => this could be done before color customization 
  * do a net-code pass w/ agent => events did often need rework, there should be a clear cut:
    * events are client side dominated, server side acknowledged (most)
  * dependency cutter keymapper check (state in (context aware), keys in, context-aware commands out)
  * no bleed from physics defines outwards, suit and weapon constants are not physics but game specific!
