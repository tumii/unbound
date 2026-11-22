# Hairline cracks along seams between coplanar structure faces

Area: render (structures)
Where: `src/unbound/render/structure_mesh.cpp` (`addBox`, `addWedge`)

Adjacent coplanar box tops or faces show a dotted dark line along their shared edge at grazing angles, which sparkles in motion: the `t2_dangerous_crossing` bridge deck where the end pieces meet the middle piece, and across `t1_scarabrae`'s keep lower wall. Likely a property of every coplanar box-to-box joint (separately meshed faces, unwelded T-junctions); the converters' splitting of pieces makes many more such joints.

Done when coplanar joints between structures show no crack at grazing angles in the scene viewer (e.g. welded or slightly overlapped faces, or merged coplanar pieces in the converters), checked in P-MAP-79 step 4.
