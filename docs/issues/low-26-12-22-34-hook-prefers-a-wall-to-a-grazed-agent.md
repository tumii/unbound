# A wall can beat an agent the hook grazes first

Area: physics
Where: `src/unbound/physics/grapple.cpp` (`grappleCast`, `searchSegment` through `sweptSphereCapsuleOverlap`)

The hook takes the nearest of the solids, agents and flags on its path. A solid's distance is exact, an agent's or flag's comes from a sampled sweep and is late by up to one sample step, so a solid just behind the front of an agent can win.

- **Size:** in flight the agent's hit is late by up to about 160 mm for a light suit and 267 mm for a medium or heavy one. At any speed the bound is half the combined radius of hook and body: 175, 275 and 375 mm (light, medium, heavy), 275 mm for a flag.
- **Not head-on:** in front of a wall it cannot happen on a head-on hit, since the hook needs at least 250, 450 or 650 mm from the agent to the wall behind it.
- **Where it happens:** on a grazing hit, more than about 45 to 60 degrees off the wall's normal, in a strip a few cm wide beside the agent, or at the feet of an agent who stands on a structure. The hook then takes the wall.
- **Compared with sampled solids:** the window is at most 25 mm wider than when solids are sampled too.
- **Also:** an agent grazed by about a centimetre or less between two samples can be missed altogether.

Done when agents and flags are met by an exact sweep, as solids are; the place to consider it is the work that moves the agents' own sweep onto the exact first-hit query. With a test where the hook grazes an agent close to a wall and takes the agent.
