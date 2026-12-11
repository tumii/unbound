# Decide: Do the browser panel's navigation icons and wordmark stay as drawn?
Area: tools/logo, serve
Where: `tools/logo/make_logo.py` (the navigation icons and the word), generated `src/unbound/serve/logo_svg.hpp`; `src/unbound/serve/config_page/config_page.html` `#nav-home`, `#nav-loadouts`, `#nav-record`, `#nav-info`

A player in the browser panel (`./play --configure`) navigates by the wordmark and five outline icons in the top bar.
The icons are drawn by `tools/logo/make_logo.py` in the logo's outline style; the art review found the loadouts icon, an "l" with a foot turning right, bending tighter than the logo's turns and possibly reading as a divider rather than a letter and a button; the record icon is a ring with a small red dot; the "i" looks faint beside its neighbours; the wordmark is exactly the player plate's height. P-CFG-23 shows them.
Options: (1) keep the icons and wordmark as drawn; (2) redraw the named icons (the "l" with the logo's turn radius, a heavier "i", a larger record dot) and regenerate.
