# Compass labels and keymap captions are about 6 px glyphs at 720p

Area: hud/ui
Where: `render/hud.cpp` `drawCompassElement` (heading labels) and `drawKeymapElement` (captions under the keys)

At 1280x720 the compass labels ("NE", "E") and the keymap's captions ("FWD", "SKI") render at about 6 px glyph height and only barely read; game detail has to read at 720p. Seen in every shot of `tools/scene_viewer/scenes/hud_b_layout.sh`.
Done when both read at 1280x720 without growing their element past the shipped layout's rects.
