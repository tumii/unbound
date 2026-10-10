# Joint-limit clamp cost and testability

Area: arms/animation
Where: joint limits clamp (linear walk over ~250k arm roots); joint limits clamp, generator

Done when indexed/budgeted and testable.
- [ ] (a) Joint-limit clamp costs 4-14 ms per call: The clamp costs about 4-14 ms per call (a linear walk over about 250k arm roots). Fine while nothing calls it per frame, but it needs an index or a budget before it is used live.
- [ ] (b) Joint-limits: unreachable tie rule, unheadered budgets, data-only notes: Untestable or unpinned: the clamp's tie rule (lower node index) cannot be reached through a pose; A2's node/time budgets are in no header (the generator prints them); the heavy hip ball 118 mm is a data note only; A1 rebuilds only the light suit in the test.
