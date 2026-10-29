# Config menu set combo cuts long names mid-glyph

Area: menus
Where: `src/unbound/app/config_menu.cpp` (per-domain "config:" combo, fixed 160 px)

A config set with a long name shows in the Escape menu's per-domain combo cut mid-glyph against the arrow ("a_really_long_confi" at 1280x720), with no ellipsis and no tooltip. Done when a long name is shortened with an ellipsis and the full name is reachable (tooltip or a wider combo).
