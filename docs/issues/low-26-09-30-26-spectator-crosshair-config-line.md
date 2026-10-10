# Personal hud configs lack the spectator crosshair element

Area: config/front-end
Where: configs/default.hud.cfg:spectator_element_13

Personal hud config files carry an empty `spectator_element_13`, so the spectator crosshair appears only after the default line (`spectator_element_13 = type=crosshair name=crosshair anchor=center offset=0,0 file=default`) is copied in by hand. Done when an existing personal hud config without that element still shows the spectator crosshair (default fallback or migration on load), covered by a test.
