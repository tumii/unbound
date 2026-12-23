# Odd first ticks of a round that touches a solid

Area: physics
Where: `src/unbound/physics/touched_solids.cpp`

Rare cases of a round that touches a solid when its tick starts:
- The point (0.5, 0.4, 0.3) mm beside the centre, where a face is judged that the centre lies on, lies in the plane of some faces, for example those with normals (0, -0.6, 0.8) or (4, -5, 0) normalized; there the stand-in normal comes back. On a wall or an underside the round then gets no lift.
- A ball that exactly touches the edge of a step slides along the edge's tangent for that tick: at 40 m/s it ends 72 mm past the edge and 200 mm above it, while its velocity already points back.
- A touched hollow solid is left out of the sweep whole. Through a 2 m pipe with 300 mm walls (`ubd_tutorial`) a part would pass the far wall from about 77 m/s; parts leave at 69.4.
Done when each is gone or accepted by the developer.
