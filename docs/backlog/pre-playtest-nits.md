
- The terrain-paint backlog draft is yours to write.

* minor: linux distributable (assumptions on new-ish distribution)

* bug:
  * terminate called after throwing an instance of 'std::runtime_error'
  what():  deserialize: bad flag team_id  (when trying to load into rabbit_hole with PLAY LOCAL in ffa/roam)
  * own laser-guided heavy weapon does not tilt anymore, projectile exits not from muzzle
  * rabbit whole: the dark patches on the hill are still there, see screenshot_20261110_213902.png . they are also BLOCKING physically (when you stand on the hill at the dark patch, you may not pass uphill)
  * HUD: light has an extra row on top that should be trimmed (same screenshot) -> went to HUD plan
  * HUD: value without offset does not render (tried the fps top right corner without offsets, does not render, with 0 0, does render)
  * aiming down, the muzzle is not aligned to the bullets, see screenshot_20261110_215200 and screenshot_20261110_215228
  * Loadout menu: when two items have the same name, we get an error (and cannot select the homonymous item, see screenshot_20261109_081545.png) (so if the loadout is called Light, and I change it to Medium suit, I cannot change back to Light suit)
  * tutorial map broken:
    - invisible wall here (where the crosshair points) screenshot_20261110_222311.png and screenshot_20261110_222317.png 
    - carve out was not done here: screenshot_20261110_222507.png -> terrain should go until wall not have this gap to fall into
  
* go through all in-game menus and reorder/hide etc.
  - QUIT must stay on top, SAVE can go (every tab has its save, nag on quit with unsaved changes)

