# Pipes and bends: join and mesh leftovers

Area: world / render
Where: src/unbound/world/map_compile_lib.cpp (`markJoinedPipeEnds`), src/unbound/render/structure_mesh.cpp (`addBend`, arc mesh), src/unbound/physics/collision.cpp (lip sampling)

Leftovers after sloped pipes, corners and bowls. Done when each is fixed, tested or decided.
- [ ] (a) A hand-placed bowl (`bend` with `bend_radius_mm` 0) joined at one end to a one-sided arc or corner cracks: `addBend` halves every bowl's section segments (right for a `bowl_ends` bowl closing a centred arc) while the partner tessellates the same range with the full count, a gap of about 3 mm at r 6 m, sweep 90°. Halve only for a half-turn bowl whose section reaches its axis; test a single-end bowl joined to a quarter-pipe. No shipped map has one.
- [ ] (b) The join rule ignores `edge`: a rounded-lip pipe joined to a straight-cut one shows a step with no outline.
- [ ] (c) Grid continuity depends on authoring direction: joins where both grids grow the same way carry no grid (documented), so a clockwise corner authored forward gets a grid jump unless its arcs are authored reversed.
- [ ] (d) A closed arc (sweep 2π) draws no end rings; bends do.
- [ ] (e) Rounded lips are sampled at 9 points in collision but are exact discs in containment, so the two can disagree at a lip boundary.
- [ ] (f) A sloped arc's footprint stays a flat quad (only its top z is raised).
