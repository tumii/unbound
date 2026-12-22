# The queue line is clipped for names longer than about four characters

Area: hud
Where: `src/unbound/config/game_config.hpp` `spectator_element_14` and `hud_element_23` (208 px each), `configs/default.hud.cfg`

At font 13 and 1280x720, "spectating | up next: tumi" is 179 px of ink plus padding: it leaves about 16 px in the 208 px box of both layouts (`generated/sv/spov/first_1280x720/frame_000000.png`), so "in queue: #N | up next: <name>" with a name of 6 or more characters is cut. The space between the minimap and the score is about 180 px.
Done when "in queue: #12 | up next: <12-character name>" shows whole in both layouts at 1280x720 (smaller font, two lines, or a shorter wording).
