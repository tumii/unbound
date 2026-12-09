# Dark weapon hues are hard to read on the HUD's dark strips

Area: hud
Where: `src/unbound/render/hud.cpp`, `imColorForWeapon`

In the advent 05 scripted gameplay blast shot, the kill feed's "Disc Launcher S" is drawn in its dark blue weapon hue on a near-black strip; legible at 1080p, not at half size, and it would fight a player's colour override.
Done when every weapon name in the kill feed and weapon list reads at half size of a 1080p capture.
