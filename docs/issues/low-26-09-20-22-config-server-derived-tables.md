# config_server hardcoded suit/loadout lists

Area: server/modes
Where: serve/config_page/config_page.html suitRadii; src/unbound/serve/config_server.cpp /loadout_tables

config_server hardcoded suit/loadout lists. Done when every item below is fixed, or recorded as a decision where it says developer call.

- [ ] (a) Browser watch canvas has a second source of truth for suit radii: `serve/config_page/config_page.html`'s `suitRadii = [3, 4, 5]` is a second source of truth for the browser watch canvas. Derive it from the suit table.
- [ ] (b) config_server /loadout_tables hardcodes the chassis list: `/loadout_tables` hardcodes the chassis list; read `armThrowBehaviors()` instead so the endpoint follows the tables.
