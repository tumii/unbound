# Map tests bound base-to-base distance by metres, not by travel time

CSV: `unbound - gametypes.csv` — "maps: are always symmetrical, approximate dimensions by traveltime base2base: 30[s] (no-boost)"
Code: the classic-map test accepts a flag-to-flag distance of 400-2100 m (the converted maps measure 600-1060 m); nothing derives a distance from a 30 s no-boost travel time; where: `src/unbound/world/classic_maps_test.cc` (flag distance band)
Why: the converted classic maps exist to test unbound physics against the old maps, so they keep their own distances; original maps may also vary the distance (e.g. with player count), so a band, not a single travel time, is the rule
Confirmed by the developer: yes
