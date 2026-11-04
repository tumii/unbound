# CORE eyes unlit and DEEP chin guard invisible in the head shots

Area: render
Where: `src/unbound/render/helmet_style_mesh.hpp` (CORE eye domes, DEEP helmet chin guard); `src/unbound/render/suit_mesh.hpp`

Seen in `tools/scene_viewer/scenes/faction_b_heads.sh` (team1 and team2, every suit, front, side and quarter), before and after the heavy chin parts were removed: CORE's eyes render as unlit grey spheres, while the script's "Correct" line expects glowing orbs in the optics colour; DEEP's helmet chin guard does not read on the near-black helmet, so the head reads as a plain egg (no insectile outline for competitive mode). The DEEP suit there is near-black with white trim, against `docs/background/deep.md`'s dull grey with yellow and orange; possibly the scene's colour mode.

Done when CORE's eyes glow in the optics colour and DEEP's chin guard reads from front and side at 1.5 m and 5 m in those shots, or the script's expectations are corrected.
