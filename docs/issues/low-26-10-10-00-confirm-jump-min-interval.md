# Decide: confirm the 800 ms minimum jump interval

Area: movement
Where: src/unbound/physics/suit.hpp:k_jump_min_interval

`k_jump_min_interval` is 800 ms. An earlier comment argued for 1400 ms (longer than a jump's hang time, so a held jump key cannot chain jumps before landing). Done when the developer confirms 800 ms (close this issue) or names another value (change the constant and the movement tests that pin jump spacing).
