# Decide: direct-hit damage and the rating, from the info page's numbers

Area: game, weapons
Where: `unbound/game/weapon_rating.hpp` (`nominalShotDamage`, `nominalDps`), `unbound/common/weapon/weapons.hpp`

The info page's weapon table shows direct-hit numbers (DpS, DpP, TTK L/M/H). Open questions they expose, for the balance pass:
- The ex-tip impaler's rating ignores its direct-hit impact, so its real DPS is above its rating.
- Ex-tip impaler M breaks the S/L pattern (`hit_impulse` 140 vs 150, `explosive_damage` 497.5 vs 537.5).
- Disc, thumper, grenade launchers and mortar deal only the 1-hp floor on a direct hit, against the weapons CSV's "medium direct hit dmg" / "miniscule direct hit".
- The ex-tip wrist crossbow rates 543.75 per shot against its 562.5 target (the blast's blunt share is 62.5 hp); inside the tolerance.
- Railgun per-shot damage (252).
- Per-bullet damage differs within a family (impaler 823 / 763.7 / 810.5 N·s; chaingun 33 / 31 / 29.7) because each row is fitted to its rated DPS.
- The housekeeping items "weapon rating shall factor in splash vs non-splash and knockback" and "decide whether direct hit variant shall have higher rof or higher d per hit".

Done when the developer has turned these into a backlog item or accepted them (deviation files where a CSV row is left as is).
