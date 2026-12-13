# `capsuleArcOverlap`'s Doxygen does not state its own hit rule and penetration

Area: simulation
Where: `src/unbound/physics/collision.hpp` (`capsuleArcOverlap` Doxygen)

- **Gap:** the arc's Doxygen never says when it returns true (axis closer than `radius` to the section) or what penetration it reports (`radius - distance` outside the section, `radius + depth` inside). Those rules are written only in `capsuleBendOverlap`'s Doxygen ("exactly capsuleArcOverlap's in-plane solve"), so a test of the arc pins its values from another function's contract.
- **Also undefined:** "distance to the section" for an in-plane point inside the section past a length end (see ISSUE 26-10-11-10), and on the pipe's own axis line, where the solve's fallback measures to the axis point (see ISSUE 26-12-11-63).

Done when the arc's Doxygen states its true condition and penetration rule, and the arc's tests pin them from that header.
