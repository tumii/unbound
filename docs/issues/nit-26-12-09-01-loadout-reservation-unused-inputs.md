# publishLoadoutReservation takes and requires frame inputs it never reads

Area: shell
Where: `src/unbound/shell/funnel_state.hpp`, `publishLoadoutReservation`

The function takes `FrameInputs const& in` (unnamed in the definition) and its `\pre` requires `in.view` and `in.session` non-null, though nothing reads either; callers and testers are held to a precondition with no effect.
Done when the parameter is dropped or the `\pre` names only `context.map` and `context.make_body`.
