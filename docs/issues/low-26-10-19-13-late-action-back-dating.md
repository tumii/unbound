# Late-action back-dating

Area: netcode
Where: `src/unbound/physics/world_step.cpp` (`catchUpLateRound`, the late-action catch-up), `src/unbound/physics/agent_drive.hpp` (`takeDashes`, `takeJumps`: late impulses take effect at the produced tick), `src/unbound/physics/hand_weapons.hpp` and `melee_step.hpp` (late fires, reloads, switches and swings)

Late impulses (dash, jump, recoil, shockwave pushes) take effect at the produced tick; nothing is back-propagated into the ticks a late action was authored for. So a lagged boom jump lifts as much as an in-time one but starts lag-ticks later on the server (the client predicts it at once and reconciles).

- [ ] (a) Decide: back-date late impulses or keep them at the produced tick. Weigh it with live server tick times on minimal hardware (e.g. a Raspberry Pi), which information is withheld from clients that cannot see it yet, and whether far-away events can travel at lower fidelity. Decided (plan-sized): back-date late impulses into the ticks they were authored for.

Done when the developer has decided and the decision is implemented or recorded.
