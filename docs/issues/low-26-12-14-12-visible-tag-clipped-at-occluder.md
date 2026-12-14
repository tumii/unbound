# A visible enemy's tag is cut at an occluder edge while a remembered enemy's tag draws through it

Area: render-3d, hud
Where: the agent tag drawn for `src/unbound/visibility/knowledge.hpp` entries; the tag drawing itself is not yet located

In video 09 segment 12 (`c3a_pov` during the `x2` mark), the tag of the enemy the viewer currently sees ("Clear", health bar, bracket) is cut off exactly at the near wall's edge, while a few hundred ms later the same enemy, now only remembered, has its tag drawn through the wall (art critic, still `critic_seg12a_tagcrop.png`).
Done when a visible enemy's tag is never clipped by geometry that a remembered enemy's tag draws over, judged on a recapture of `c3a_pov`.
