# Loadouts nav icon reads as scissors at 24 px

Area: serve, logo
Where: `tools/logo/make_logo.py` (`ICON_PATHS["loadouts"]`), shown in the browser panel's top bar (`config_page.html`, `#nav-loadouts`)

The art review of the panel at 1280x720 and 1920x1080: the two guard strokes sit at the lower ends of the crossed blades, and at the 24 px bar size they blur into two loops under an X — the outline of scissor handles ("cut/edit"). Without the guards it would read as a plain X ("close").

Wanted: crossed swords that read as swords at 24 px, e.g. guards set inward from the blade ends with a short grip below each guard. The icon stays in the logo's outline glyph style (stroked centre lines, `currentColor`).

Done when the loadouts icon at 24 px reads as crossed blades with hilts (P-CFG-23).
