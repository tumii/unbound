# Interior map BUDGET comment does not match its slab-map values

Area: maps (classic import, tests)
Where: `maps/tools/classic_interior_maps_test.py` (`BUDGET`)

The comment says each budget is the structure count plus 5 %, rounded down. The `t2_riverdance` value 3076 is 5.4 % over its 2918 structures (the rule gives 3063); `t1_scarabrae` 1506 is 5 % over 1435 within rounding.

Done when the comment and the values follow one rule.

The ten T1/T2 base-mission stems carry the committed count × 1.05, while the comment describes a pre-fit count with 1.10 growth, so for them the check pins today's output.
