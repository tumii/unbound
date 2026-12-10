# Info page: the viewer's impact_delay_ticks read is untested

Area: serve
Where: `src/unbound/serve/info_page/make_info_page.py` `graph_json`; `info_page.html`, the viewer's hit tick

- [ ] (c) The viewer's reading of `impact_delay_ticks` has no test: no JavaScript runs here, and a missing key draws nothing, silently.

Done when each item is fixed or accepted.
