# Fix add-glow look issues at high glow levels

Area: render-3d
Where: bloom/glow passes

At glow 200 the shock burst is still a near-white disc that hides the suit (opt-in maximum, taste); halos turn crossing grid lines white where cyan meets yellow (competitive custom grid colours); flame and outlet cores clip to white at 200; the idle outlet halo is invisible beyond about 5 m. Unphotographed: the dash flame flash, the far part of a tracer trail (streak spheres start at alpha 0.1, may not cross the bloom threshold); hover mines stop glowing when they settle.
