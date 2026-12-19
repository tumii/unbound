# ego_context: undeclared direct deps; keymap doc nits

Area: shell, input
Where: `src/unbound/shell/ego_context.cpp`, `src/unbound/shell/BUILD.bazel` (`ego_context`, `ego_context_test`), `src/unbound/input/keymap.hpp`

- [ ] `ego_context.cpp` uses `mm / s`, `numerical_value_in`, `AgentBody::ski_normal` and `jump_cooldown_remaining` without including `unbound/common/units.hpp` or `unbound/state/agent.hpp`; the `ego_context` target lacks `//unbound/common:units` and the state dep. It builds only through transitive includes.
- [ ] `ego_context_test` deps: `//unbound/common:units` sits out of alphabetical order.
- [ ] `k_composite_jump_uphill_min` brief says "measured, see compositeJumpAgainstSlope", but that function's Doxygen names no measurement.
- [ ] In the `KeyMapper` class doc the "EXCEPT when `!settings.dash_while_carrying`" clause now follows the held-key jet sentence and reads as its exception.
