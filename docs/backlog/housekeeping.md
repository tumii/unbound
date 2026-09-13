more human-recorded issues than a plan base, but maybe we can cluster from here:

graphics:
* weapons:
  * arm throwing animations need to be redone
  * chain barrels to thick, maybe adapt also bullet size, but keep large tracers
  * railgun needs to be larger than its beam, held all the time by arm!

feature:
* implement grappling hook.
  * decide on physically correct implementation (max length, stretchiness + is there a max force before it snaps?)
* implement flag object
  * throw (or drop with taping instead of holding)
  * indicator in hud text: (N has the flag, flag will return in X)
  * indicator in hud position visible, think about how, distance indicator?

* movement predictor
  * drawer that shows a players trajectory if they do not change their key pressed.
  * used for debugging, special mode "if player presses this button at that time" for scene viewer such that physics code can be evaluated (e.g., ego trajectory from different angles trying to stick to a wall)
