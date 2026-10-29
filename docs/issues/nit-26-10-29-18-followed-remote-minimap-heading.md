# Minimap heading of a followed remote uses its velocity

Area: render, HUD
Where: `src/unbound/render/renderer3d_impl.cpp` (minimap heading override comment)

Following another agent, the minimap heading tick uses that agent's velocity heading, and the comment says a followed remote has no view yaw on the wire; the view yaw is replicated now. Done when a followed remote's heading uses its replicated view yaw and the comment is corrected.
