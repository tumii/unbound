# Config menu "(live)" tag runs under the value column for long field names

Area: ui/menus
Where: `src/unbound/app/config_menu.cpp` field row (`TextDisabled("(live)")` after `SameLine`)

In the in-game config menu, a live field inside a restart-only domain gets a "(live)" tag on the same line as its name. For long names (`hit_confirm_sound_percent`, `first_person_tilt_percent`) the tag runs under the value column's widget, at every UI scale (scene viewer `--menu config`, 1280x720 and 1920x1080).

Done when the tag never overlaps the value widget for any shipped field name: wrap, shorten, or move it into the label column's width.
