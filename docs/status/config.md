# Status: Config, front end, server browser

Detail behind one area of `docs/STATUS.md`; same rules: current state only, rewrite a bullet in place when behaviour changes, numbers belong in the named headers.

## Config, front end, server browser
- One descriptor table (`config/game_config_fields.*`) drives parse, serialize, `GET /schema` and both editors; bad values warn and default. `active.cfg` selects per domain; `default` is read-only. Shipped `default.*.cfg` may differ from code defaults.
- Server keys `flag_kill_holder`, `flag_kill_others`, `flag_hold_score` override the mode's flag scoring in every mode; a positive `flag_hold_score` in tdm earns a load warning (`flagHoldScoreWarning`), since only teamless `k_kills` banks hold time. Shipped server presets besides `default`: `rabbit` (ffa, only the carrier scores) and `ftdm` (tdm on lives, carrier kills cost 2).
- Browser panel (`serve/ConfigServer`, `--configure`): loopback-only HTTP; play stays locked until `tutorial_completed`. First start opens a wizard (`serve/first_start`); its last step offers the tutorial or "I am a veteran, give me the gist", which sets `tutorial_completed` and opens play > gist, a one-page list of what sets unbound apart from other jetpack shooters. The host tab picks `map_path` from `GET /maps` (internal maps left out; a hand-set value stays selectable); host rows carry `FieldDescriptor::help` tooltips and hide while `fieldAppliesToMode` is false; each config bar saves (no global Save). The arm-weapon picker offers the railgun and the small-category weapons, no "none"; a stored value outside that list shows and saves as `railgun`.
- `main.cpp`: the shell steps before the panels; session threads are SDL-free.
