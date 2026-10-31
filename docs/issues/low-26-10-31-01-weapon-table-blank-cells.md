# Weapon table cells read blank without saying why

Area: tools, weapons
Where: `src/unbound/serve/info_page/make_info_page.py` (`weapon_table`, `weapon_notes`), `unbound/kinematics/weapon_ttk.hpp`

The unified weapon table leaves cells empty for rows the direct-hit model does not cover, and a blank cannot be told apart from a broken row:
- Boom Blaster: DpS, TTK, R, DpP and FpP all blank, though it deals `damage_percent` of its push; its note does not say what it does.
- Ball Launcher and the Rubber payload: nearly empty rows.
- Shock Lance: blank TTK beside Melee's hit counts.
- Melee and Railgun: a bare `(n)` hits with no time, which looks like a failed cell.

Done when each such row says in Notes or in its cell why the number is absent, or shows it.
