# Info page: DpP leaves out the shock term; the viewer's delay read is untested

Area: serve
Where: `src/unbound/serve/info_page/make_info_page.py` `weapon_notes`, `payload_row`, `weapon_table`

- [ ] (b) Shock Baton DpP 100 reads as its damage beside "damage follows target energy", but leaves out the shock term; the Shock payload's 38 is the same kind. Decided: the cell stays as it is and its Notes say "+ shock", matching `grenadeBlastLine`.
- [ ] (c) The viewer's reading of `impact_delay_ticks` has no test: no JavaScript runs here, and a missing key draws nothing, silently.

Done when each item is fixed or accepted.
