# Mortar's direct hit at arming range is below the model's

Area: game, weapons
Where: `unbound/game/weapon_ttk.hpp` `directHit`, `make_info_page.py` `weapon_row`

The model keeps the launch-speed `impact_hp` for a fused row, about 125 hp on the mortar, but a shell can only hit armed after flying its arming delay, and air drag leaves about 101 hp there (measured by the sim test's author, not re-measured). The time to kill is unaffected: by hand, any direct hit from 4 to 125 hp keeps the shot counts 1 / 2 / 4 at today's blast, and impact and blast share a tick. The sim test's `slowed_impact` option drops the impact floor for this row. The page's mortar DpP and DpS, 1325 and 736, come out about 2 % high, against "a number the sim has confirmed".

Done when the model takes the arming-range hit, or the page states the shortfall.

Decided: `directHit` models the drag-slowed hit at arming range.
