# Decide: pistol and shotgun draw the same graph line

Area: tools, weapons
Where: `src/unbound/serve/info_page/make_info_page.py` (`SIDEARM_ROWS`, viewer styles), `weapon::color` in `unbound/common/weapon/weapons.hpp`

Both are sidearms with colour `#ffe633`, so in the damage-over-time viewer their lines, markers and matrix swatches are identical; only hover separates them.
Style cannot help, since a column has one style.
Either the game's colour table gives them different colours (visible in play too) or the page gives one of them a line of its own.

Done when the two curves can be told apart with both boxes checked.
