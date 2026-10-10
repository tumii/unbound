# k_zone_closed (255) is a literal in net/messages.cpp

Area: build/hygiene
Where: src/unbound/net/messages.cpp, server k_zone_closed

`k_zone_closed` (255) is a literal in `net/messages.cpp` because `net:messages` has no `world` dep; give the constant a leaf home.
