* terminate called after throwing an instance of 'std::runtime_error'
  what():  deserialize: bad flag team_id  (when trying to load into rabbit_hole with PLAY LOCAL in ffa/roam)
* Loadout menu: when two items have the same name, we get an error (and cannot select the homonymous item, see screenshot_20261109_081545.png) (so if the loadout is called Light, and I change it to Medium suit, I cannot change back to Light suit)
* HUD: light has an extra row on top that should be trimmed (same screenshot) -> went to HUD plan
* HUD: value without offset does not render (tried the fps top right corner without offsets, does not render, with 0 0, does render)
* aiming down, the muzzle is not aligned to the bullets, see screenshot_20261110_215200 and screenshot_20261110_215228
* own laser-guided heavy weapon does not tilt anymore, projectile exits not from muzzle
* tutorial map broken:
  - invisible wall here (where the crosshair points) screenshot_20261110_222311.png and screenshot_20261110_222317.png 
  - carve out was not done here: screenshot_20261110_222507.png -> terrain should go until wall not have this gap to fall into
* rabbit_hole map: the dark patches on the hill are still there, see screenshot_20261110_213902.png . they are also BLOCKING physically (when you stand on the hill at the dark patch, you may not pass uphill)