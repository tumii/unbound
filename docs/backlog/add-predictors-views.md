Add the following feature:
  * drawer that shows a players trajectory if they do not change their key pressed.
    * default to C
    * shown as transparent capsule tube
    * trajectory length: 2s
  * marker laserpointer added
    * fires from left-hand fireposition, no "gun" or anything else there, just the beam in player effect color
    * if the beam hits a player, its forward trajectory is shown (the one implemented above)

  * Note: the drawer may be used for debugging, special mode "if player presses this button at that time" for scene viewer such that physics code can be evaluated (e.g., ego trajectory from different angles trying to stick to a wall)