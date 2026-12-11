# Decide: Should the info page's mortar TTK count the shell's arming delay?
Area: serve/info page, tools/info_stats
Where: `unbound/game/weapon_ttk.hpp` `timeToKill`; `tools/info_stats/info_stats.cpp` `printWeapon` (`ttk_s`, `arm_delay_s`); `src/unbound/serve/info_page/make_info_page.py` `weapon_table`, `ttk`

A player reading the info page's Stats → All weapons table sees the mortar's TTK L at about 0.5 s, which is mostly the shell's arming delay rather than its damage rate.
`timeToKill` times the kill from the first shot's tick on the weapon's shot schedule plus the direct hit's impact delay; the mortar's `weapon::Fuse::arm_delay` is 0.1 s to 0.5 s (`physics/projectile.hpp:589`), and the table prints `ttk_s` as `<s> s (<hits>)`.
Options: (1) keep the TTK as computed; (2) keep it and add the arming delay to the mortar row's Notes so the number reads right; (3) leave fuse delays out of TTK and show them only in Notes.
