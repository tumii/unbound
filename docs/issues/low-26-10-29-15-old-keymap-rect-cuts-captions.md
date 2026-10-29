# Player sets with the old 230x90 keymap rect cut every caption

Area: HUD
Where: `src/unbound/render/hud.cpp` (`drawKeymapElement`); player `<set>.hud.cfg` files

The keymap is a 9x2 grid sized for the shipped 414x92 rect. Player sets are not migrated and keep `size=230,90`, where the caps shrink to about 23 px and every key name is cut ("L…", "R…", "S…"), so the keymap is unreadable (scene viewer shot at 1280x720). Done when an old-size rect still reads (shorter key names, a minimum cap size, or a one-time migration of the keymap line), or this is accepted.
