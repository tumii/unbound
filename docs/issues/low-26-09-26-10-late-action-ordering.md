# Late-action ordering and fallbacks in step()

Area: netcode
Where: step() late-action application; step() late actions

Late-action ordering and fallbacks in step(). Done when every item below is fixed, or recorded as a decision where it says developer call.

- [ ] (a) Late actions on one tick are ordered only within a kind: Late actions landing on one tick are ordered by tick only within a kind: a late fire then reload, or cast then cut, can refuse the dependent action (documented in `step()`). Order across kinds by arrival. Decided (plan-sized): order late actions across kinds by arrival (netcode plan).
- [ ] (b) Late-action fallbacks use server state: A degenerate aim point uses the server's own state for the fallback direction; a late `k_arm_throw` uses the item held when applied; a coasting `select_slot` edge is dropped. Decide per case and make the server use the action's own data. Decided (plan-sized): carry the needed data on the action for all three fallbacks (netcode plan).
