# Attach hum stays silent when the heading turns against the run on a plumb wall

Area: audio/physics
Where: `src/unbound/physics/physics_world.hpp` `step()` step 12 (`attach_work_mm_s`); `src/unbound/physics/ski_field.hpp` `applySkiEdge`

`attach_work_mm_s` sums the edge hold's velocity change, the layer acceleration and the speed removed by wall and impact resolution. On a ski lock `applySkiEdge` is one-sided: it never reduces the along-heading component and only trims a lateral pointing down the face. Turning the view against the run on a locked plumb wall flips the lock line, so the edge hold changes nothing and the work stays 0 (30 locked ticks in a test run); only driving into the wall raises it. "Carving harder raises the hum" may therefore not hold for direction reversals.

Decide: whether a reversed carve should register as work (metric change, or edge-hold behaviour), or stay silent by design. Check against P-AUD-08.
