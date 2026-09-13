more human-recorded issues than a plan base, but maybe we can cluster from here:

graphics:
* weapons:
  * arm throwing animations need to be redone
  * chain barrels to thick, maybe adapt also bullet size, but keep large tracers
  * railgun needs to be larger than its beam, held all the time by arm!

map:
  *

feature:
* flag-related
  * while holding: flag is in approx. right position, but not attached to pole -> attach pole and decouple from view port (so if we look down left it may not be visible and if we look up right it may be more visible); while charging the trow, flag should move back (charging the throw) and then it is thrown in the view direction.
  * flag hitting mid air is buggy (first hits stops velocity)
  * flag respawn time shall be raised to 60s, add hud hint
  * flag shall behave physically (weight, drag) 

* implement grappling hook.
  * decide on physically correct implementation (max length, stretchiness + is there a max force before it snaps?)
* implement flag object
  * throw (or drop with taping instead of holding)
  * indicator in hud text: (N has the flag, flag will return in X)
  * indicator in hud position visible, think about how, distance indicator?

* movement predictor
  * drawer that shows a players trajectory if they do not change their key pressed.
  * used for debugging, special mode "if player presses this button at that time" for scene viewer such that physics code can be evaluated (e.g., ego trajectory from different angles trying to stick to a wall)
