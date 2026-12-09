# The death module's interim hand-offs to main

Area: shell / death (phase 7 funnel, phase 9 aggregate)
Where: src/unbound/shell/death.hpp; src/unbound/shell/funnel_state.hpp (`FunnelContext::make_body`); src/unbound/app/main.cpp

Interim pieces of the death module the plan does not define:
- [ ] (f) A published spawn's body comes from `FunnelContext::make_body` (from `FrameInputs::make_body`), a function pointer main fills with `makeSpawnState`; GUIDELINES allow runtime polymorphism only when strictly necessary. `makeSpawnState` lives in `src/unbound/rules/spawn_state.hpp`, which the shell may reach (`shell -> rules`): call it from the shell, or complete the request in app at publish time. Decided: the shell calls `rules::makeSpawnState` directly; tests assert on the request's body.
