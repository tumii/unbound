# step() contract: ego-frame axes, slice left/right sign, stored-normal rounding

Area: physics, docs
Where: `src/unbound/physics/physics_world.hpp` (`step`), `src/unbound/physics/agent_drive.hpp` (`moveKeys`, `jetThrust`), `unbound/state/agent.hpp` (`AgentBody::jet_thrust_dir`)

Tests pin behaviour the headers do not state: unclamped, forward is (cos h, sin h) and right (sin h, -cos h) of the quantized heading; clamped, right moves along +`slice.direction`; `jet_thrust_dir` rounds each component to the nearest 1/10000 (`toStoredNormal` is private). Done when the Doxygen states all three.
