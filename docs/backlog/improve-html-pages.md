Create a series of context-optimal plans for the following task:

Both pages we have (configure and info) shall work better together.
Esp. the configure page needs an overhaul, restructure as follows:

left of the player card/toggle, there shall be some symbols, left to right:
* play symbol
  - has the following content:
    - connect (server mask, maybe server list soon)
    - tutorial (just a button to re-play the tutorial)
    - host (settings of current "serve" map etc. settings (and save/load config); below are buttons "play local", "play host", "launch dedicated server")
* record symbol
  - replay list
  - has replay settings (ring buffer, fidelity etc., gather here)
* settings (cog) symbol
  - split in game, graphics, sound, hud, input
  - game shall get color scheme, speed unit, kill cam, fov min max step, third person cams (enabled, settings), spec fly settings
  - graphics: all render settings
  - sound: the volumes
  - hud, as is
  - input, as is
* symbol for loadouts?
  - loadouts, as is
* info symbol
  - show info page below the navigation row with the symbols

=> also split the config files accordingly (i.e., the player config is mainly the name, colors and unique id, game/sound/recording are new sub configs)
=> unbound shield and text and link on the left vanishes, instead, do the unbound Text only logo on the top left in the navigation row, and if you click it, you just see the shield symbol below the navigation row.
=> make sure I did not miss an entry
=> player colors are now only settable via the player card -> Edit (which si fine), but please use "player color" instead of "suit color"
