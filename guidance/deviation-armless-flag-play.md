# Without the utility arm there is no flag play at all

CSV: `unbound - weapons - public summary.csv` — general: "returning is possible but then takes some time"
Code: an arm slot that holds a weapon or the grapple instead of the utility arm can neither grab, nor return, nor capture a flag; where: `unbound/game/flag.hpp` (`armCanHandleFlag`), `src/unbound/physics/flag_step.hpp`
Why: under playtest: whether removing flag play completely from the arm-slot alternatives reads more clearly than a slow return; not finally decided
Confirmed by the developer: yes, under playtest
