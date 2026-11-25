# Medium upper mains go dark 5-10 degrees forward of straight down

Area: animation
Where: src/unbound/animation/thruster_firing.hpp thrusterPodAllows

Take the medium's chest-frame exhaust as (0, sin a, -cos a). At a = 5 and 10 degrees, the `k_main_upper` pods fail the orb clause of `thrusterPodAllows` (`flameClearsOrb` from the slid centres) even though their clearance-table bit is set. At 0 degrees and from 15 degrees on they pass. So the upper mains go dark in a narrow band just forward of straight down. The jet-up-and-back scene does not reach the band (its exhaust is about (0, 0.60, -0.80) in the chest frame). Done when the band is closed, for example by the render plan's slide work giving those cells a slide, or is shown to be unreachable in play.
