# Steps of 149 mm that are only 250 mm deep throw a body back

Area: physics
Where: `src/unbound/physics/body_contacts.cpp` `resolveBodyContacts`, step (4)

74 to 100 of 150 bodies that walk, run or ski up such stairs are thrown back; at a depth of 400 mm none is. Cause not traced. Drivers: `probes/agent-path-coder`.
Done when they are climbed, or the developer calls such stairs too steep.
