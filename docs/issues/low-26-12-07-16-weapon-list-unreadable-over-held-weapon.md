# Weapon list labels are unreadable over the first-person weapon

Area: hud
Where: `src/unbound/render/hud.cpp` (`drawWeaponsElement`)

In a first-person view with the default weapon-list placement (bottom right), the translucent panel sits over the held weapon. On a yellow weapon the grey labels of unselected entries ("Sword", "Disc Launcher M") almost vanish, and the "d" of "Sword" touches the panel border. Seen in the replay POV capture at 1920x1080 (turret scene, frame 6).
Done when every weapon-list label keeps a readable contrast over a bright first-person weapon (scene viewer shot of the list over the yellow weapon at 720p and 1080p).
