# pinchDepth treats a zero gap to the next layer as a wall at any height

Area: physics
Where: `src/unbound/physics/physics_world.cpp` (`pinchDepth` calls around the step's lateral move), `src/unbound/physics/projectile.cpp` (`pinchDepth`)

`pinchDepth` takes the layer that bore the body at the start of the tick and reads the gap between that layer and the one above it at the destination column, whatever the body's height. Where the next layer lies on that one (gap 0), the column acts as a lateral wall for any body or round whose bearing layer is the lower one. On the tutorial map this stopped every suit walking from the tunnel onto the crater floor (layers 0 and 1 coincided at the tunnel end); the map now lowers layer 0 near the tunnel ends (`near_hole`) to avoid it. The remaining margin is small: a body or round crossing ~3 m in one tick (about 300 m/s) out of the end boxes would hit a false wall mid-air.

Done when a coincident upper layer does not block a body or round above it, with a test.
