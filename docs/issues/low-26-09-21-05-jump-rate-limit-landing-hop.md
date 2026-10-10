# Jump rate limit drops presses shortly after landing

Area: movement
Where: `resolveImpactVelocity` at ground landing (physics_world.cpp ~1214), `k_shared_jump_min_interval_ns`

The 1400 ms jump interval exceeds the ~930 ms hang time, so a jump press within ~470 ms of landing from a single hop is dropped and a fast wall-to-wall chain can lose its second hop. The cause underneath: `resolveImpactVelocity` at the ground landing turns fall energy into 500 to 650 mm/s of horizontal speed per shallow landing. A charged jump, as the movement CSV describes, would remove the need for the limit. Done when the limit no longer eats legitimate presses.
