# Box cuts: export, order and flag-tunnel readability

Area: world / render / maps
Where: maps/t2_dangerous_crossing_source, src/unbound/render/structure_renderer.hpp (makeStructureFragUniforms, the outline colour)

Leftover after box cuts. Done when it is fixed, tested or decided by the developer.
- [ ] (d) Decide: on DC T2 (no outline colour set) the flag tunnel nearly disappears 30-40 deg off its axis: the inner wall has the outer face's tone and its grid lines up, so the 5 m opening reads as solid wall; from the two faces without an opening the tunnel is invisible. The Tribes 2 original frames the window and gives the interior a different value (`screenshots/reference/dangerous_crossing_t2/`). Options: an outline colour on the map, an interior tone, or accept.
