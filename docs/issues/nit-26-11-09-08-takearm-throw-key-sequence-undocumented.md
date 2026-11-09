# takeArm: how the throw key drives a release is not stated from the caller's side

Area: physics
Where: `src/unbound/physics/arm_step.hpp` `takeArm` Doxygen

The `takeArm` Doxygen says the commit is a held `throw_held` key and the in-time release is "when stepArm launched", but not that the launch comes from letting go of the key after spin-up, nor that `releases` follows later still, at `armThrowGate`'s swing crossing. Holding `throw_held` throughout never releases. A tester could not write a `stepWorld` throw sequence from the headers alone (seen while testing the buckler drop on a grenade release). Done when the Doxygen states the caller-side sequence: hold through spin-up, let go to launch, `releases` on the swing's release tick.
