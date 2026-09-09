more human-recorded issues than a plan base, but maybe we can cluster from here:

graphics:
* weapons:
  * arm throwing animations need to be redone
  * chain barrels to thick, maybe adapt also bullet size, but keep large tracers
  * railgun needs to be larger than its beam, held all the time by arm!
* minimap
  * player symbols for L/M/S must be distinct
  * draw buildings, too
  * spawn picker: position and direction shall scale with screen pixel, not map size (currently it is huge on small maps, not readable on large ones)
* map:
  * structures get own colors, a map-default, plus an attribute per structure (also for grid; by defaults structures shall be bright gray with slightly darker gray x-y grid and height grid)

feature:
* implement grappling hook.
* implement flag object
  * pick up (only with arm), throw (or drop with taping instead of holding), spawn back to stand after 30s or if touched by own team (with arm only)
  * indicator in hud text: (N has the flag, flag will return in X)
  * indicator in hud position visible, think about how, distance indicator?
  * indicator on minimap
* game mode "slice wars":
  * n predefined slices on a map
  * spawn in middle one, duel;
  * if A wins, move one slice closer to B flag (and the other way around)
  * in last slice, flag at end, if touched, win.
  * slices become more advantageous for the defender (simple first draft has hills in the defenders corners)
* movement predictor
  * drawer that shows a players trajectory if they do not change their key pressed.
  * used for debugging, special mode "if player presses this button at that time" for scene viewer such that physics code can be evaluated (e.g., ego trajectory from different angles trying to stick to a wall)
* extend hud configuration with a separate crosshair viewer
  * there is a default crosshair that can be set
  * but you can add a crosshair per bullet type (e.g., all chain weapons including pistol etc.), weapon type (e.g., all disc launcher (sml)) or even per exact weapon (fallback cascade, if there is an exact one, take that, if there is a type one, take that, if there is a category one, that, else, default)
  * web ui should then really show the zoomed in lines/arcs so the preview is sensible.

