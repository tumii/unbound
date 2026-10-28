# Decide: loadouts "l" icon reads as a divider at 1x

Area: serve, logo
Where: `tools/logo/make_logo.py` (`ICON_PATHS["loadouts"]`), shown in the browser panel's top bar (`#nav-loadouts`)

The loadouts icon is a plain "l" stem, as the developer asked. The art review of the panel at 1280x720 and 1920x1080 (zoom 100 %): at 1x the stem renders as a solid bar about 3 px wide and 20 px tall, and between the gear and the "i" it reads as a "|" separator splitting the icon row into two groups, not as a button. At device scale 3 its outline is visible. Suggested by the review: give the "l" a foot that turns out to the right like the turn at the foot of the wordmark's "U" or "d", keeping the outline glyph style.

Decide: keep the plain stem, or give the "l" a foot. Done when the developer has chosen and P-CFG-23 confirms the icon reads as a button.
