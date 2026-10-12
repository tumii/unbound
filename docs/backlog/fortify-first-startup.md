add guard to default "play" script
  -> if no active config, assume no config
  -> dialog page opens (landing page for configure setup), ask for name and colors first, generates configs and set active
  -> ask for resolution, mode (window/borderless/fullscreen), details
     - adapt hud config accordingly (e.g., compass to span almost the whole space between weapons and armor), length of speed bars etc. (no overlap, filler sizes can be derived)
  -> dialog for key setup
     - simplified: no down jet, up+jet one key, ski+attach one key
     - advanced: current default
     - wizard: (currently empty/grayed out, will be added as feature and re-used in tutorial; will have explanations for compound keys etc.,)
     - manual: go to input config rider
  -> asks to do tutorial or skip
  -> either way, settings are saved to the current players settings.
* there shall be a main switch in the configure html page to set the active "player" (which loads all their configs at once)
   -> player selectioin should be a top-right corner nameplate field (with the players name in their color, bordered in their secondary color)
   -> clicking on it lets one select known players, or to add a new one (which starts the wizard workflow), if they click on the current, they can reconfigure name and colors directly, no further wizards called
