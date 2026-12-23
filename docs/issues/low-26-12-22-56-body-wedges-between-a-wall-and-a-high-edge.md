# A falling body wedges between a wall and a wall edge

Area: physics
Where: `src/unbound/physics/body_contacts.cpp` `resolveBodyContacts`, step (4)

An edge whose top is more than 150 mm above the feet holds only sideways, and as a touched solid it is left out of the sweep. A body that falls between it and a wall sinks in beside it: up to 78 mm deep for 10 ticks (`raindance_t1`, ski, case 292 of the trial in `probes/agent-path-coder`).
Done when such a body comes to rest on the edge and the wall, or slides out, without entering either.
