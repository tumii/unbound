# Some info page dashes still do not say why

Area: serve
Where: `src/unbound/serve/info_page/make_info_page.py` `weapon_notes`, `payload_row`, `weapon_table`

- [ ] (a) Melee DpS is a dash beside a real RoF and DpP. Grapple's damage cells, the Explosive, Impulse and Shock payloads' DpS, Splash and TTK, and Boom Blaster's FpP are dashes with no reason, though `weapon_table`'s docstring says Notes explains an absent readout.
- [ ] (b) Shock Baton DpP 100 reads as its damage beside "damage follows target energy", but leaves out the shock term; the Shock payload's 38 is the same kind.
- [ ] (c) The viewer's reading of `impact_delay_ticks` has no test: no JavaScript runs here, and a missing key draws nothing, silently.

Done when each item is fixed or accepted.
