# Decide: Is the time to kill right?
Area: combat, weapons
Where: `unbound/game/weapon_ttk.hpp` `timeToKill`, `hitsToKill`; weapon and suit tables in `unbound/game/`; the info page's weapon table (`src/unbound/serve/info_page/make_info_page.py` `weapon_table`)

A player fighting with the default loadouts dies and kills at a pace set by weapon damage, rate of fire, shields and armour; the question is whether fights end too fast or drag on.
Each weapon's time to kill per suit is computed by `timeToKill` and shown in the info page's Stats → All weapons table (TTK L, M, H). P-MOV-10 is where it is felt.
Options: (1) keep the current numbers; (2) lengthen the time to kill (more armour or shield, less damage); (3) shorten it.
