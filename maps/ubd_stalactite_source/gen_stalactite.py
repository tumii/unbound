#!/usr/bin/env python3
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

"""Generates the Stalactite maps ubd_stalactite (900 m) and ubd_stalactite_s (600 m): a one- and
two-flag cave under a stalactite ceiling. Each base's flag stands high on an overhang over a sheer
cliff, gangways run along the wall behind it, and three ways lead down to a round central plateau
(a broad ramp, a serpentine path down the cliff with a spur, and a
steep chute at the end of the east gangway). The gangways' drop-off edge wanders and the wall below
it falls in spurs and gullies with two rock bands per half. A giant stalactite hangs over the
plateau's pool; a ring of lying stones edges the plateau's rim between six trilithon gates, one
per way, with a few walk-through gaps. A wedge of the cave wall behind each bastion points at its
flag. The lower floor is a field of rough ridges with bowls between them. Crystals line the base
walls in team colour and the central spiral of stalactites and the plateau cliff in MERC red.

Frame: x east, y north, metres unless a name ends in _MM, origin at the map centre. Everything is
described for the south half; the north half is its 180-degree point image P(x, y) = (-x, -y).
Every number of the Contract and Construction below that is a position, extent or height of the
map is a field of Layout; stalactite_layout() holds the values quoted here, stalactite_s_layout() those
of ubd_stalactite_s.

Contract (what the map test may pin):
- Extent 900 m x 900 m centred on (0, 0), 1 m cells, three layers: 0 floor, 1 ceiling, 2 roof
  (flat 400 m; ceiling to roof is solid rock).
  Team 1 south. The whole map is 180-degree point-symmetric about (0, 0): heights of all layers
  at (x, y) and (-x, -y) are equal; every structure, objective, spawn zone and feature (crystal,
  rock or cliff) has its image (team 1 <-> team 2, CORE <-> DEEP crystal colour, MERC unchanged; a
  rock or cliff feature's image has the same look, block count and block kinds, block centres at
  (-x, -y, z)); the team-0 flag stand at (0, 0) is its own image.
- Modes: one_flag and two_flag.
- Layer keys: spawn layer 0 (the floor) and overview layer 0 (the floor).
- Rock = the terrain layers and the overhang boxes (crystal blocks excluded).
- Closure: at every grid sample outside the cave outline (|x|, |y| <= 430 m, corner radius 50 m)
  floor equals ceiling; at every grid sample more than one cell inside it the ceiling is at least
  2 m above the floor.
- Flag stands: team 1 (0, -356 m, 280 m), team 2 (0, 356 m, 280 m), each on an overhang box whose
  top is at 280 m and reaches 4 m past the flag toward the centre; the floor directly below the
  box's lip is more than 100 m lower.
  Team 0 (one_flag): (0, 0, 102 m), on the pool floor under the giant stalactite's tip; the
  ceiling above it is 6 m +- 0.1 m higher (3 m over the 3 m flag pole's top).
- Gangway (level I) floor 275 m: along the gangway centrelines (west y = -425 m from x = -56 to
  -325 m; east y = -425 m from x = 150 to 380 m, x = 425 m from y = -380 to -45 m, y = 0 from
  x = 380 to 289 m; and images) the floor is 275 m +- 0.05 m at every metre.
- Gangway lip: the flat 275 m band reaches 5 + tau e m from the centreline into the cave, with e in
  [0, 10] m and tau in [0, 1] the clearance taper (Construction), so the band is 5 m wide where
  another way runs close below and up to 15 m elsewhere.
- Gangway wall: below the lip the floor falls at alpha in [66, 72] degrees with a spur offset W in
  [0, 20] m. Against a plain 72 degree face from a 5 m band the floor only rises, never falls.
- Cliffs: 4 cliff features (2 per half), z_mm [170, 205] m, half_width 4.5 m, each lying in the
  wall below a gangway; the floor at each point is within [170, 205] m. A band's top dies into
  the wall: along its back face (the edge 4.5 m toward the gangway from the line through its
  points) the floor is at least 204.5 m, so no slot lies behind it; along its front face the floor
  is at least 170 m, so it does not float. Its colour is the floor's faded tone at 197.5 m.
- Ring: lying capsule stones (rock features of one capsule tilted 90 degrees), axes horizontal at
  105.7 m, radius 0.75 to 1.25 m (an arc's first and last stone 0.75 to 1.05 m), axis midpoints
  within [R(theta) - 4.5, R(theta) - 1.5] m of the centre (R the plateau radius of Construction).
  Consecutive stones on an arc are either closed, 0.05 to 0.55 m apart in plan (the distance of
  their axes less both radii; narrower than the lightest suit's 0.6 m), or walk-through, 1.8 to
  3.7 m apart (wider than the heavy suit's 1.4 m). Exactly 8 joints of the whole ring are
  walk-through, 4 per half, at least one on every arc. No stone axis midpoint lies within
  O / 2 + 4 m of a gate's axis line on the gate's side of the centre (O the gate's opening). The
  stone count is even. The ring is closed on foot for every suit except at the gates and the
  walk-through joints: the axes are
  0.7 m over the 105 m plateau, at or above the lower hemisphere centre of every suit standing on
  it (light 0.3, medium 0.5, heavy 0.7 m), so no stone surface a walking suit meets faces upward;
  every stone's underside is 0.05 to 0.55 m under the plateau and its top 1.45 to 1.95 m over it;
  and the first and the last stone of an arc lie 0.05 to 0.4 m in plan from the rounded footprint
  of the gate upright they end at (the distance of the stone's axis to that footprint less its
  radius), narrower than any suit and never overlapping the upright.
- Gates: 6 rock features of 18 blocks: per upright two crossed boxes and four corner frustums (a
  4 x 3.5 m footprint with corners rounded at 0.58 m), then the lintel as two crossed boxes and
  four edge capsules (3 m tall, long edges rounded at 0.5 m); at theta -150 (ramp), -90
  (spur), 0 degrees (chute) and images. The opening between the uprights' inner faces is 29 / 20 /
  19 m. Each upright's top and the lintel's bottom are at 119 m, 14 m clear above the 105 m
  plateau; the lintel top is at 122 m and the ceiling is at least 5 m above every gate block's
  top.
- Features, in order: the 66 crystal features, then the south ring stones (arc chute image ->
  ramp, ramp -> spur, spur -> chute, each in increasing theta), the south gates (ramp, spur,
  chute), the south cliffs (west, east), the south wedge, then their images in the same order;
  each rock and cliff feature's seed is its index.
- Ceiling: every grid sample within 150 m of (0, 0) is lower than the ceiling above each base flag
  (the ceiling bulges down toward the middle); the ceiling above each flag is 29.5 to 31 m above it.
- Plateau headroom: at every grid sample with 30 m < r <= 109 m the ceiling is at least 25 m above
  the floor.
- Sight lines (terrain only: floor, ceiling and the overhang boxes taken as the rectangles |x| <= 31 m,
  352 m <= |y| <= 370 m, z in [268, 280] m). Ground g = the floor by the two-triangle rule, at least
  280 m inside a box rectangle. A segment a -> b is clear when none of its points k/n, k = 1..n-1,
  n = floor(|b - a| in m), has z >= ceiling, z <= floor, or lies inside a box. Lattice of a rectangle:
  nx = max(1, floor(width / 12 m)) columns at x0 + (i + 0.5) width / nx, the same in y. Team-1 spawn
  points: the lattices of the AABBs of its three spawn zones (67); bastion points: the lattice of
  [-56, 40] x [-430, -365] m (40); flag point (0, -356 m); team 2's are the images. Eye: g + 2 m;
  a target point's body: g + 1 m and g + 2 m; the flag: 280.5, 281.5 and 283 m. A pair is visible
  when the eye sees any one of the target's points. Of the 4428 pairs (team-1 spawn, bastion and
  flag points) x (team-2 bastion points and flag) at most 1 % are visible; of the 4489 pairs
  (team-1 spawn points) x (team-2 spawn points) at most 25 % are visible.
- Level III: the lowest floor sample inside the outline lies in [25, 28.5] m (gangway minus it is
  about 250 m). Plateau (level II): floor 105 m +- 0.05 m at every sample with 30 m < r <= 109 m.
  Pool: the floor at (0, 0) is 102 m +- 0.05 m and rises monotonically to 105 m at r = 30 m.
- Giant stalactite: the ceiling at (0, 0) is 108 m +- 0.05 m (3 m over the pool surface) and
  rises monotonically along every ray from (0, 0) out to r = 95 m.
- Ways to the plateau (south; north are images): ramp as in Construction, from the west
  gangway's end (-325, -425) in one right-hand turn to A8 (-93.53, -54.00) on the ray at
  -150 degrees; chute (289, 0) -> (102, 0), floor 105 m for x <= 117;
  serpentine block x in [40, 150], y in [-373, -309] whose 8 strips (strip i: y in
  [-373 + 8 i, -365 + 8 i)) descend from 280 m to 125 m, strip 0 eastward, then alternating, each
  joined straight across each landing at its end x (x in [140, 150] after an even strip, [40, 50]
  after an odd one); strip 7 joins the spur at (45, -313); spur (45, -313) -> (0, -123) ->
  (0, -98). Along each way's walked line (path
  centrelines; serpentine strip centres y = -369 + 8 i over x in [40, 150] in walk order, then
  the spur) the slope
  between consecutive 1 m samples stays below 60 degrees (walkable, so the line has no step), the
  ceiling stays at least 25 m above the floor, and the line runs from level I (floor >= 274.95 m)
  to the plateau (105 m +- 0.05 m). The chute is the steepest way: its largest slope between
  consecutive 1 m samples on the walked line exceeds every other way's (it is about 45.5 degrees).
- Wedge: two rock features of one box block each. South: centre (0, -430 000 mm), plan half
  extents 3536 x 3536 mm, yaw 45 degrees, bottom at 274 m, so its plan apex lies at (0, -425 m)
  +- 0.01 m and points at the team-1 flag; its top is above the ceiling at every grid sample
  inside its footprint and inside the cave outline. North: the point image (yaw -135 degrees).
  No spawn zone contains a point within 2 m of either wedge footprint.
- Back slope: for every y in [-360, -315] m (the ramp's north leg) and the image, the floor along
  x from -397.5 to -429 m never falls by more than 0.01 m from one 1 m step to the next, and the
  floor at x = -420 m is 14 to 27 m above the floor at x = -385 m.
- Crystals: 66 crystal features, 4 capsule blocks each. Every block's centre lies outside rock
  and within 1.5 x its radius of rock. Fill colours: every feature's fill rgb is the effect
  colour of team 1, team 2 or MERC; 21 features each for team 1 and team 2, 24 MERC; team 1's
  lie in y < 0, team 2's in y > 0.
- Spawn zones: three per team with z span [270 m, 285 m], every zone inside its own half. Team 1's
  bastion zone is the notched polygon (-54, -428), (-7, -428), (-7, -421), (7, -421), (7, -428),
  (38, -428), (38, -376), (-54, -376) m, clear of the wedge; its west strip spans x -310 to -56 m,
  y -428 to -422 m.

Construction (S(t) = 3 t^2 - 2 t^3 with t clamped to [0, 1]; heights quantised to 10 mm steps):
- Floor, in order: III bowls (on a jittered 90 m seed lattice, with d1, d2 the distances to the
  nearest and second-nearest seed and s = (d1 + d2) / 2: 25 + BOWL_C f d1^2 / s, BOWL_C =
  tan(50 deg) / 2, f = 1 + 0.15 (V(x/40, y/40) + V(-x/40, -y/40) - 1) a point-symmetric value-noise
  factor in [0.85, 1.15]; concave bowls 25 m deep at each seed, meeting in sharp ridges); the plateau (105 m
  inside R(theta) = 0.9 (125 + 4 cos(2 theta + 0.5) + 2.5 cos(4 theta + 1.1)), 109.4 to
  118.4 m, a smoothstep cliff 85 m down over 30 m outside it); the pool (a 3 m deep cosine dish of radius 30 m, overriding); the
  paths (a top band within w of the centreline at its nearest point's height plus bank, and flanks
  falling at angle alpha from the whole path: the maximum over every segment's band rectangle and
  the two round ends, so flanks stay continuous where a path bends back on itself; inside the band
  only sources more than 50 m of arclength away count; the larger of band and flank wins; chute
  w 7.5, 80 deg; ramp w 12.5, 75 deg; spur w 8, 55 deg; gangways 275 m with the shape below);
  the serpentine block (strip heights, sides falling at 80 deg); the bastion (the flag terrace,
  275 m at the gangway rising to 280 m, sides at 85 deg) with a 279 m patch under the overhang box.
  Outside the cave outline the floor takes the ceiling's pixel. The chute's vertices are x = 289,
  284, 270, 250, 137, 117, 102 at y = 0: 275 m for x >= 284, 105 m for x <= 117, linear between
  (steepest 45.5 degrees); bank 0 for x >= 270, rising to 3 m at 250, 3 m to 137, falling to 0 at
  117.
- Ramp: from (-325, -425) heading west, arc 1 about (-325, -365), radius 60 m, turns to heading
  north at (-385, -365); a straight north along x = -385 to S2 (-385, -308.88); arc 2, the radius
  150 m fillet about (-235, -308.88), turns onto the arrival line at (-310.0, -178.98); the arrival
  line, heading 30 degrees along the ray at -150 degrees, runs to A7 = 135 (cos -150, sin -150) =
  (-116.91, -67.50) and on to A8 = 108 (cos -150, sin -150) = (-93.53, -54.00). Every part is
  sampled at steps of 1 m or less; the heading only turns right (about -149.5 degrees in all).
  Profile: 275 m for the first RAMP_FLAT_M = 6 m of arclength, then linear in arclength to 105 m
  at A7 (530.4 m, about 18 degrees), 105 m on to A8.
- Back slope, on the ramp's outer (left) side: at every south sample inside the outline with x in
  [-430, -280] and y in [-430, -150] whose nearest ramp segment foot lies strictly between the
  ramp's ends, which is on the left of the ramp and more than w = 12.5 m from the centreline
  (rd = lateral - 12.5 > 0), the floor is raised to at least z_P + tau_b tan(beta) max(0, rd - W),
  z_P the ramp's height at the foot, s its arclength there. beta(s) = 38 + 12 N1(s / 30, 101)
  degrees; W(s, rd) = 4 V_103(s / 20, rd / 15) S(rd / 10) m; tau_b(s) = clamp((50 - g) / 15, 0, 1)
  with g the outline distance (negative outside it) of the band-edge point foot + 12.5 n_left. So
  the wall behind the ramp rises raggedly at 38 to 50 degrees where the ramp runs within 35 m of
  the outline and fades out where it leaves the wall; dW / drd <= 4 (1.5 / 15 + 1.5 / 10) = 1, so
  the slope never falls outward.
- Gangway shape, for gangway k (0 west, 1 east; an image uses its source's k and arclength) at
  arclength s from the centreline's first vertex, q(s) the centreline point, rd a sample's distance
  outside the lip. N1(u, salt) = h(i, 0, salt) + (h(i + 1, 0, salt) - h(i, 0, salt)) S(u - i),
  i = floor(u), is 1D value noise in [0, 1]; V_k is the 2D value noise of salt 81 + k.
  Taper: K = the walked-line samples P, 1 m apart, of ramp, chute, spur and the serpentine strips,
  south and images, each with its profile height z_P and half-width w_P (12.5, 7.5, 8, 4 m);
  cap(s) = min over K of [|q(s) - P| - w_P - (275.5 - z_P) / tan(66 deg)] - 5;
  tau(s) = clamp(cap(s) / 30, 0, 1), computed at every metre of s and linear between.
  Lip half-width w(s) = 5 + tau(s) e(s), e(s) = 10 (0.5 N1(s / 60, 41 + k) + 0.3 N1(s / 22, 51 + k)
  + 0.2 N1(s / 8, 61 + k)): the flat top band is every sample within w(s) of its nearest centreline
  point; in the flank a segment's band rectangle is w wide at the sample's foot on the segment and
  an end disc w at that end.
  Wall angle alpha(s) = 72 - 6 tau(s) N1(s / 236, 71 + k) degrees.
  Spur offset W(s, rd) = 20 tau(s) V_k(s / 118, rd / 90) S(rd / 80).
  A source at (s, rd) offers 275 - tan(alpha(s)) max(0, rd - W(s, rd)); the maximum over sources and
  the 50 m rule are the paths'. rd - W grows with rd, so the wall has no ledge or counter-slope of
  its own. The way mask reaches w(s) + 2 m.
- Cliffs: on the west gangway at s = 10, 17, 24, 31 m (inward normal n = (0, 1); the stretch of
  wall between the bastion and the ramp head's flank) and on the east gangway at s = s0 - 28,
  s0 - 20, s0, s0 + 20, s0 + 28 m, s0 = 230 + 45 pi / 2 + 160 (the x = 425 leg, n = (-1, 0)), and
  images. For each s: u_b = the smallest u >= 5 m in 0.25 m steps with the quantised floor at
  q(s) + u n at most 208 m (3 m over the band's top); the point is q(s) + (u_b + 4.5) n, the first
  and the last point 2 m less far so the band's ends turn into the wall. The feature is the cliff
  form over the points with half_width_mm 4500 and z_mm [170000, 205000]: the back face follows
  the wall's 208 m contour, the 205 m top is a ledge that meets the wall, and the downhill face
  stands over the wall below. Fill colour: the floor layer's fill mixed toward its fade colour by
  (197.5 - 80) / (260 - 80), the wall's tone midway up the shown face.
- Ring: the curve C(theta) = (R(theta) - 3) (cos theta, sin theta), its arclength sigma summed
  over 0.05 degree chords. A gate at theta_j with tangent t_j = (-sin theta_j, cos theta_j) and
  opening O_j = 2 w_way + 4 (ramp 29, spur 20, chute 19 m) has an upright either side; the ring's
  edge at an upright is the angle where |C . t_j| = O_j / 2 + 4 + 1.15 m, 1.15 m outside the
  upright's outer face, and its end point E there is C with its offset from G along the gate's
  axis (cos theta_j, sin theta_j) clamped to +- (1.75 - 0.58) m, the flat part of the upright's
  depth, so E faces the upright's flat outer face, never a rounded corner, also where the curve bends past the upright's inner face. The south half
  fills the three arcs between edges, in increasing theta: chute image (-180 deg) -> ramp, ramp ->
  spur, spur -> chute. Stone i (from 0) of arc a: radius r_i = 0.75 + 0.50 h(i, a, 91) (the arc's
  first and last stone 0.75 + 0.30 h(i, a, 91)), nominal axis length L_i = 2 + 3 h(i, a, 93),
  closed gap after it g_i = 0.10 + 0.30 h(i, a, 94). An arc of ring length A has n_wide =
  max(1, floor(A / 60 m)) walk-through joints of 2.0 + 1.5 h(j, a, 96) m; walk-through joint k
  sits after stone min(n - 2, floor((k + 0.2 + 0.6 h(k, a, 97)) (n - 1) / n_wide)), one per
  stratum, and every other joint j is g_j. The arc takes the largest count n with sum(L_i) + sum
  over the first n - 1 joints of (r_i + g_i + r_(i+1)) <= A, then scales every L_i by f >= 1 so
  that the sum equals A. Stone i's axis starts at sigma_i (sigma_0 the arc's first edge,
  sigma_(i+1) = sigma_i + f L_i + r_i + g_i + r_(i+1)) and is the chord between the points at
  sigma_i and sigma_i + f L_i, each C moved radially by the wave J(sigma) = 1.0 (2 N1(sigma / 15,
  95) - 1) S(min(sigma - sigma_a, sigma_b - sigma) / 6) m (sigma_a, sigma_b the arc's edges), at
  105.7 m, except that the first stone starts at its edge's E and the last ends at its edge's E,
  where J is 0: a capsule at the chord's midpoint with half_length half the chord, tilt 90 degrees
  toward the chord's heading. So the stones are sunk 0.05 to 0.55 m into the plateau and stand
  1.45 to 1.95 m above it, and an end stone's cap is
  1.15 m less its radius (0.1 to 0.4 m) from its upright's outer face.
- Gates: centre G = C(theta_j), yaw theta_j + 90 degrees. Uprights at G +- (O_j / 2 + 2) t_j,
  z 111.5 m, extents (2, 1.75, 7.5) m (4 m along t_j, 3.5 m deep, 104 to 119 m, 1 m sunk), each
  box A (half 2, 1.17, 7.5), box B (half 1.42, 1.75, 7.5) and four frustums of radius 0.58 m (the
  mortar rule min(2, 1.75) / 3, rounded down to 5 mm), half height 7.5 m, at local (+-1.42, +-1.17).
  Lintel at G, z 120.5 m, extents (O_j / 2 + 4, 1.75, 1.5) m (119 to 122 m, out to both uprights'
  outer faces): box A (half L, 1.75, 1.0), box B (half L, 1.25, 1.5) and four capsules of radius
  0.5 m (min(1.75, 1.5) / 3) and half length L - 0.5 lying along the yaw at local y +-1.25,
  z 120.5 +- 1.0. Images: centres (-x, -y), yaw and tilt heading + 180 degrees.
- Wedge: one box at (0, -430) m, half extents 3.536 m in plan, yaw 45 degrees, apex at (0, -425) m,
  bottom 274 m, top the highest ceiling sample with |x| + |y + 430| <= 5.5 m and y >= -431 m,
  rounded up to 0.1 m, plus 0.5 m; fill the ceiling layer's colour at the box's mid height (its
  fill mixed toward its fade colour from 280 to 360 m), the wall's tone. It follows the cliffs in the
  feature order.
- Ceiling base cb = max(shape, vault), mirrored to exact point symmetry. shape = 310 - 60 S((340 -
  rho_e) / 190) + weight noise, rho_e = hypot(0.8 x, y): 310 m out from rho_e = 340 m, bulging 60 m
  down toward the middle (widened along x). noise = 6 cos(2 pi x / 130) cos(2 pi y / 110) + 3 cos(2 pi
  x / 42) cos(2 pi y / 50); weight = S((d_flag - 25) / 30) S((r - 95) / 30), so the noise fades out
  near the base flags and under the giant. vault = max over the samples s inside the outline of
  floor(s) + clearance(s) - tan(60 deg) dist(x, s), a two-pass 8-neighbour chamfer dilation, so
  the ceiling lifts into vaults over the ways and cb keeps every clearance below.
  Clearance: 5 m over the pool, 25 m over the ways, the bastion, the serpentine block and the
  plateau, 15 m elsewhere.
- Ceiling: cb less the deepest stalactite at each sample; a stalactite of radius R, exponent p and
  length L is L (1 - (d / R)^(1 / p)) deep at distance d from its axis. The giant (R 95 m, p 1.6,
  L = cb(0, 0) - 108, unclamped), six spiral-arm stalactites, five corner-cluster stalactites,
  medium stalactites and a minor stalactite per 22 m cell for the south half, plus images.
  Mediums: one candidate per 60 m cell (radius 4 to 12 m, p 1.3, length 0.225 to 0.5 of the room
  cb - floor - clearance at its axis), skipped when its footprint reaches within 2 m of y = 0, its
  axis lies outside the outline shrunk by its radius, within 30 m + R of a flag stand, or within
  R_other + R + 4 m of the axis of a big (giant, arm or cluster) stalactite or an earlier medium
  (or their images). A minor is skipped when its axis lies outside the outline shrunk by 15 m,
  within 20 m of a flag stand, or within R_big + R_minor + 4 m of a big or medium stalactite's
  axis. So every medium and minor footprint stays 4 m clear of every bigger one's, and the giant's
  ceiling rises monotonically out to its radius (cb is flat there).
  Every other length is clamped against cb so the ceiling keeps the clearance.
- Roof: layer 2 is flat at 400 m (above the highest ceiling), closing the cave; the
  ceiling-to-roof slab is solid rock.
- Crystals: veins of 4 capsules placed on the quantised, triangle-interpolated surface by a
  horizontal ray march, centres 0.3 x radius out from the rock. The giant's three flank crystals
  start at 108 + {0.733, 0.469, 0.218} L; arm and cluster crystals start 0.45 L above the tip
  cb - L at the axis.

The generator exits 1 without writing either map when a guard of either layout fails: the layer order (floor above ceiling at
a sample, or ceiling above roof), a height outside the 16-bit range, a ramp step steeper than 20 degrees, a crystal
block whose host surface is not found within 60 m of its start, or the bowl guard (on every second
sample inside the outline where the floor is the bowl field and not within 4 m of a crease,
d2 - d1 > 4 m: slope at most 60 degrees, and the field 1 m toward the nearest seed never more than
0.05 m higher), or the sight-line guard (the Contract's sight-line bounds: at most 1 % of the
bastion pairs and 25 % of the spawn pairs visible), or the walked-line guard (at every south
walked-line sample of ramp, chute, spur and the serpentine strips the float floor, bilinear
between grid samples, is within 0.05 m of the way's profile height; a path sample within 1 m of
the serpentine block is left out, since the block is written over the paths), or the ring guard
(every arc holds at least one stone, f >= 1, every consecutive gap, the plan distance of the
two axes less both radii, lies in [0.05, 0.55] m for a closed joint and in [1.8, 3.7] m for a
walk-through joint, every arc's end stone is 0.05 to 0.4 m in plan from
its gate upright, the axis height is at least 105.7 m, and every stone's underside is at least
0.05 m under the 105 m plateau), or the cliff guard (the quantised floor sampled every metre
along each band segment's back edge and on the arc within 45 degrees behind each end point is at
least 204.5 m, the band's top less 0.5 m, and the same samples on the front side are at least
170 m, the band's bottom). It prints one summary line per layout, prefixed with the map name:
ubd_stalactite: minors N, mediums M, crystals 66, min_clearance_path_m X, los_bastion_pct A,
los_spawn_pct B, bowl_slope_max_deg S, ring_stones R, lip_tau_mean T
(R counts the stones of both halves; T is the mean of tau over both gangways' 1 m samples).

Contract of ubd_stalactite_s (stalactite_s_layout()):
Every Contract item above holds for ubd_stalactite_s with the replacements of this table (900 m ->
600 m); items not listed are the same. The Construction is the same with the stalactite_s_layout()
values.

| item | ubd_stalactite | ubd_stalactite_s |
|---|---|---|
| map file | maps/ubd_stalactite.map.ubd | maps/ubd_stalactite_s.map.ubd |
| extent, roof | 900 m, 400 m | 600 m, 300 m |
| outline half, corner radius | 430, 50 | 290, 35 |
| flags (y, z) | ±356, 280 | ±237, 186.67 |
| floor under the overhang lip (4 m past the flag) below | 180 m | 86.67 m |
| "ceiling lower than over the flags" radius | 150 m | 100 m |
| plateau radius factor and range of R(theta) | 0.9, 109.4–118.4 m | 0.6, about 72.9–78.9 m |
| plateau band (pool_r < r ≤), plateau z, pool floor, ceiling at centre | 30–109, 105, 102, 108 | 20–72, 70, 67, 73 |
| giant monotone out to | 95 m | 63 m |
| gangway z; legs | 275; (-56,-425)→(-325,-425), (150,-425)→(380,-425), (425,-380)→(425,-45), (380,0)→(289,0) | 183.33; (-37,-285)→(-217,-285), (100,-285)→(255,-285), (285,-255)→(285,-30), (255,0)→(194,0) |
| lowest floor inside the outline; gangway minus it | [25, 28.5]; about 250 m | [16.6, 20]; about 165 m |
| ramp | (-325,-425); arc 1 about (-325,-365) r 60; north to (-385,-308.88); arc 2 about (-235,-308.88) r 150 to (-310.0,-178.98); ray -150°, A7 r 135, A8 r 108 | (-217,-285); arc 1 about (-217,-245) r 40; north to (-257,-243.63); arc 2 about (-197,-243.63) r 60 to (-235.57,-197.66); ray -140°, A7 r 90, A8 r 72 |
| chute | (289,0)→(102,0); plateau for x ≤ 117 | (194,0)→(63,0); plateau for x ≤ 78 |
| serpentine | x [40,150], y [-373,-309], 8 strips, 280→125, landings x [140,150] / [40,50] | x [27,100], y [-249,-201], 6 strips, 186.67→83.33, landings x [90,100] / [27,37] |
| spur | (45,-313)→(0,-123)→(0,-98) | (32,-205)→(0,-82)→(0,-65.33) |
| level I bound on the walked line | ≥ 274.95 | ≥ 183.28 |
| ring axis z; ring stones ≥; walk-through joints (per half) | 105.7; 60; 8 (4) | 70.7; 40; 6 (3) |
| gates; upright top / lintel bottom; lintel top | -150, -90, 0; 119; 122 | -140, -90, 0; 84; 87 |
| cliffs z; back-face floor ≥ | [170, 205]; 204.5 | [113.33, 136.67]; 136.17 |
| wedge centre, apex, bottom | (0,-430), (0,-425), 274 | (0,-290), (0,-285), 182.33 |
| sight-line ground inside a box rectangle at least; flag points' heights | 280 m; 280.5, 281.5, 283 m | 186.67 m; 187.17, 188.17, 189.67 m |
| sight-line boxes | abs(x) ≤ 31, 352 ≤ abs(y) ≤ 370, z [268, 280] | abs(x) ≤ 21, 233 ≤ abs(y) ≤ 251, z [174.67, 186.67] |
| bastion lattice rect; flag point | [-56,40]×[-430,-365]; (0,-356) | [-37,27]×[-290,-246]; (0,-237) |
| spawn zones: z span; notch; west strip; east strip | [270,285]; (-54,-428)…(38,-376) as in the docstring; x -310..-56; x 152..370, y -428..-422 | [178.33,191.67]; (-35,-288), (-7,-288), (-7,-281), (7,-281), (7,-288), (25,-288), (25,-257), (-35,-257); x -207..-37; x 102..247, y -288..-282 |
| lattice points per team (spawn; bastion) | 67; 40 | 36; 15 |
| pairs (bastion; spawn) | 4428; 4489 | 832; 1296 |
| back slope rows y; x walk; rise x pair; rise band | [-360,-315]; -397.5 → -429; -420 minus -385; [14, 27] | [-245,-244]; -269.5 → -291; -280 minus -257; [5, 12.6] |
| bay point (lowest within 20 m < 35 m); beside-chute point (< 35 m) | (-218,-245); (-397,-120) | (-145.33,-163.33); (-264.67,-80) |

Outputs: next to this script ubd_stalactite.json, ubd_stalactite_layer0.png (floor),
ubd_stalactite_layer1.png (ceiling) and ubd_stalactite_layer2.png (roof); in the sibling directory
ubd_stalactite_s_source the same four files named ubd_stalactite_s*. Run from anywhere; it writes or
checks both maps:
python3 maps/ubd_stalactite_source/gen_stalactite.py [--check]
--check regenerates into memory and exits 1 naming the first output that differs from the file
on disk.
"""
import array
import dataclasses
import json
import math
import os
import sys
import zlib
import struct

Z_STEP_MM = 10
# ISSUE 26-12-06-31 the ramp foot and back-slope edges stair-step on the 1 m grid
TAN_RAMP = math.tan(math.radians(20.0))

CORE = [0.2078, 0.7137, 0.6431, 1.0]
DEEP = [0.9490, 0.7569, 0.3059, 1.0]
MERC = [0.7216, 0.1294, 0.1961, 1.0]


@dataclasses.dataclass(frozen=True)
class Layout:
    """Every map-specific position (m, map frame), extent, height (m) and extent-tied count of a
    Stalactite map; element sizes and shape rules stay module constants. Rectangles are
    (x0, x1, y0, y1); vertex lists are tuples. Values that follow from others are properties.
    Meanings that the name alone does not carry:
    - arm_rho, arm_deg, arm_r, arm_l: (value of arm 0, step per arm) of the spiral-arm stalactites'
      axis radius from the centre (m), axis angle (degrees), stalactite radius (m) and length (m).
    - crystal_serp: (x, z) of the crystal veins on the wall below the serpentine at y = crystal_serp_y.
    - gates: (angle of the gate's centre on the ring in degrees, half-width of the way it opens on in m)
      for the ramp, spur and chute gates.
    - cliff_sites: (gangway path name, arclengths s along its centreline in m, inward normal (nx, ny)).
    - stalactite_outline: (half extent, corner radius) in m of the outline that medium and minor
      stalactite axes must lie in (a medium's shrunk by its radius).
    - medium_cells, minor_cells: (columns, rows) of the medium and minor candidate lattices.
    - spur_plan: the spur's plan vertices; its first lies on serp_bottom_z, the others on plateau_z.
    - box_top_inset: the overhang box's top inset at its edge toward the centre; negative, so the top
      reaches that far past the box's base toward the centre."""
    name: str
    out_dir: str
    n: int
    half: int
    outline_half: float
    outline_corner_r: float
    flag_y: float
    flag_z: float
    roof_z: float
    gangway_z: float
    plateau_z: float
    pool_z: float
    pool_r: float
    plateau_scale: float
    plateau_r0: float
    plateau_box_r: float
    plateau_cliff_drop: float
    plateau_cliff_run: float
    reach_floor_z: float
    bowl_z: float
    west_gangway: tuple
    east_gangway_x0: float
    east_gangway_x: float
    east_corner_r: float
    chute_xs: tuple
    ramp_arrive_deg: float
    ramp_reach_r: float
    ramp_end_r: float
    ramp_r1: float
    ramp_x: float
    ramp_r2: float
    spur_plan: tuple
    serp_x: tuple
    serp_y: tuple
    serp_strips: int
    serp_top_z: float
    serp_bottom_z: float
    bastion_main: tuple
    bastion_east: tuple
    bastion_rise_y: float
    bastion_rise_m: float
    patch_y: tuple
    back_slope_box: tuple
    bowl_n: int
    giant_tip_z: float
    giant_r: float
    arm_count: int
    arm_rho: tuple
    arm_deg: tuple
    arm_r: tuple
    arm_l: tuple
    clusters: tuple
    cluster_l: float
    medium_cells: tuple
    minor_cells: tuple
    stalactite_outline: tuple
    medium_flag_m: float
    minor_flag_m: float
    ceil_z: float
    ceil_bulge: float
    ceil_rho_out: float
    ceil_rho_run: float
    ceil_aspect: float
    crystal_wall_xs: tuple
    crystal_wall_y: float
    crystal_east_ys: tuple
    crystal_east_x: float
    crystal_high_z: float
    crystal_serp: tuple
    crystal_serp_y: float
    crystal_cliff_phis_deg: tuple
    crystal_cliff_out: float
    crystal_cliff_z: float
    gates: tuple
    cliff_z: tuple
    cliff_sites: tuple
    wedge_y: float
    wedge_bottom_z: float
    floor_fade_m: tuple
    ceil_fade_m: tuple
    box_center: tuple
    box_half: tuple
    box_top_inset: float
    spawn_strips: tuple
    spawn_notch: tuple
    spawn_z: tuple

    @property
    def mid(self):
        """The row and column index of y = 0 and x = 0."""
        return self.half

    @property
    def outline_corner_c(self):
        """The outline's corner centres lie at (+-c, +-c)."""
        return self.outline_half - self.outline_corner_r

    @property
    def gangway_y(self):
        """The y of the west gangway and the east gangway's first leg."""
        return self.west_gangway[1][1]

    @property
    def ramp_start(self):
        """The ramp starts at the west gangway's end."""
        return self.west_gangway[1]

    @property
    def east_gangway_end(self):
        """The east gangway ends where the chute starts, on y = 0."""
        return (self.chute_xs[0], 0.0)

    @property
    def chute_top_x(self):
        """The chute is at gangway_z for x >= chute_top_x (its second vertex)."""
        return self.chute_xs[1]

    @property
    def chute_foot_x(self):
        """The chute is at plateau_z for x <= chute_foot_x (its sixth vertex)."""
        return self.chute_xs[5]

    @property
    def chute_bank_xs(self):
        """The chute bank's breakpoints: 0 east of the first, full between the second and third, 0
        west of the fourth (the chute's third to sixth vertices)."""
        return self.chute_xs[2:6]

    @property
    def spur_verts(self):
        """The spur's vertices (x, y, z): spur_plan on serp_bottom_z, then on plateau_z."""
        return tuple((x, y, self.serp_bottom_z if k == 0 else self.plateau_z)
                     for k, (x, y) in enumerate(self.spur_plan))

    @property
    def cell_origin(self):
        """The common origin of the bowl, medium and minor lattices: the grid's west and south edge."""
        return float(-self.half)

    @property
    def bowl_origin(self):
        """The bowl lattice's west and south edge: bowl_n cells of BOWL_PITCH_M centred on (0, 0), so a
        cell's point image is a cell."""
        return -BOWL_PITCH_M * self.bowl_n / 2.0

    @property
    def bowl_south_rows(self):
        """The bowl lattice rows of the south half."""
        return self.bowl_n // 2

    @property
    def patch_z(self):
        """The floor under the overhang box, 1 m below the flag."""
        return self.flag_z - 1.0

    @property
    def ring_axis_z(self):
        """The ring stones' axis height: RING_AXIS_ABOVE_M over the plateau."""
        return self.plateau_z + RING_AXIS_ABOVE_M

    @property
    def gate_upright_z(self):
        """A gate upright's centre height: GATE_UPRIGHT_ABOVE_M over the plateau."""
        return self.plateau_z + GATE_UPRIGHT_ABOVE_M

    @property
    def lintel_z(self):
        """A gate lintel's centre height: LINTEL_ABOVE_M over the plateau."""
        return self.plateau_z + LINTEL_ABOVE_M

    @property
    def los_box_y(self):
        """The |y| span of an overhang box's plan for the sight lines, its top inset included."""
        c, hy = abs(self.box_center[1]), self.box_half[1]
        return (c - hy + self.box_top_inset, c + hy)

    @property
    def los_box_z(self):
        """The z span of an overhang box."""
        return (self.box_center[2] - self.box_half[2], self.box_center[2] + self.box_half[2])

    @property
    def spawn_rects(self):
        """The plan rectangles of the three spawn zones of team 1: the west strip, the notch's
        bounding box and the east strip."""
        xs = [p[0] for p in self.spawn_notch]
        ys = [p[1] for p in self.spawn_notch]
        return [self.spawn_strips[0], (min(xs), max(xs), min(ys), max(ys)), self.spawn_strips[1]]


def stalactite_layout():
    """The 900 m ubd_stalactite layout: the values the module docstring's Contract quotes."""
    n = 901
    half = (n - 1) // 2
    east_x0, east_x, east_r = 150.0, 425.0, 45.0
    east_cliff_s = (east_x - east_r - east_x0) + east_r * math.pi / 2.0 + 160.0
    return Layout(
        name="ubd_stalactite", out_dir=os.path.dirname(os.path.abspath(__file__)),
        n=n, half=half,
        outline_half=430.0, outline_corner_r=50.0,
        flag_y=356.0, flag_z=280.0, roof_z=400.0, gangway_z=275.0, plateau_z=105.0, pool_z=102.0,
        pool_r=30.0, plateau_scale=0.9, plateau_r0=125.0, plateau_box_r=162.0, plateau_cliff_drop=85.0,
        plateau_cliff_run=30.0, reach_floor_z=20.0, bowl_z=25.0,
        west_gangway=((-56.0, -425.0), (-325.0, -425.0)), east_gangway_x0=east_x0,
        east_gangway_x=east_x, east_corner_r=east_r,
        chute_xs=(289.0, 284.0, 270.0, 250.0, 137.0, 117.0, 102.0),
        ramp_arrive_deg=-150.0, ramp_reach_r=135.0, ramp_end_r=108.0,
        ramp_r1=60.0, ramp_x=-385.0, ramp_r2=150.0,
        spur_plan=((45.0, -313.0), (0.0, -123.0), (0.0, -98.0)),
        serp_x=(40.0, 150.0), serp_y=(-373.0, -309.0), serp_strips=8, serp_top_z=280.0, serp_bottom_z=125.0,
        bastion_main=(-56.0, 40.0, -430.0, -365.0), bastion_east=(40.0, 150.0, -430.0, -373.0),
        bastion_rise_y=-420.0, bastion_rise_m=28.0, patch_y=(-370.0, -365.0),
        back_slope_box=(-430.0, -280.0, -430.0, -150.0),
        bowl_n=10,
        giant_tip_z=108.0, giant_r=95.0,
        arm_count=6, arm_rho=(170.0, 44.0), arm_deg=(-10.0, -9.0), arm_r=(30.0, -3.5), arm_l=(190.0, -19.0),
        clusters=(((-320.0, -320.0), 24.0), ((-282.0, -300.0), 16.0), ((-300.0, -272.0), 18.0),
                  ((-348.0, -286.0), 15.0), ((-290.0, -345.0), 14.0)),
        cluster_l=320.0, medium_cells=(15, 8), minor_cells=(41, 21), stalactite_outline=(415.0, 35.0),
        medium_flag_m=30.0, minor_flag_m=20.0,
        ceil_z=310.0, ceil_bulge=60.0, ceil_rho_out=340.0, ceil_rho_run=190.0, ceil_aspect=0.8,
        crystal_wall_xs=(-360.0, -290.0, -220.0, -150.0, -80.0, 160.0, 230.0, 300.0, 370.0),
        crystal_wall_y=-420.0, crystal_east_ys=(-300.0, -220.0, -140.0, -60.0), crystal_east_x=415.0,
        crystal_high_z=298.0, crystal_serp=((-40.0, 245.0), (-12.0, 205.0), (22.0, 170.0)),
        crystal_serp_y=-340.0, crystal_cliff_phis_deg=(-45.0, 202.5, 247.5), crystal_cliff_out=40.0,
        crystal_cliff_z=92.0,
        gates=((-150.0, 12.5), (-90.0, 8.0), (0.0, 7.5)),
        cliff_z=(170.0, 205.0),
        cliff_sites=(("west_gangway", (10.0, 17.0, 24.0, 31.0), (0.0, 1.0)),
                     ("east_gangway", (east_cliff_s - 28.0, east_cliff_s - 20.0, east_cliff_s, east_cliff_s + 20.0,
                                       east_cliff_s + 28.0), (-1.0, 0.0))),
        wedge_y=-430.0, wedge_bottom_z=274.0,
        floor_fade_m=(80.0, 260.0), ceil_fade_m=(280.0, 360.0),
        box_center=(0.0, -366.0, 274.0), box_half=(31.0, 4.0, 6.0), box_top_inset=-10.0,
                spawn_strips=((-310.0, -56.0, -428.0, -422.0), (152.0, 370.0, -428.0, -422.0)),
        spawn_notch=((-54.0, -428.0), (-7.0, -428.0), (-7.0, -421.0), (7.0, -421.0), (7.0, -428.0),
                     (38.0, -428.0), (38.0, -376.0), (-54.0, -376.0)),
        spawn_z=(270.0, 285.0))


def stalactite_s_layout():
    """The 600 m ubd_stalactite_s layout: the improved cave at about 2/3 of the plan size and the
    heights, with the elements (ways, stones, gates, bowls, wedge, overhang depth) at full size."""
    n = 601
    half = (n - 1) // 2
    east_x0, east_x, east_r = 100.0, 285.0, 30.0
    east_cliff_s = (east_x - east_r - east_x0) + east_r * math.pi / 2.0 + 106.67
    return Layout(
        name="ubd_stalactite_s",
        out_dir=os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "ubd_stalactite_s_source"),
        n=n, half=half,
        outline_half=290.0, outline_corner_r=35.0,
        flag_y=237.0, flag_z=186.67, roof_z=300.0, gangway_z=183.33, plateau_z=70.0, pool_z=67.0,
        pool_r=20.0, plateau_scale=0.6, plateau_r0=125.0, plateau_box_r=108.0, plateau_cliff_drop=56.67,
        plateau_cliff_run=20.0, reach_floor_z=13.33, bowl_z=16.67,
        west_gangway=((-37.0, -285.0), (-217.0, -285.0)), east_gangway_x0=east_x0,
        east_gangway_x=east_x, east_corner_r=east_r,
        chute_xs=(194.0, 189.0, 175.0, 155.0, 98.0, 78.0, 63.0),
        ramp_arrive_deg=-140.0, ramp_reach_r=90.0, ramp_end_r=72.0,
        ramp_r1=40.0, ramp_x=-257.0, ramp_r2=60.0,
        spur_plan=((32.0, -205.0), (0.0, -82.0), (0.0, -65.33)),
        serp_x=(27.0, 100.0), serp_y=(-249.0, -201.0), serp_strips=6, serp_top_z=186.67, serp_bottom_z=83.33,
        bastion_main=(-37.0, 27.0, -290.0, -246.0), bastion_east=(27.0, 100.0, -290.0, -249.0),
        bastion_rise_y=-280.0, bastion_rise_m=18.67, patch_y=(-251.0, -246.0),
        back_slope_box=(-290.0, -186.67, -290.0, -100.0),
        bowl_n=8,
        giant_tip_z=73.0, giant_r=63.33,
        arm_count=6, arm_rho=(113.33, 29.33), arm_deg=(-10.0, -9.0), arm_r=(20.0, -2.33), arm_l=(126.67, -12.67),
        clusters=(((-213.33, -213.33), 16.0), ((-188.0, -200.0), 10.67), ((-200.0, -181.33), 12.0),
                  ((-232.0, -190.67), 10.0), ((-193.33, -230.0), 9.33)),
        cluster_l=213.33, medium_cells=(10, 5), minor_cells=(28, 14), stalactite_outline=(275.0, 20.0),
        medium_flag_m=30.0, minor_flag_m=20.0,
        ceil_z=216.67, ceil_bulge=40.0, ceil_rho_out=226.67, ceil_rho_run=126.67, ceil_aspect=0.8,
        crystal_wall_xs=(-240.0, -193.33, -146.67, -100.0, -53.33, 106.67, 153.33, 200.0, 246.67),
        crystal_wall_y=-280.0, crystal_east_ys=(-200.0, -146.67, -93.33, -40.0), crystal_east_x=275.0,
        crystal_high_z=198.67, crystal_serp=((-26.67, 163.33), (-8.0, 136.67), (14.67, 113.33)),
        crystal_serp_y=-226.67, crystal_cliff_phis_deg=(-45.0, 202.5, 247.5), crystal_cliff_out=26.67,
        crystal_cliff_z=61.33,
        gates=((-140.0, 12.5), (-90.0, 8.0), (0.0, 7.5)),
        cliff_z=(113.33, 136.67),
        cliff_sites=(("west_gangway", (10.0, 17.0, 24.0, 31.0), (0.0, 1.0)),
                     ("east_gangway", (east_cliff_s - 28.0, east_cliff_s - 20.0, east_cliff_s, east_cliff_s + 20.0,
                                       east_cliff_s + 28.0), (-1.0, 0.0))),
        wedge_y=-290.0, wedge_bottom_z=182.33,
        floor_fade_m=(53.33, 173.33), ceil_fade_m=(186.67, 240.0),
        box_center=(0.0, -247.0, 180.67), box_half=(21.0, 4.0, 6.0), box_top_inset=-10.0,
        spawn_strips=((-207.0, -37.0, -288.0, -282.0), (102.0, 247.0, -288.0, -282.0)),
        spawn_notch=((-35.0, -288.0), (-7.0, -288.0), (-7.0, -281.0), (7.0, -281.0), (7.0, -288.0),
                     (25.0, -288.0), (25.0, -257.0), (-35.0, -257.0)),
        spawn_z=(178.33, 191.67))


def ss(t):
    t = min(1.0, max(0.0, t))
    return t * t * (3.0 - 2.0 * t)


def mix32(v):
    v &= 0xFFFFFFFF
    v ^= v >> 16
    v = (v * 0x85EBCA6B) & 0xFFFFFFFF
    v ^= v >> 13
    v = (v * 0xC2B2AE35) & 0xFFFFFFFF
    v ^= v >> 16
    return v


def h(i, j, salt):
    return mix32((i * 0x8DA6B343) ^ (j * 0xD8163841) ^ (salt * 0xCB1AB31F)) / 4294967296.0


class Noise:
    """Value noise V(u, v, salt) over a precomputed lattice table covering |u|, |v| <= lim."""

    def __init__(self, salt, lim):
        self.lim = lim
        size = 2 * lim + 2
        self.table = [[h(i - lim, j - lim, salt) for j in range(size)] for i in range(size)]

    def __call__(self, u, v):
        i0 = math.floor(u)
        j0 = math.floor(v)
        su = ss(u - i0)
        sv = ss(v - j0)
        a = i0 + self.lim
        b = j0 + self.lim
        t0 = self.table[a]
        t1 = self.table[a + 1]
        lo = t0[b] + (t1[b] - t0[b]) * su
        hi = t0[b + 1] + (t1[b + 1] - t0[b + 1]) * su
        return lo + (hi - lo) * sv


class Noise1:
    """1D value noise N1(u, salt) in [0, 1] for 0 <= u <= lim: with i = floor(u),
    h(i, 0, salt) + (h(i + 1, 0, salt) - h(i, 0, salt)) S(u - i), over a precomputed lattice table."""

    def __init__(self, salt, lim):
        self.table = [h(i, 0, salt) for i in range(lim + 2)]

    def __call__(self, u):
        i = int(u)
        a = self.table[i]
        return a + (self.table[i + 1] - a) * ss(u - i)


def inside_outline(lay, x, y, half=None, radius=None):
    """Whether (x, y) lies inside the rounded-square outline of half extent half and corner radius
    radius around the corner centres at +-lay.outline_corner_c. Pass both half and radius, or
    neither for the cave outline (outline_half, outline_corner_r)."""
    if half is None and radius is None:
        half, radius = lay.outline_half, lay.outline_corner_r
    ax, ay = abs(x), abs(y)
    if ax > half or ay > half:
        return False
    c = lay.outline_corner_c
    if ax > c and ay > c:
        return math.hypot(ax - c, ay - c) <= radius
    return True


def plateau_r(lay, theta):
    return lay.plateau_scale * (lay.plateau_r0 + 4.0 * math.cos(2.0 * theta + 0.5)
                                + 2.5 * math.cos(4.0 * theta + 1.1))


def new_grid(lay, value=0.0):
    return [[value] * lay.n for _ in range(lay.n)]


def half_rows(lay, y_lo, y_hi):
    """Row indices (iy, y) of the computed half (y <= 0) within [y_lo, y_hi]."""
    lo = max(0, int(math.ceil(y_lo)) + lay.half)
    hi = min(lay.mid, int(math.floor(y_hi)) + lay.half)
    return [(iy, iy - lay.half) for iy in range(lo, hi + 1)]


def col_range(lay, x_lo, x_hi):
    return max(0, int(math.ceil(x_lo)) + lay.half), min(lay.n - 1, int(math.floor(x_hi)) + lay.half)


def mirror(lay, grid):
    """Copies the computed half (rows y < 0 and the west of row y = 0) onto its point image."""
    n, mid = lay.n, lay.mid
    row = grid[mid]
    for ix in range(mid + 1, n):
        row[ix] = row[n - 1 - ix]
    for iy in range(mid + 1, n):
        src = grid[n - 1 - iy]
        grid[iy] = src[::-1]


# ---- Paths -------------------------------------------------------------------------------------

def arc(cx, cy, r, a0, a1, steps):
    return [(cx + r * math.cos(a0 + (a1 - a0) * k / steps), cy + r * math.sin(a0 + (a1 - a0) * k / steps))
            for k in range(steps + 1)]


RAMP_FLAT_M = 6.0


def ramp_polyline(lay):
    ar = math.radians(lay.ramp_arrive_deg)
    ux, uy = math.cos(ar), math.sin(ar)
    hx, hy = -ux, -uy
    a7 = (lay.ramp_reach_r * ux, lay.ramp_reach_r * uy)
    a8 = (lay.ramp_end_r * ux, lay.ramp_end_r * uy)
    t = (a7[0] - lay.ramp_x) / hx
    iy = a7[1] - t * hy
    delta = math.pi / 2.0 - math.atan2(hy, hx)
    t2 = lay.ramp_r2 * math.tan(delta / 2.0)
    s2y = iy - t2
    c1 = (lay.ramp_start[0], lay.ramp_start[1] + lay.ramp_r1)
    c2 = (lay.ramp_x + lay.ramp_r2, s2y)

    def arc_pts(c, r, a0, a1):
        n = int(math.ceil(abs(a1 - a0) * r))
        return [(c[0] + r * math.cos(a0 + (a1 - a0) * k / n), c[1] + r * math.sin(a0 + (a1 - a0) * k / n))
                for k in range(n + 1)]

    def line_pts(a, b):
        n = max(1, int(math.ceil(math.hypot(b[0] - a[0], b[1] - a[1]))))
        return [(a[0] + (b[0] - a[0]) * k / n, a[1] + (b[1] - a[1]) * k / n) for k in range(n + 1)]

    out = arc_pts(c1, lay.ramp_r1, -math.pi / 2.0, -math.pi)
    out += line_pts(out[-1], (lay.ramp_x, s2y))[1:]
    out += arc_pts(c2, lay.ramp_r2, math.pi, math.pi - delta)[1:]
    out += line_pts(out[-1], a7)[1:]
    a7_index = len(out) - 1
    out += line_pts(a7, a8)[1:]
    return out, a7_index


def arclengths(points):
    s = [0.0]
    for (ax, ay), (bx, by) in zip(points, points[1:]):
        s.append(s[-1] + math.hypot(bx - ax, by - ay))
    return s


def polyline_samples(verts, step=1.0):
    """The points of a polyline [(x, y, z, ...)] at arclengths 0, step, 2 step, ... and at its end,
    as (x, y, z) with z interpolated linearly between vertices."""
    s_at = arclengths([(v[0], v[1]) for v in verts])
    out = []
    k = 0
    count = int(math.floor(s_at[-1] / step))
    for i in range(count + 1):
        s = i * step
        while k < len(verts) - 2 and s_at[k + 1] < s:
            k += 1
        t = (s - s_at[k]) / (s_at[k + 1] - s_at[k])
        a, b = verts[k], verts[k + 1]
        out.append((a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t, a[2] + (b[2] - a[2]) * t))
    if count * step < s_at[-1]:
        out.append((verts[-1][0], verts[-1][1], verts[-1][2]))
    return out


SERP_STRIP_M = 8.0
SERP_LANDING_M = 10.0


def walked_lines(lay, ways):
    """The south walked-line samples (x, y, z, w) of the ways to the plateau, 1 m apart: the
    centrelines of the paths in ways (ramp, chute, spur) at their profile heights with their
    half-widths, and the serpentine strip centres y = serp_y[0] + (i + 0.5) SERP_STRIP_M over x in
    serp_x at serp_z with half-width SERP_STRIP_M / 2."""
    out = []
    for _, verts, w, _, _ in ways:
        out += [(x, y, z, w) for x, y, z in polyline_samples(verts)]
    hw = SERP_STRIP_M / 2.0
    y0 = lay.serp_y[0] + hw
    for i in range(lay.serp_strips):
        y = y0 + SERP_STRIP_M * i
        out += [(float(x), y, serp_z(lay, float(x), y), hw)
                for x in range(int(lay.serp_x[0]), int(lay.serp_x[1]) + 1)]
    return out


LIP_E_M = 10.0
LIP_CLEAR_M = 5.0
LIP_FADE_M = 30.0
WALL_MIN_DEG = 66.0
WALL_MAX_DEG = 72.0
SPUR_M = 20.0
CHUTE_BANK_M = 3.0
TAN_WALL_MIN = math.tan(math.radians(WALL_MIN_DEG))


class GangwayShape:
    """The rugged lip and spurred wall of gangway k (0 west, 1 east) as functions of the
    arclength s from the centreline's first vertex and the distance rd outside the lip.
    tau(s) in [0, 1] is the clearance taper: with K the walked-line samples P (height z_P,
    half-width w_P) of the other ways, south and images, cap(s) = min over K of
    |q(s) - P| - w_P - (275.5 - z_P) / tan(66 deg), less 5 m, and tau = clamp(cap / 30, 0, 1),
    computed at every metre of s and interpolated linearly between.
    w(s) = 5 + tau e, e = 10 (0.5 N1(s / 60, 41 + k) + 0.3 N1(s / 22, 51 + k) + 0.2 N1(s / 8, 61 + k)):
    the lip half-width, 5 to 15 m.
    tan_a(s) = tan(72 - 6 tau N1(s / 236, 71 + k) deg): the wall's fall, 66 to 72 degrees.
    warp(s, rd) = 20 tau V(s / 118, rd / 90) S(rd / 80) with V the 2D value noise of salt 81 + k:
    the spur offset, 0 to 20 m and 0 at the lip. rd - warp grows with rd at every s, so a wall
    never has a ledge or a counter-slope.
    others holds K as (x, y, w_P + (275.5 - z_P) / tan(66 deg)) with 275.5 m the gangway height
    plus 0.5 m. reach is the farthest a gangway source offers anything above reach_floor_z."""

    W_MAX = 5.0 + LIP_E_M

    def __init__(self, lay, k, verts, others):
        self.reach = 5.0 + LIP_E_M + SPUR_M + (lay.gangway_z - lay.reach_floor_z) / TAN_WALL_MIN
        length = arclengths([(v[0], v[1]) for v in verts])[-1]
        lim = int(length / 8.0) + 2
        self.n_a = Noise1(41 + k, lim)
        self.n_b = Noise1(51 + k, lim)
        self.n_c = Noise1(61 + k, lim)
        self.n_alpha = Noise1(71 + k, lim)
        self.spur = Noise(81 + k, 12)
        self.taus = []
        for qx, qy, _ in polyline_samples(verts):
            cap = min(math.hypot(qx - px, qy - py) - m for px, py, m in others) - LIP_CLEAR_M
            self.taus.append(min(1.0, max(0.0, cap / LIP_FADE_M)))
        self.metres = int(math.floor(length)) + 1
        self.taus.append(self.taus[-1])

    def tau(self, s):
        i = int(s)
        a = self.taus[i]
        return a + (self.taus[i + 1] - a) * (s - i)

    def w(self, s):
        e = 0.5 * self.n_a(s / 60.0) + 0.3 * self.n_b(s / 22.0) + 0.2 * self.n_c(s / 8.0)
        return 5.0 + self.tau(s) * LIP_E_M * e

    def tan_a(self, s):
        fall = (WALL_MAX_DEG - WALL_MIN_DEG) * self.tau(s) * self.n_alpha(s / 236.0)
        return math.tan(math.radians(WALL_MAX_DEG - fall))

    def warp(self, s, rd):
        return SPUR_M * self.tau(s) * self.spur(s / 118.0, rd / 90.0) * ss(rd / 80.0)


def paths(lay):
    """The south half's paths as (name, vertices [(x, y, z, bank)], w, tan alpha, shape): shape is
    the GangwayShape of the two gangways and None for the other ways, which keep the constant
    w and alpha."""
    out = []
    gz = lay.gangway_z
    west = [(x, y, gz, 0.0) for x, y in lay.west_gangway]
    r = lay.east_corner_r
    ex, ey = lay.east_gangway_x, lay.gangway_y
    fx, fy = lay.east_gangway_end
    east = [(lay.east_gangway_x0, ey), (ex - r, ey)]
    east += arc(ex - r, ey + r, r, -math.pi / 2.0, 0.0, 36)[1:]
    east += [(ex, fy - r)]
    east += arc(ex - r, fy - r, r, 0.0, math.pi / 2.0, 36)[1:]
    east += [(fx, fy)]
    east = [(x, y, gz, 0.0) for x, y in east]
    pz = lay.plateau_z
    top_x, foot_x = lay.chute_top_x, lay.chute_foot_x
    b0, b1, b2, b3 = lay.chute_bank_xs

    def chute_z(x):
        if x >= top_x:
            return gz
        if x <= foot_x:
            return pz
        return pz + (gz - pz) * (x - foot_x) / (top_x - foot_x)

    def chute_b(x):
        if x >= b0:
            return 0.0
        if x >= b1:
            return CHUTE_BANK_M * (b0 - x) / (b0 - b1)
        if x >= b2:
            return CHUTE_BANK_M
        if x <= b3:
            return 0.0
        return CHUTE_BANK_M * (x - b3) / (b2 - b3)

    chute = [(x, 0.0, chute_z(x), chute_b(x)) for x in lay.chute_xs]
    out.append(("chute", chute, 7.5, math.tan(math.radians(80.0)), None))

    ramp, a7 = ramp_polyline(lay)
    s = arclengths(ramp)
    s7 = s[a7]
    out.append(("ramp", [(x, y, gz - (gz - pz) * min(1.0, max(0.0, s[k] - RAMP_FLAT_M) / (s7 - RAMP_FLAT_M)), 0.0)
                         for k, (x, y) in enumerate(ramp)], 12.5,
                math.tan(math.radians(75.0)), None))

    spur = [(x, y, z, 0.0) for x, y, z in lay.spur_verts]
    out.append(("spur", spur, 8.0, math.tan(math.radians(55.0)), None))
    others = [(x, y, w + (gz + 0.5 - z) / TAN_WALL_MIN) for x, y, z, w in walked_lines(lay, out)]
    others += [(-x, -y, m) for x, y, m in others]
    tan72 = math.tan(math.radians(WALL_MAX_DEG))
    return [("west_gangway", west, 5.0, tan72, GangwayShape(lay, 0, west, others)),
            ("east_gangway", east, 5.0, tan72, GangwayShape(lay, 1, east, others))] + out


def image_path(path):
    """The point image of a path: vertices (-x, -y) in the same order, so the arclength s and the
    shape carry over unchanged."""
    name, verts, w, tan_a, shape = path
    return (name + "_image", [(-x, -y, z, b) for x, y, z, b in verts], w, tan_a, shape)


PATH_FAR_M = 50.0


def raster_path(lay, path, floor, way_mask):
    """Raises floor to the path's ridge over the computed half and marks samples within w + 2 m of
    the centreline in way_mask.
    Top band (nearest centreline point within w): the nearest point's height z plus b (d / w)^2,
    so the walked line is exactly the height profile. Flank: the maximum over the whole path of
    each segment's band rectangle (the segment widened by w either side, at its height plus bank)
    falling at tan alpha with distance from the rectangle, and of the two round ends (discs of
    radius w at the end heights) falling the same way. A source counts only for a sample outside
    it; inside the top band only sources more than PATH_FAR_M of arclength from the nearest point
    count, so a path that bends back on itself shades its lower leg continuously while nearby
    sources never lift the band. The path's height is the larger of top and flank.
    A path with a shape (a gangway) takes its half-width, fall and spur offset from it: the top band
    is every sample within shape.w(s) of its nearest centreline point at arclength s; a segment's
    band rectangle is shape.w wide at the sample's foot on the segment and an end disc shape.w at
    that end; a source at (s, rd) offers its height less shape.tan_a(s) max(0, rd - shape.warp(s, rd));
    way_mask is marked within shape.w(s) + 2 m."""
    _, verts, w, tan_a, shape = path
    size, origin, mid_row = lay.n, lay.half, lay.mid
    floor_z = lay.reach_floor_z
    n = len(verts)
    s_at = [0.0]
    for k in range(n - 1):
        s_at.append(s_at[-1] + math.hypot(verts[k + 1][0] - verts[k][0], verts[k + 1][1] - verts[k][1]))
    segs = []
    for k in range(n - 1):
        ax, ay, za, ba = verts[k]
        bx, by, zb, bb = verts[k + 1]
        top = max(za, zb) + max(ba, bb)
        reach = w + max(0.0, (top - floor_z) / tan_a) if shape is None else shape.reach
        x_lo, x_hi = col_range(lay, min(ax, bx) - reach, max(ax, bx) + reach)
        segs.append((k, ax, ay, za, ba, bx - ax, by - ay, zb - za, bb - ba, reach, x_lo, x_hi,
                     half_rows(lay, min(ay, by) - reach, max(ay, by) + reach)))
    best = {}
    for k, ax, ay, za, ba, dx, dy, dz, db, reach, x_lo, x_hi, rows in segs:
        l2 = dx * dx + dy * dy
        for iy, y in rows:
            hi = min(x_hi, mid_row) if iy == mid_row else x_hi
            py = y - ay
            base = iy * size
            for ix in range(x_lo, hi + 1):
                px = ix - origin - ax
                t = (px * dx + py * dy) / l2
                tc = 0.0 if t < 0.0 else (1.0 if t > 1.0 else t)
                ex = px - tc * dx
                ey = py - tc * dy
                d = math.sqrt(ex * ex + ey * ey)
                if d > reach:
                    continue
                key = base + ix
                old = best.get(key)
                v = za + dz * tc + (ba + db * tc) * (d / w) ** 2
                if old is None or d < old[0] or (d == old[0] and v > old[1]):
                    best[key] = (d, v, s_at[k] + tc * (s_at[k + 1] - s_at[k]))
    if shape is None:
        band = dict.fromkeys(best, w)
    else:
        band = {key: shape.w(b[2]) for key, b in best.items()}
    flank = {}

    def offer(key, v, s_src):
        b = best.get(key)
        if b is None:
            return
        if b[0] <= band[key] and abs(s_src - b[2]) <= PATH_FAR_M:
            return
        if v > flank.get(key, -1e18):
            flank[key] = v

    for k, ax, ay, za, ba, dx, dy, dz, db, reach, x_lo, x_hi, rows in segs:
        length = math.sqrt(dx * dx + dy * dy)
        ux, uy = dx / length, dy / length
        for iy, y in rows:
            hi = min(x_hi, mid_row) if iy == mid_row else x_hi
            py = y - ay
            base = iy * size
            for ix in range(x_lo, hi + 1):
                px = ix - origin - ax
                along = px * ux + py * uy
                lateral = abs(px * uy - py * ux)
                if along < 0.0:
                    beyond, tc = -along, 0.0
                elif along > length:
                    beyond, tc = along - length, 1.0
                else:
                    beyond, tc = 0.0, along / length
                s_src = s_at[k] + tc * (s_at[k + 1] - s_at[k])
                if shape is None:
                    out = lateral - w
                    if out <= 0.0 and beyond == 0.0:
                        continue
                    rd = math.sqrt(beyond * beyond + (out * out if out > 0.0 else 0.0))
                    if rd > reach:
                        continue
                    offer(base + ix, za + dz * tc + ba + db * tc - rd * tan_a, s_src)
                    continue
                if beyond > reach or lateral - shape.W_MAX > reach:
                    continue
                out = lateral - shape.w(s_src)
                if out <= 0.0 and beyond == 0.0:
                    continue
                rd = math.sqrt(beyond * beyond + (out * out if out > 0.0 else 0.0))
                if rd > reach:
                    continue
                offer(base + ix, za + dz * tc + ba + db * tc
                      - shape.tan_a(s_src) * max(0.0, rd - shape.warp(s_src, rd)), s_src)
    for k in (0, n - 1):
        x0, y0, z0, b0 = verts[k]
        w_end = w if shape is None else shape.w(s_at[k])
        reach = w + max(0.0, (z0 + b0 - floor_z) / tan_a) if shape is None else shape.reach
        x_lo, x_hi = col_range(lay, x0 - reach, x0 + reach)
        for iy, y in half_rows(lay, y0 - reach, y0 + reach):
            hi = min(x_hi, mid_row) if iy == mid_row else x_hi
            for ix in range(x_lo, hi + 1):
                d = math.hypot(ix - origin - x0, y - y0)
                if not w_end < d <= reach:
                    continue
                if shape is None:
                    offer(iy * size + ix, z0 + b0 - (d - w) * tan_a, s_at[k])
                else:
                    rd = d - w_end
                    offer(iy * size + ix, z0 + b0 - shape.tan_a(s_at[k]) * max(0.0, rd - shape.warp(s_at[k], rd)),
                          s_at[k])
    for key, (d, top, _) in best.items():
        iy, ix = divmod(key, size)
        wide = band[key]
        v = top if d <= wide else -1e18
        f = flank.get(key)
        if f is not None and f > v:
            v = f
        if v > floor[iy][ix]:
            floor[iy][ix] = v
        if d <= wide + 2.0:
            way_mask[iy][ix] = 1


# ---- Floor -------------------------------------------------------------------------------------

def outline_gap(lay, x, y):
    ax, ay = abs(x), abs(y)
    c = lay.outline_corner_c
    if ax > c and ay > c:
        return lay.outline_corner_r - math.hypot(ax - c, ay - c)
    return min(lay.outline_half - ax, lay.outline_half - ay)


def floor_back_slope(lay, floor, ramp_verts):
    segs = []
    s_at = arclengths([(v[0], v[1]) for v in ramp_verts])
    for k in range(len(ramp_verts) - 1):
        ax, ay, za, _ = ramp_verts[k]
        bx, by, zb, _ = ramp_verts[k + 1]
        segs.append((ax, ay, za, bx - ax, by - ay, zb - za, s_at[k], s_at[k + 1] - s_at[k]))
    total = s_at[-1]
    beta_n = Noise1(101, int(total / 30.0) + 2)
    warp = Noise(103, 40)
    w = 12.5
    x0, x1, y0, y1 = lay.back_slope_box
    lo, hi = col_range(lay, x0, x1)
    for iy, y in half_rows(lay, y0, y1):
        row = floor[iy]
        for ix in range(lo, hi + 1):
            x = ix - lay.half
            if not inside_outline(lay, x, y):
                continue
            best = None
            for seg in segs:
                ax, ay, za, dx, dy, dz, s0, ls = seg
                t = ((x - ax) * dx + (y - ay) * dy) / (dx * dx + dy * dy)
                tc = min(1.0, max(0.0, t))
                ex, ey = x - ax - tc * dx, y - ay - tc * dy
                d2 = ex * ex + ey * ey
                if best is None or d2 < best[0]:
                    best = (d2, tc, seg)
            _, tc, (ax, ay, za, dx, dy, dz, s0, ls) = best
            s = s0 + tc * ls
            if s <= 0.0 or s >= total:
                continue
            ln = math.sqrt(dx * dx + dy * dy)
            nx, ny = -dy / ln, dx / ln
            rd = (x - ax) * nx + (y - ay) * ny - w
            if rd <= 0.0:
                continue
            gap = outline_gap(lay, ax + tc * dx + w * nx, ay + tc * dy + w * ny)
            tau = min(1.0, max(0.0, (50.0 - gap) / 15.0))
            if tau <= 0.0:
                continue
            beta = math.radians(38.0 + 12.0 * beta_n(s / 30.0))
            off = 4.0 * warp(s / 20.0, rd / 15.0) * ss(rd / 10.0)
            rise = tau * math.tan(beta) * max(0.0, rd - off)
            v = za + dz * tc + rise
            if v > row[ix]:
                row[ix] = v


BOWL_PITCH_M = 90.0


def bowl_seeds(lay):
    """The jittered bowl seeds (i, j, x, y): bowl_n columns by bowl_south_rows rows of BOWL_PITCH_M
    cells from cell_origin, then their point images at the mirrored cell indices."""
    seeds = []
    for i in range(lay.bowl_n):
        for j in range(lay.bowl_south_rows):
            x = (i + 0.15 + 0.7 * h(i, j, 3)) * BOWL_PITCH_M + lay.bowl_origin
            y = (j + 0.15 + 0.7 * h(i, j, 4)) * BOWL_PITCH_M + lay.bowl_origin
            seeds.append((i, j, x, y))
    last = lay.bowl_n - 1
    seeds += [(last - i, last - j, -x, -y) for i, j, x, y in seeds]
    return seeds


BOWL_C = math.tan(math.radians(50.0)) / 2.0


def bowl_candidates(lay):
    """Per BOWL_PITCH_M lattice cell (ci, cj), the seeds of the 5 x 5 cells around it."""
    cells = {}
    for i, j, x, y in bowl_seeds(lay):
        cells[(i, j)] = (x, y)
    cand = {}
    for ci in range(lay.bowl_n):
        for cj in range(lay.bowl_n):
            cand[(ci, cj)] = [cells[(a, b)] for a in range(ci - 2, ci + 3) for b in range(cj - 2, cj + 3)
                              if (a, b) in cells]
    return cand


class Ctx:
    """The layout and the caches built from it once per build: the bowl candidates per lattice
    cell and the bowl depth noise."""

    def __init__(self, lay):
        self.lay = lay
        self.bowl_cand = bowl_candidates(lay)
        self.bowl_noise = Noise(1, 21)


# ISSUE 26-11-30-18 ubd_stalactite: bowl crests diagonal to the grid show a stair-step outline
def bowl_eval(ctx, x, y):
    """The level-III bowl field at (x, y) as (z, d1, d2, nearest seed (sx, sy)).
    With d1, d2 the distances to the nearest and second-nearest seed and s = (d1 + d2) / 2,
    z = bowl_z + BOWL_C f d1^2 / s, where f = 1 + 0.15 (V(x/40, y/40) + V(-x/40, -y/40) - 1) is a
    point-symmetric factor in [0.85, 1.15]: a concave paraboloid per seed, bowl_z at the seed, meeting
    its neighbour in a sharp ridge at bowl_z + BOWL_C f s, about tan(50 deg) f steep at the rim."""
    lay = ctx.lay
    last = lay.bowl_n - 1
    ci = min(last, max(0, int((x - lay.bowl_origin) // BOWL_PITCH_M)))
    cj = min(last, max(0, int((y - lay.bowl_origin) // BOWL_PITCH_M)))
    d1 = d2 = 1e18
    near = None
    for sx, sy in ctx.bowl_cand[(ci, cj)]:
        ex = x - sx
        ey = y - sy
        d = ex * ex + ey * ey
        if d < d1:
            d2 = d1
            d1 = d
            near = (sx, sy)
        elif d < d2:
            d2 = d
    d1 = math.sqrt(d1)
    d2 = math.sqrt(d2)
    s = 0.5 * (d1 + d2)
    noise = ctx.bowl_noise
    f = 1.0 + 0.15 * (noise(x / 40.0, y / 40.0) + noise(-x / 40.0, -y / 40.0) - 1.0)
    return lay.bowl_z + BOWL_C * f * d1 * d1 / s, d1, d2, near


def floor_bowls(ctx, floor):
    """Writes the bowl field over the computed half."""
    lay = ctx.lay
    for iy, y in half_rows(lay, -lay.half, 0):
        row = floor[iy]
        for ix in range(0, (lay.mid if iy == lay.mid else lay.n - 1) + 1):
            row[ix] = bowl_eval(ctx, ix - lay.half, y)[0]


def bowl_guard(ctx, floor):
    """(steepest non-crease bowl slope in degrees, counter-slope samples) over every second sample
    inside the outline where the floor is the bowl field and d2 - d1 > 4 m.
    Slope by central differences over +-0.5 m; a counter-slope sample is one where the
    field 1 m toward the nearest seed is more than 0.05 m higher."""
    lay = ctx.lay
    worst = 0.0
    counter = 0
    for iy in range(0, lay.n, 2):
        y = iy - lay.half
        for ix in range(0, lay.n, 2):
            x = ix - lay.half
            if not inside_outline(lay, x, y):
                continue
            z, d1, d2, (sx, sy) = bowl_eval(ctx, x, y)
            if abs(floor[iy][ix] - z) > 1e-9 or d2 - d1 <= 4.0:
                continue
            gx = bowl_eval(ctx, x + 0.5, y)[0] - bowl_eval(ctx, x - 0.5, y)[0]
            gy = bowl_eval(ctx, x, y + 0.5)[0] - bowl_eval(ctx, x, y - 0.5)[0]
            worst = max(worst, math.degrees(math.atan(math.hypot(gx, gy))))
            if d1 > 1.0 and bowl_eval(ctx, x + (sx - x) / d1, y + (sy - y) / d1)[0] > z + 0.05:
                counter += 1
    return worst, counter


def floor_plateau_and_pool(lay, floor):
    box = lay.plateau_box_r
    pz, pool_r, run = lay.plateau_z, lay.pool_r, lay.plateau_cliff_run
    for iy, y in half_rows(lay, -box, 0.0):
        row = floor[iy]
        lo, hi = col_range(lay, -box, box)
        if iy == lay.mid:
            hi = lay.mid
        for ix in range(lo, hi + 1):
            x = ix - lay.half
            r = math.hypot(x, y)
            if r <= pool_r:
                row[ix] = pz - (pz - lay.pool_z) * (1.0 + math.cos(math.pi * r / pool_r)) / 2.0
                continue
            rp = plateau_r(lay, math.atan2(y, x))
            if r <= rp:
                row[ix] = max(row[ix], pz)
            elif r < rp + run:
                row[ix] = max(row[ix], pz - lay.plateau_cliff_drop * ss((r - rp) / run))


def serp_z(lay, x, y):
    """The serpentine block's height at (x, y): strip i = floor((y - serp_y[0]) / SERP_STRIP_M)
    falls by (serp_top_z - serp_bottom_z) / serp_strips between its landings (SERP_LANDING_M at each
    end of serp_x), eastward on even strips and westward on odd ones."""
    x0, x1 = lay.serp_x
    d = (lay.serp_top_z - lay.serp_bottom_z) / lay.serp_strips
    i = min(lay.serp_strips - 1, int(math.floor((y - lay.serp_y[0]) / SERP_STRIP_M)))
    run = x1 - x0 - 2.0 * SERP_LANDING_M
    if i % 2 == 0:
        u = min(1.0, max(0.0, (x - (x0 + SERP_LANDING_M)) / run))
    else:
        u = min(1.0, max(0.0, ((x1 - SERP_LANDING_M) - x) / run))
    return lay.serp_top_z - i * d - d * u


def in_rect(x, y, x0, x1, y0, y1):
    return x0 <= x <= x1 and y0 <= y <= y1


def floor_block(lay, floor, rect_fn, height_fn, tan_a, top, box):
    """Raises floor to a block: height_fn inside, falling at tan_a with distance outside, where
    rect_fn(x, y) returns (distance, clamped point)."""
    reach = (top - lay.reach_floor_z) / tan_a
    x_lo, x_hi = col_range(lay, box[0] - reach, box[1] + reach)
    for iy, y in half_rows(lay, box[2] - reach, box[3] + reach):
        row = floor[iy]
        hi = min(x_hi, lay.mid) if iy == lay.mid else x_hi
        for ix in range(x_lo, hi + 1):
            x = ix - lay.half
            d, qx, qy = rect_fn(x, y)
            v = height_fn(qx, qy) - d * tan_a
            if v > row[ix]:
                row[ix] = v


def clamp_rect(x, y, x0, x1, y0, y1):
    qx = min(x1, max(x0, x))
    qy = min(y1, max(y0, y))
    return math.hypot(x - qx, y - qy), qx, qy


def in_bastion(lay, x, y):
    """Whether (x, y) lies in the bastion: the main rectangle, or the east one without its west edge."""
    x0, x1, y0, y1 = lay.bastion_east
    return in_rect(x, y, *lay.bastion_main) or (x0 < x <= x1 and y0 <= y <= y1)


def bastion_h(lay, y):
    """The flag terrace's height at y: gangway_z rising by S to flag_z over bastion_rise_m from
    bastion_rise_y."""
    return lay.gangway_z + (lay.flag_z - lay.gangway_z) * ss((y - lay.bastion_rise_y) / lay.bastion_rise_m)


def bastion_rect(lay, x, y):
    a = clamp_rect(x, y, *lay.bastion_main)
    b = clamp_rect(x, y, *lay.bastion_east)
    if a[0] < b[0] or (a[0] == b[0] and bastion_h(lay, a[2]) >= bastion_h(lay, b[2])):
        return a
    return b


def floor_pre(ctx):
    """The floor before the wall step (computed half, then mirrored) and the way mask."""
    lay = ctx.lay
    floor = new_grid(lay)
    way = [[0] * lay.n for _ in range(lay.n)]
    floor_bowls(ctx, floor)
    floor_plateau_and_pool(lay, floor)
    ps = paths(lay)
    for p in ps + [image_path(p) for p in ps]:
        raster_path(lay, p, floor, way)
    floor_back_slope(lay, floor, [p for p in ps if p[0] == "ramp"][0][1])
    sx0, sx1 = lay.serp_x
    sy0, sy1 = lay.serp_y
    floor_block(lay, floor, lambda x, y: clamp_rect(x, y, sx0, sx1, sy0, sy1), lambda x, y: serp_z(lay, x, y),
                math.tan(math.radians(80.0)), lay.serp_top_z, (sx0, sx1, sy0, sy1))
    floor_block(lay, floor, lambda x, y: bastion_rect(lay, x, y), lambda qx, qy: bastion_h(lay, qy),
                math.tan(math.radians(85.0)), lay.flag_z,
                (lay.bastion_main[0], lay.bastion_east[1], lay.bastion_main[2], lay.bastion_main[3]))
    lo, hi = col_range(lay, -lay.box_half[0], lay.box_half[0])
    for iy, _ in half_rows(lay, *lay.patch_y):
        for ix in range(lo, hi + 1):
            floor[iy][ix] = lay.patch_z
    mirror(lay, floor)
    mirror(lay, way)
    return floor, way, ps


# ---- Ceiling -----------------------------------------------------------------------------------

CLEAR_POOL_M = 5.0
CLEAR_WAY_M = 25.0
CLEAR_OPEN_M = 15.0


def clearance(lay, x, y, way):
    """The ceiling's clearance over the floor at (x, y): CLEAR_POOL_M within pool_r of the centre,
    CLEAR_WAY_M over the ways, the bastion, the serpentine block and the plateau (or their images),
    CLEAR_OPEN_M elsewhere."""
    r = math.hypot(x, y)
    if r <= lay.pool_r:
        return CLEAR_POOL_M
    if way[int(round(y)) + lay.half][int(round(x)) + lay.half]:
        return CLEAR_WAY_M
    sx0, sx1 = lay.serp_x
    sy0, sy1 = lay.serp_y
    for px, py in ((x, y), (-x, -y)):
        if in_bastion(lay, px, py) or in_rect(px, py, sx0, sx1, sy0, sy1):
            return CLEAR_WAY_M
    if r <= plateau_r(lay, math.atan2(y, x)):
        return CLEAR_WAY_M
    return CLEAR_OPEN_M


GIANT_P = 1.6
TAN60 = math.tan(math.radians(60.0))
MEDIUM_CELL_M = 60.0
MINOR_CELL_M = 22.0


def arms(lay):
    """The south spiral-arm stalactites (x, y, R, p, L): arm k at radius arm_rho[0] + arm_rho[1] k
    and angle arm_deg[0] + arm_deg[1] k degrees, R = arm_r[0] + arm_r[1] k, p 1.4,
    L = arm_l[0] + arm_l[1] k."""
    out = []
    for k in range(lay.arm_count):
        rho = lay.arm_rho[0] + lay.arm_rho[1] * k
        th = math.radians(lay.arm_deg[0] + lay.arm_deg[1] * k)
        out.append((rho * math.cos(th), rho * math.sin(th), lay.arm_r[0] + lay.arm_r[1] * k, 1.4,
                    lay.arm_l[0] + lay.arm_l[1] * k))
    return out


def clusters(lay):
    return [(x, y, r, 1.3, lay.cluster_l) for (x, y), r in lay.clusters]


def mediums(lay, big, floor, way, cb):
    """The south medium stalactites (radius 4 to 12 m, p 1.3), one candidate per MEDIUM_CELL_M cell
    from cell_origin in order i, j over medium_cells, clamped against cb.
    A candidate is skipped when its footprint reaches within 2 m of y = 0, its axis lies outside
    the stalactite_outline shrunk by its radius, within medium_flag_m + R of a flag, or within
    R_other + R + 4 m of an already placed axis (big holds the giant, arms, clusters and images;
    each placed medium and its image join it). Its length is (0.225 + 0.275 h) of the room
    cb - floor - clearance at the rounded axis sample."""
    flags = [(0.0, -lay.flag_y), (0.0, lay.flag_y)]
    placed = [(x, y, r) for x, y, r, _, _ in big]
    out = []
    o_half, o_r = lay.stalactite_outline
    for i in range(lay.medium_cells[0]):
        for j in range(lay.medium_cells[1]):
            x = lay.cell_origin + MEDIUM_CELL_M * i + (0.15 + 0.7 * h(i, j, 21)) * MEDIUM_CELL_M
            y = lay.cell_origin + MEDIUM_CELL_M * j + (0.15 + 0.7 * h(i, j, 22)) * MEDIUM_CELL_M
            rad = 4.0 + 8.0 * h(i, j, 23) ** 1.5
            if y > -(rad + 2.0):
                continue
            if not inside_outline(lay, x, y, o_half - rad, o_r - rad):
                continue
            if any(math.hypot(x - fx, y - fy) <= lay.medium_flag_m + rad for fx, fy in flags):
                continue
            if any(math.hypot(x - px, y - py) <= pr + rad + 4.0 for px, py, pr in placed):
                continue
            ix, iy = int(round(x)) + lay.half, int(round(y)) + lay.half
            room = cb[iy][ix] - floor[iy][ix] - clearance(lay, x, y, way)
            length = (0.225 + 0.275 * h(i, j, 24)) * room
            if length <= 0.0:
                continue
            out.append(clamp_length(lay, (x, y, rad, 1.3, length), floor, way, cb))
            placed.append((x, y, rad))
            placed.append((-x, -y, rad))
    return out


def images(sts):
    return [(-x, -y, r, p, l) for x, y, r, p, l in sts]


def minors(lay, big):
    """The minor stalactites, one per MINOR_CELL_M cell from cell_origin over minor_cells, skipped
    outside the stalactite_outline, within minor_flag_m of a flag or within R_big + R + 4 m of an
    axis in big."""
    out = []
    flags = [(0.0, -lay.flag_y), (0.0, lay.flag_y)]
    o_half, o_r = lay.stalactite_outline
    for i in range(lay.minor_cells[0]):
        for j in range(lay.minor_cells[1]):
            x = lay.cell_origin + MINOR_CELL_M * i + (0.2 + 0.6 * h(i, j, 5)) * MINOR_CELL_M
            y = lay.cell_origin + MINOR_CELL_M * j + (0.2 + 0.6 * h(i, j, 6)) * MINOR_CELL_M
            if not inside_outline(lay, x, y, o_half, o_r):
                continue
            rad = 2.5 + 3.5 * h(i, j, 7)
            if any(math.hypot(x - bx, y - by) <= br + rad + 4.0 for bx, by, br, _, _ in big):
                continue
            if any(math.hypot(x - fx, y - fy) <= lay.minor_flag_m for fx, fy in flags):
                continue
            out.append((x, y, rad, 1.2, 5.0 + 17.0 * h(i, j, 8)))
    return out


def ceiling_noise(x, y):
    """The ceiling oscillation: 6 cos(2 pi x / 130) cos(2 pi y / 110) + 3 cos(2 pi x / 42) cos(2 pi y / 50),
    even in x and in y."""
    tau = 2.0 * math.pi
    return (6.0 * math.cos(tau * x / 130.0) * math.cos(tau * y / 110.0)
            + 3.0 * math.cos(tau * x / 42.0) * math.cos(tau * y / 50.0))


def noise_weight(lay, x, y):
    """S((d_flag - 25) / 30) S((r - giant_r) / 30): 0 within 25 m of a flag and within giant_r of the
    centre."""
    df = min(math.hypot(x, y - lay.flag_y), math.hypot(x, y + lay.flag_y))
    return ss((df - 25.0) / 30.0) * ss((math.hypot(x, y) - lay.giant_r) / 30.0)


def ceiling_shape(lay, x, y):
    """ceil_z - ceil_bulge S((ceil_rho_out - rho_e) / ceil_rho_run) with rho_e = hypot(ceil_aspect x, y),
    plus the weighted noise: ceil_z out from rho_e = ceil_rho_out, bulging ceil_bulge down inside
    rho_e = ceil_rho_out - ceil_rho_run."""
    rho = math.hypot(lay.ceil_aspect * x, y)
    return (lay.ceil_z - lay.ceil_bulge * ss((lay.ceil_rho_out - rho) / lay.ceil_rho_run)
            + noise_weight(lay, x, y) * ceiling_noise(x, y))


def cone_dilate(src, k):
    """The 8-neighbour chamfer dilation max over s of src(s) - k dist(s), by a forward pass (top-left
    to bottom-right) and a backward pass, with steps 1 and sqrt 2."""
    v = [row[:] for row in src]
    n = len(v)
    kd = k * math.sqrt(2.0)
    for iy in range(n):
        row = v[iy]
        prev = v[iy - 1] if iy > 0 else None
        for ix in range(n):
            best = row[ix]
            if ix > 0:
                best = max(best, row[ix - 1] - k)
            if prev is not None:
                best = max(best, prev[ix] - k)
                if ix > 0:
                    best = max(best, prev[ix - 1] - kd)
                if ix < n - 1:
                    best = max(best, prev[ix + 1] - kd)
            row[ix] = best
    for iy in range(n - 1, -1, -1):
        row = v[iy]
        nxt = v[iy + 1] if iy < n - 1 else None
        for ix in range(n - 1, -1, -1):
            best = row[ix]
            if ix < n - 1:
                best = max(best, row[ix + 1] - k)
            if nxt is not None:
                best = max(best, nxt[ix] - k)
                if ix < n - 1:
                    best = max(best, nxt[ix + 1] - kd)
                if ix > 0:
                    best = max(best, nxt[ix - 1] - kd)
            row[ix] = best
    return v


def ceiling_base(lay, floor, way):
    """The ceiling base cb over the full grid: max(shape, vault), mirrored to exact point symmetry.
    The vault is the tan(60 deg) cone dilation of floor + clearance over the samples inside the
    outline, so cb >= floor + clearance there."""
    n, half = lay.n, lay.half
    req = new_grid(lay, -1e18)
    for iy in range(n):
        y = iy - half
        row = req[iy]
        frow = floor[iy]
        for ix in range(n):
            x = ix - half
            if inside_outline(lay, x, y):
                row[ix] = frow[ix] + clearance(lay, x, y, way)
    vault = cone_dilate(req, TAN60)
    cb = new_grid(lay)
    for iy in range(n):
        y = iy - half
        row = cb[iy]
        vrow = vault[iy]
        for ix in range(n):
            row[ix] = max(ceiling_shape(lay, ix - half, y), vrow[ix])
    mirror(lay, cb)
    return cb


def cb_at(lay, cb, x, y):
    """cb at the grid sample nearest (x, y)."""
    return cb[int(round(y)) + lay.half][int(round(x)) + lay.half]


def clamp_length(lay, st, floor, way, cb):
    x0, y0, rad, p, length = st
    inv = 1.0 / p
    lo_x, hi_x = col_range(lay, x0 - rad, x0 + rad)
    lo_y, hi_y = col_range(lay, y0 - rad, y0 + rad)
    for iy in range(lo_y, hi_y + 1):
        y = iy - lay.half
        for ix in range(lo_x, hi_x + 1):
            x = ix - lay.half
            d = math.hypot(x - x0, y - y0)
            if d >= rad:
                continue
            room = cb[iy][ix] - floor[iy][ix] - clearance(lay, x, y, way)
            cap = room / (1.0 - (d / rad) ** inv)
            if cap < length:
                length = cap
    return (x0, y0, rad, p, length)


def ceiling(lay, floor, way, cb):
    """The ceiling (cb less the deepest stalactite; computed half, then mirrored), and the south
    stalactites with clamped lengths as (giant, arms, clusters, mediums, minors). The giant's
    length is cb(0, 0) - giant_tip_z, unclamped."""
    n, half, mid = lay.n, lay.half, lay.mid
    giant = (0.0, 0.0, lay.giant_r, GIANT_P, cb[mid][mid] - lay.giant_tip_z)
    arm_l = [clamp_length(lay, s, floor, way, cb) for s in arms(lay)]
    clu_l = [clamp_length(lay, s, floor, way, cb) for s in clusters(lay)]
    big = [giant] + arm_l + clu_l + images(arm_l + clu_l)
    med_l = mediums(lay, big, floor, way, cb)
    min_l = [clamp_length(lay, s, floor, way, cb) for s in minors(lay, big + med_l + images(med_l))]
    south = arm_l + clu_l + med_l + min_l
    every = [giant] + south + [(-x, -y, r, p, l) for x, y, r, p, l in south]
    depth = new_grid(lay)
    for x0, y0, rad, p, length in every:
        inv = 1.0 / p
        lo_x, hi_x = col_range(lay, x0 - rad, x0 + rad)
        for iy, y in half_rows(lay, y0 - rad, y0 + rad):
            row = depth[iy]
            hi = min(hi_x, mid) if iy == mid else hi_x
            for ix in range(lo_x, hi + 1):
                d = math.hypot(ix - half - x0, y - y0)
                if d >= rad:
                    continue
                v = length * (1.0 - (d / rad) ** inv)
                if v > row[ix]:
                    row[ix] = v
    ceil = new_grid(lay)
    for iy, y in half_rows(lay, -half, 0):
        row = ceil[iy]
        drow = depth[iy]
        brow = cb[iy]
        for ix in range(n):
            row[ix] = brow[ix] - drow[ix]
    mirror(lay, ceil)
    return ceil, (giant, arm_l, clu_l, med_l, min_l)


# ---- Quantisation and surface sampling ---------------------------------------------------------

def quantise(grid):
    return [[int(math.floor(v * 100.0 + 0.5)) for v in row] for row in grid]


def surface_at(lay, q, x, y):
    """Height in metres of a quantised layer at (x, y) by the engine's two-triangle rule."""
    fx = x + lay.half
    fy = y + lay.half
    i = min(lay.n - 2, max(0, int(math.floor(fx))))
    j = min(lay.n - 2, max(0, int(math.floor(fy))))
    xp = fx - i
    yp = fy - j
    bl = q[j][i] / 100.0
    br = q[j][i + 1] / 100.0
    tl = q[j + 1][i] / 100.0
    tr = q[j + 1][i + 1] / 100.0
    if abs(bl - tr) < abs(br - tl):
        if xp > yp:
            return (1.0 - xp) * bl + (xp - yp) * br + yp * tr
        return (1.0 - yp) * bl + (yp - xp) * tl + xp * tr
    if 1.0 - xp > yp:
        return (1.0 - xp - yp) * bl + xp * br + yp * tl
    return (1.0 - yp) * br + (1.0 - xp) * tl + (xp + yp - 1.0) * tr


def march(lay, q, sx, sy, dx, dy, z):
    """Distance along (dx, dy) from (sx, sy) to the first point where layer q reaches z, found in
    0.05 m steps and bisected to 1 cm; None when the start is already in rock or no point within
    60 m reaches z."""
    if surface_at(lay, q, sx, sy) >= z:
        return None
    prev = 0.0
    k = 1
    while k * 0.05 <= 60.0:
        t = k * 0.05
        if surface_at(lay, q, sx + dx * t, sy + dy * t) >= z:
            lo, hi = prev, t
            while hi - lo > 0.01:
                mid = (lo + hi) / 2.0
                if surface_at(lay, q, sx + dx * mid, sy + dy * mid) >= z:
                    hi = mid
                else:
                    lo = mid
            return hi
        prev = t
        k += 1
    return None


# ---- Crystals ----------------------------------------------------------------------------------

def crystal_specs(lay, stal, cb):
    """The 33 south crystal features as (colour, kind, start or axis (x, y), n azimuth deg, z_a),
    kind 'floor' (march along -n from the start on the floor) or 'flank' (march along n from the
    axis on the ceiling)."""
    giant, arm_l, clu_l, _, _ = stal
    out = []
    for x in lay.crystal_wall_xs:
        out.append((CORE, "floor", (x, lay.crystal_wall_y), 90.0, lay.crystal_high_z))
    for y in lay.crystal_east_ys:
        out.append((CORE, "floor", (lay.crystal_east_x, y), 180.0, lay.crystal_high_z))
    for x, z in lay.crystal_serp:
        out.append((CORE, "floor", (x, lay.crystal_serp_y), 90.0, z))
    for m, (x, y, _, _, length) in enumerate(clu_l):
        tip = cb_at(lay, cb, x, y) - length
        out.append((CORE, "flank", (x, y), 45.0 + 72.0 * m, tip + 0.45 * length))
    for az, frac in ((-30.0, 0.733), (-90.0, 0.469), (-150.0, 0.218)):
        out.append((MERC, "flank", (giant[0], giant[1]), az, lay.giant_tip_z + frac * giant[4]))
    for k, (x, y, _, _, length) in enumerate(arm_l):
        tip = cb_at(lay, cb, x, y) - length
        out.append((MERC, "flank", (x, y), lay.arm_deg[0] + lay.arm_deg[1] * k + 180.0, tip + 0.45 * length))
    for phi in lay.crystal_cliff_phis_deg:
        pr = math.radians(phi)
        r0 = plateau_r(lay, pr) + lay.crystal_cliff_out
        out.append((MERC, "floor", (r0 * math.cos(pr), r0 * math.sin(pr)), phi, lay.crystal_cliff_z))
    return out


def norm_deg(a):
    a = math.fmod(a + 180.0, 360.0)
    if a < 0.0:
        a += 360.0
    return a - 180.0


def crystals(lay, fq, cq, stal, cb):
    """The 66 crystal features (south then images) and the number of blocks whose host was not
    found."""
    south = []
    misses = 0
    for seed, (colour, kind, (sx, sy), az, za) in enumerate(crystal_specs(lay, stal, cb)):
        ar = math.radians(az)
        nx, ny = math.cos(ar), math.sin(ar)
        tx, ty = -ny, nx
        blocks = []
        for j in range(4):
            r = 0.9 - 0.15 * j
            z = za - 2.2 * j
            o = 0.8 * math.sin(1.3 * j + 0.7 * seed)
            bx, by = sx + o * tx, sy + o * ty
            if kind == "floor":
                t = march(lay, fq, bx, by, -nx, -ny, z)
                if t is None:
                    misses += 1
                    t = 0.0
                hx, hy = bx - nx * t, by - ny * t
            else:
                t = march(lay, cq, bx, by, nx, ny, z)
                if t is None:
                    misses += 1
                    t = 0.0
                hx, hy = bx + nx * t, by + ny * t
            cx, cy = hx + 0.3 * r * nx, hy + 0.3 * r * ny
            blocks.append({"kind": "capsule",
                           "center_mm": [round(cx * 1000.0, 1), round(cy * 1000.0, 1), round(z * 1000.0, 1)],
                           "radius_mm": int(round(r * 1000.0)), "half_length_mm": 1600 - 300 * j,
                           "tilt_deg": 30 if j % 2 == 0 else 40, "tilt_toward_deg": round(norm_deg(az), 3)})
        south.append((colour, blocks))
    features = []
    for seed, (colour, blocks) in enumerate(south):
        features.append({"look": "crystal", "seed": seed, "fill_color": colour, "blocks": blocks})
    swap = {id(CORE): DEEP, id(DEEP): CORE, id(MERC): MERC}
    for seed, (colour, blocks) in enumerate(south):
        image = []
        for b in blocks:
            c = b["center_mm"]
            image.append(dict(b, center_mm=[-c[0], -c[1], c[2]],
                              tilt_toward_deg=round(norm_deg(b["tilt_toward_deg"] + 180.0), 3)))
        features.append({"look": "crystal", "seed": len(south) + seed, "fill_color": swap[id(colour)],
                         "blocks": image})
    return features, misses


# ---- Plateau ring and gates --------------------------------------------------------------------

ROCK_GREY = [0.47, 0.46, 0.44, 1.0]
RING_INSET_M = 3.0
RING_AXIS_ABOVE_M = 0.7
GATE_UPRIGHT_ABOVE_M = 6.5
LINTEL_ABOVE_M = 15.5
SUIT_RADIUS_MAX_M = 0.7
RING_POST_M = 1.15
UPRIGHT_HALF_M = (2.0, 1.75)
UPRIGHT_R_M = 0.58
LINTEL_R_M = 0.5
RING_STEP_DEG = 0.05


def ring_point(lay, theta):
    """The ring curve C(theta) = (plateau_r(theta) - 3) (cos theta, sin theta), theta in radians."""
    r = plateau_r(lay, theta) - RING_INSET_M
    return r * math.cos(theta), r * math.sin(theta)


def ring_table(lay):
    """The ring curve's arclength sigma at theta = -180 + 0.05 k degrees, k = 0..7200, as the sum
    of the chords between consecutive steps."""
    out = [0.0]
    px, py = ring_point(lay, -math.pi)
    for k in range(1, int(round(360.0 / RING_STEP_DEG)) + 1):
        x, y = ring_point(lay, math.radians(-180.0 + RING_STEP_DEG * k))
        out.append(out[-1] + math.hypot(x - px, y - py))
        px, py = x, y
    return out


def ring_sigma(table, theta_deg):
    """sigma at theta_deg in [-180, 180], linear between the table's steps."""
    u = (theta_deg + 180.0) / RING_STEP_DEG
    k = min(len(table) - 2, int(u))
    return table[k] + (table[k + 1] - table[k]) * (u - k)


def ring_at(lay, table, sigma):
    """The ring curve's point at arclength sigma: theta linear between the two table steps that
    bracket sigma, then C(theta)."""
    lo, hi = 0, len(table) - 1
    while hi - lo > 1:
        mid = (lo + hi) // 2
        if table[mid] <= sigma:
            lo = mid
        else:
            hi = mid
    t = (sigma - table[lo]) / (table[lo + 1] - table[lo])
    return ring_point(lay, math.radians(-180.0 + RING_STEP_DEG * (lo + t)))


def gate_opening(w_way):
    """A gate's opening between its uprights' inner faces: the way's band 2 w plus 4 m."""
    return 2.0 * w_way + 4.0


def gate_post(lay, theta_deg, w_way, sign):
    """Where the ring meets the upright of a gate at theta_deg on the side sign (-1 lower theta,
    +1 higher), as (edge angle in degrees, end point E, upright centre U).
    With t = (-sin theta, cos theta) the gate's tangent, u = (cos theta, sin theta) its axis and G
    the gate's centre on the ring curve, the edge is the angle (bisected to 1e-9 degrees within 30
    degrees of the gate) where the ring curve is lat = opening / 2 + 4 m + RING_POST_M from the
    gate's axis line, measured along t: RING_POST_M outside the upright's outer face. E is the ring
    curve's point there with its offset along u from G clamped to the flat part of the
    upright's depth (+- (UPRIGHT_HALF_M[1] - UPRIGHT_R_M)), so E always faces the upright's flat
    outer face squarely, never a rounded corner, also where the
    curve bends past the upright's inner face. U = G + sign (opening / 2 + 2) t."""
    half = gate_opening(w_way) / 2.0
    lat = half + 4.0 + RING_POST_M
    tr = math.radians(theta_deg)
    tx, ty = -math.sin(tr), math.cos(tr)
    ux, uy = math.cos(tr), math.sin(tr)
    gx, gy = ring_point(lay, tr)
    lo, hi = 0.0, 30.0
    while hi - lo > 1e-9:
        mid = (lo + hi) / 2.0
        x, y = ring_point(lay, math.radians(theta_deg + sign * mid))
        if abs(x * tx + y * ty) < lat:
            lo = mid
        else:
            hi = mid
    edge = theta_deg + sign * hi
    cx, cy = ring_point(lay, math.radians(edge))
    rho = min(UPRIGHT_HALF_M[1] - UPRIGHT_R_M, max(UPRIGHT_R_M - UPRIGHT_HALF_M[1], (cx - gx) * ux + (cy - gy) * uy))
    return (edge, (gx + sign * lat * tx + rho * ux, gy + sign * lat * ty + rho * uy),
            (gx + sign * (half + 2.0) * tx, gy + sign * (half + 2.0) * ty))


def post_gap(seg, radius, theta_deg, upright):
    """Plan distance from a stone (axis seg, radius) to the rounded upright centred at upright of
    the gate at theta_deg: the least distance of 33 evenly spaced axis points to the upright's
    footprint (a 2 UPRIGHT_HALF_M rectangle with corners rounded at UPRIGHT_R_M), less the radius. Negative when the stone overlaps the upright."""
    tr = math.radians(theta_deg)
    tx, ty = -math.sin(tr), math.cos(tr)
    (ax, ay), (bx, by) = seg
    best = 1e18
    for k in range(33):
        px = ax + (bx - ax) * k / 32.0 - upright[0]
        py = ay + (by - ay) * k / 32.0 - upright[1]
        best = min(best, math.hypot(max(0.0, abs(px * tx + py * ty) - (UPRIGHT_HALF_M[0] - UPRIGHT_R_M)),
                                    max(0.0, abs(px * ty - py * tx) - (UPRIGHT_HALF_M[1] - UPRIGHT_R_M)))
                   - UPRIGHT_R_M)
    return best - radius


def segment_gap(a, b):
    """Plan distance between two segments ((x0, y0), (x1, y1)) that do not cross: the least
    distance from an end of one to the other."""
    def point_seg(px, py, seg):
        (ax, ay), (bx, by) = seg
        dx, dy = bx - ax, by - ay
        l2 = dx * dx + dy * dy
        t = 0.0 if l2 == 0.0 else min(1.0, max(0.0, ((px - ax) * dx + (py - ay) * dy) / l2))
        return math.hypot(px - ax - t * dx, py - ay - t * dy)

    return min(point_seg(a[0][0], a[0][1], b), point_seg(a[1][0], a[1][1], b),
               point_seg(b[0][0], b[0][1], a), point_seg(b[1][0], b[1][1], a))


RING_WAVE_M = 1.0
RING_WAVE_SCALE_M = 15.0
RING_WAVE_TAPER_M = 6.0
WIDE_GAP_M = (2.0, 3.5)
WIDE_PER_M = 60.0


def ring_spec(a, length):
    n_wide = max(1, int(length // WIDE_PER_M))
    best = None
    n = n_wide + 1
    while True:
        spec = [((0.75 + 0.30 * h(i, a, 91)) if i in (0, n - 1) else (0.75 + 0.50 * h(i, a, 91)),
                 2.0 + 3.0 * h(i, a, 93), 0.10 + 0.30 * h(i, a, 94)) for i in range(n)]
        wide = sorted({min(n - 2, int((k + 0.2 + 0.6 * h(k, a, 97)) * (n - 1) / n_wide)) for k in range(n_wide)})
        gaps = [WIDE_GAP_M[0] + (WIDE_GAP_M[1] - WIDE_GAP_M[0]) * h(j, a, 96) if j in wide else spec[j][2]
                for j in range(n - 1)]
        need = sum(l for _, l, _ in spec) + sum(spec[j][0] + gaps[j] + spec[j + 1][0] for j in range(n - 1))
        if need > length:
            return best
        if len(wide) == n_wide:
            best = (spec, gaps, wide)
        n += 1


def ring_stones(lay):
    """The south ring stones as rock features over the three arcs (Construction "Ring"), and the
    ring guard's figures (n_min, f_min, gap_min, gap_max, post_min, post_max, sink_min, wide_min,
    wide_max): the least stone count of an arc (0 when an arc holds none), the least length scale
    f, the closed joints' least and largest plan gap, the end stones' least and largest plan gap to
    their uprights, the least sink of a stone's underside under the plateau, and the walk-through
    joints' least and largest plan gap, all in m."""
    table = ring_table(lay)
    wave = Noise1(95, int(table[-1] / RING_WAVE_SCALE_M) + 2)
    gates_at = lay.gates
    posts = [(gate_post(lay, theta, w, -1.0), gate_post(lay, theta, w, 1.0)) for theta, w in gates_at]
    chute_image = posts[2][1]
    arcs = [((chute_image[0] - 180.0, (-chute_image[1][0], -chute_image[1][1]),
              (-chute_image[2][0], -chute_image[2][1])), gates_at[2][0] - 180.0, posts[0][0], gates_at[0][0]),
            (posts[0][1], gates_at[0][0], posts[1][0], gates_at[1][0]),
            (posts[1][1], gates_at[1][0], posts[2][0], gates_at[2][0])]
    features = []
    n_min, f_min = 10 ** 9, 1e18
    gap_min, gap_max, wide_min, wide_max = 1e18, -1e18, 1e18, -1e18
    post_min, post_max, sink_min = 1e18, -1e18, 1e18
    for a, (first, first_theta, last, last_theta) in enumerate(arcs):
        sig0 = ring_sigma(table, first[0])
        sig1 = ring_sigma(table, last[0])
        length = sig1 - sig0
        got = ring_spec(a, length)
        if got is None:
            n_min = 0
            continue
        spec, gaps, wide = got
        n_min = min(n_min, len(spec))
        joints = sum(spec[j][0] + gaps[j] + spec[j + 1][0] for j in range(len(spec) - 1))
        f = (length - joints) / sum(l for _, l, _ in spec)
        f_min = min(f_min, f)

        def at(sigma):
            x, y = ring_at(lay, table, sigma)
            rr = math.hypot(x, y)
            j = RING_WAVE_M * (2.0 * wave(sigma / RING_WAVE_SCALE_M) - 1.0) * ss(
                min(sigma - sig0, sig1 - sigma) / RING_WAVE_TAPER_M)
            return x * (rr + j) / rr, y * (rr + j) / rr

        sigma = sig0
        prev = None
        for i, (r, l, _) in enumerate(spec):
            p0 = first[1] if i == 0 else at(sigma)
            p1 = last[1] if i == len(spec) - 1 else at(sigma + f * l)
            if prev is not None:
                gap = segment_gap(prev[0], (p0, p1)) - prev[1] - r
                if (i - 1) in wide:
                    wide_min, wide_max = min(wide_min, gap), max(wide_max, gap)
                else:
                    gap_min, gap_max = min(gap_min, gap), max(gap_max, gap)
            prev = ((p0, p1), r)
            ends = []
            if i == 0:
                ends.append(post_gap((p0, p1), r, first_theta, first[2]))
            if i == len(spec) - 1:
                ends.append(post_gap((p0, p1), r, last_theta, last[2]))
            post_min = min([post_min] + ends)
            post_max = max([post_max] + ends)
            sink_min = min(sink_min, lay.plateau_z - (lay.ring_axis_z - r))
            features.append({"look": "rock", "fill_color": ROCK_GREY,
                             "center_mm": [round((p0[0] + p1[0]) * 500.0, 1), round((p0[1] + p1[1]) * 500.0, 1),
                                           mm(lay.ring_axis_z)],
                             "radius_mm": mm(r), "half_length_mm": mm(math.hypot(p1[0] - p0[0], p1[1] - p0[1]) / 2.0),
                             "tilt_deg": 90,
                             "tilt_toward_deg": round(math.degrees(math.atan2(p1[1] - p0[1], p1[0] - p0[0])), 3)})
            if i + 1 < len(spec):
                sigma += f * l + r + gaps[i] + spec[i + 1][0]
    return features, (n_min, f_min, gap_min, gap_max, post_min, post_max, sink_min,
                      wide_min, wide_max)


def _local(cx, cy, yaw_deg, lx, ly):
    """The plan point at local (lx, ly) in the frame centred at (cx, cy) and turned by yaw_deg."""
    a = math.radians(yaw_deg)
    return cx + lx * math.cos(a) - ly * math.sin(a), cy + lx * math.sin(a) + ly * math.cos(a)


def rounded_upright(lay, cx, cy, yaw):
    """The six blocks of a gate upright centred at (cx, cy, gate_upright_z), 15 m tall, yawed by yaw: box A
    (half UPRIGHT_HALF_M[0] x UPRIGHT_HALF_M[1] - r x 7.5 m), box B (half UPRIGHT_HALF_M[0] - r x
    UPRIGHT_HALF_M[1] x 7.5 m), then four upright frustums of radius r = UPRIGHT_R_M at local
    (+-(hx - r), +-(hy - r)) in the order (-,-), (-,+), (+,-), (+,+): a 4 x 3.5 m footprint with
    corners rounded at r."""
    hx, hy, r = UPRIGHT_HALF_M[0], UPRIGHT_HALF_M[1], UPRIGHT_R_M
    c = [round(cx * 1000.0, 1), round(cy * 1000.0, 1), mm(lay.gate_upright_z)]
    out = [{"kind": "box", "center_mm": c, "half_mm": [mm(hx), mm(hy - r), 7500], "yaw_deg": yaw},
           {"kind": "box", "center_mm": list(c), "half_mm": [mm(hx - r), mm(hy), 7500], "yaw_deg": yaw}]
    for sx in (-1.0, 1.0):
        for sy in (-1.0, 1.0):
            px, py = _local(cx, cy, yaw, sx * (hx - r), sy * (hy - r))
            out.append({"kind": "frustum", "center_mm": [round(px * 1000.0, 1), round(py * 1000.0, 1), mm(lay.gate_upright_z)],
                        "bottom_radius_mm": mm(r), "top_radius_mm": mm(r), "half_height_mm": 7500})
    return out


def rounded_lintel(lay, cx, cy, yaw, half_len):
    """The six blocks of a gate lintel centred at (cx, cy, lintel_z), yawed by yaw, half_len along
    the yaw: box A (half half_len x 1.75 x 1.5 - r m), box B (half half_len x 1.75 - r x 1.5 m),
    then four lying capsules of radius r = LINTEL_R_M and half length half_len - r along the yaw at
    local y +-(1.75 - r) and z lintel_z +- (1.5 - r) in the order (y-, z-), (y-, z+), (y+, z-),
    (y+, z+): a 3 m tall beam with its four long edges rounded at r."""
    hy, hz, r = UPRIGHT_HALF_M[1], 1.5, LINTEL_R_M
    c = [round(cx * 1000.0, 1), round(cy * 1000.0, 1), mm(lay.lintel_z)]
    out = [{"kind": "box", "center_mm": c, "half_mm": [mm(half_len), mm(hy), mm(hz - r)], "yaw_deg": yaw},
           {"kind": "box", "center_mm": list(c), "half_mm": [mm(half_len), mm(hy - r), mm(hz)], "yaw_deg": yaw}]
    for sy in (-1.0, 1.0):
        for sz in (-1.0, 1.0):
            px, py = _local(cx, cy, yaw, 0.0, sy * (hy - r))
            out.append({"kind": "capsule",
                        "center_mm": [round(px * 1000.0, 1), round(py * 1000.0, 1), mm(lay.lintel_z + sz * (hz - r))],
                        "radius_mm": mm(r), "half_length_mm": mm(half_len - r), "tilt_deg": 90,
                        "tilt_toward_deg": yaw})
    return out


def gates(lay):
    """The south gates (ramp, spur, chute) as rock features of 18 blocks: two rounded uprights 4 m
    along the tangent, 3.5 m deep and 15 m high about gate_upright_z, their inner faces the opening apart (blocks
    0..5 and 6..11, see rounded_upright), then a rounded 3 m lintel about lintel_z spanning both
    uprights' outer faces (blocks 12..17, see rounded_lintel); centred on the ring curve at the
    gate's angle and yawed along its tangent."""
    out = []
    for theta, w_way in lay.gates:
        tr = math.radians(theta)
        gx, gy = ring_point(lay, tr)
        tx, ty = -math.sin(tr), math.cos(tr)
        half = gate_opening(w_way) / 2.0
        yaw = round(norm_deg(theta + 90.0), 3)
        blocks = []
        for side in (-1.0, 1.0):
            blocks += rounded_upright(lay, gx + side * (half + 2.0) * tx, gy + side * (half + 2.0) * ty, yaw)
        blocks += rounded_lintel(lay, gx, gy, yaw, half + 4.0)
        out.append({"look": "rock", "fill_color": ROCK_GREY, "blocks": blocks})
    return out


FLOOR_FILL = [0.42, 0.33, 0.24, 1.0]
FLOOR_FADE = [0.50, 0.49, 0.47, 1.0]
CEIL_FILL = [0.36, 0.35, 0.33, 1.0]
CEIL_FADE = [0.30, 0.25, 0.20, 1.0]
CLIFF_HALF_M = 4.5
CLIFF_BACK_M = 3.0
CLIFF_END_M = 2.0
CLIFF_TOL_M = 0.5


def faded_ceiling_fill(lay, z):
    """The ceiling layer's colour at height z in m: its fill mixed linearly toward its fade colour
    from the fade's start height to its full height, components rounded to 3 decimals."""
    lo, hi = lay.ceil_fade_m
    t = min(1.0, max(0.0, (z - lo) / (hi - lo)))
    return [round(a + (b - a) * t, 3) for a, b in zip(CEIL_FILL, CEIL_FADE)]


def faded_floor_fill(lay, z):
    """The floor layer's colour at height z in m: its fill mixed linearly toward its fade colour
    from the fade's start height to its full height, components rounded to 3 decimals."""
    lo, hi = lay.floor_fade_m
    t = min(1.0, max(0.0, (z - lo) / (hi - lo)))
    return [round(a + (b - a) * t, 3) for a, b in zip(FLOOR_FILL, FLOOR_FADE)]


def polyline_at(verts, s):
    """The plan point of a polyline [(x, y, ...)] at arclength s from its first vertex."""
    s_at = arclengths([(v[0], v[1]) for v in verts])
    k = 0
    while k < len(verts) - 2 and s_at[k + 1] < s:
        k += 1
    t = (s - s_at[k]) / (s_at[k + 1] - s_at[k])
    return verts[k][0] + (verts[k + 1][0] - verts[k][0]) * t, verts[k][1] + (verts[k + 1][1] - verts[k][1]) * t


def cliffs(lay, fq, ps):
    """The south cliff bands (west, east) as cliff features lying in the gangway walls, and the
    guard figures (least floor height along the bands' back faces, least along their front faces).
    Per site of cliff_sites (gangway, arclengths, inward normal n) and arclength s with q the centreline point:
    u_b is the smallest u >= 5 m in 0.25 m steps where the quantised floor at q + u n is at most
    CLIFF_BACK_M over the band's top, and the band's point is q + (u_b + CLIFF_HALF_M) n, the
    first and the last point CLIFF_END_M less far, so the band's ends turn into the wall. The band
    is CLIFF_HALF_M either side of the line through its points between cliff_z: its back face
    follows the wall's contour CLIFF_BACK_M over its top, so the top dies into the wall with no
    slot behind it, and only its ledge and downhill face show. Its colour is the floor layer's
    faded tone midway up the shown face (top less 7.5 m).
    Back face samples: every metre along each segment's edge on the gangway's side and, at each end
    point, the arc of radius CLIFF_HALF_M within 45 degrees of -n; front face samples the same on
    the cave's side."""
    bottom, top = lay.cliff_z
    out = []
    back_min, front_min = 1e18, 1e18
    for name, stations, (nx, ny) in lay.cliff_sites:
        verts = [p for p in ps if p[0] == name][0][1]
        points = []
        for i, s in enumerate(stations):
            qx, qy = polyline_at(verts, s)
            u = 5.0
            while surface_at(lay, fq, qx + u * nx, qy + u * ny) > top + CLIFF_BACK_M:
                u += 0.25
            u += CLIFF_HALF_M - (CLIFF_END_M if i in (0, len(stations) - 1) else 0.0)
            points.append([mm(qx + u * nx), mm(qy + u * ny)])
        for side in (-1.0, 1.0):
            worst = 1e18
            for (ax, ay), (bx, by) in zip(points, points[1:]):
                ax, ay, bx, by = ax / 1000.0, ay / 1000.0, bx / 1000.0, by / 1000.0
                length = math.hypot(bx - ax, by - ay)
                ex, ey = (ay - by) / length, (bx - ax) / length
                if (ex * nx + ey * ny) * side < 0.0:
                    ex, ey = -ex, -ey
                for k in range(int(length) + 1):
                    t = min(1.0, k / length)
                    worst = min(worst, surface_at(lay, fq, ax + (bx - ax) * t + CLIFF_HALF_M * ex,
                                                  ay + (by - ay) * t + CLIFF_HALF_M * ey))
            for px, py in (points[0], points[-1]):
                for deg in (-45.0, -30.0, -15.0, 0.0, 15.0, 30.0, 45.0):
                    c, sn = math.cos(math.radians(deg)), math.sin(math.radians(deg))
                    dx, dy = side * (nx * c - ny * sn), side * (nx * sn + ny * c)
                    worst = min(worst, surface_at(lay, fq, px / 1000.0 + CLIFF_HALF_M * dx, py / 1000.0 + CLIFF_HALF_M * dy))
            if side < 0.0:
                back_min = min(back_min, worst)
            else:
                front_min = min(front_min, worst)
        out.append({"look": "cliff", "fill_color": faded_floor_fill(lay, top - 7.5), "points_mm": points,
                    "half_width_mm": mm(CLIFF_HALF_M), "z_mm": [mm(bottom), mm(top)]})
    return out, (back_min, front_min)


WEDGE_DEPTH_M = 5.0


# ISSUE 26-12-06-30 the wedge reads as a stone pillar, not as part of the cave wall
def wedge(lay, cq):
    """The south wedge: one 45-degree-yawed rock box centred at (0, wedge_y) whose plan apex lies
    WEDGE_DEPTH_M north of it, pointing at the team-1 flag; bottom wedge_bottom_z, top 0.5 m over the
    highest ceiling sample in its footprint and inside the cave outline (y >= -outline_half - 1 m,
    -431 m in stalactite_layout), rounded up to 0.1 m, so its top is
    hidden in the ceiling; fill the ceiling layer's faded colour at the box's mid height, the tone of
    the wall around it."""
    a = WEDGE_DEPTH_M / math.sqrt(2.0)
    top = -1e18
    reach = WEDGE_DEPTH_M + 0.5
    span = int(math.ceil(reach))
    cy = int(round(lay.wedge_y))
    for iy in range(cy - span + lay.half, cy + span + lay.half + 1):
        y = iy - lay.half
        for ix in range(-span + lay.half, span + lay.half + 1):
            x = ix - lay.half
            if abs(x) + abs(y - lay.wedge_y) <= reach and y >= -lay.outline_half - 1.0:
                top = max(top, cq[iy][ix] / 100.0)
    top = math.ceil(top * 10.0) / 10.0 + 0.5
    bottom = lay.wedge_bottom_z
    return ({"look": "rock", "fill_color": faded_ceiling_fill(lay, (top + bottom) / 2.0),
             "blocks": [{"kind": "box", "center_mm": [0, mm(lay.wedge_y), mm((top + bottom) / 2.0)],
                         "half_mm": [mm(a), mm(a), mm((top - bottom) / 2.0)], "yaw_deg": 45}]})


def image_feature(f):
    """The point image of a rock or cliff feature: centres and points at (-x, -y), a capsule's
    tilt heading and a box's yaw turned by 180 degrees; in a block list each block's yaw and tilt
    heading are turned where present, so a frustum block only moves its centre."""
    out = dict(f)
    if "center_mm" in f:
        c = f["center_mm"]
        out["center_mm"] = [0.0 - c[0], 0.0 - c[1], c[2]]
        out["tilt_toward_deg"] = round(norm_deg(f["tilt_toward_deg"] + 180.0), 3)
    if "blocks" in f:
        def image_block(b):
            q = dict(b, center_mm=[0.0 - b["center_mm"][0], 0.0 - b["center_mm"][1], b["center_mm"][2]])
            if "yaw_deg" in b:
                q["yaw_deg"] = round(norm_deg(b["yaw_deg"] + 180.0), 3)
            if "tilt_toward_deg" in b:
                q["tilt_toward_deg"] = round(norm_deg(b["tilt_toward_deg"] + 180.0), 3)
            return q

        out["blocks"] = [image_block(b) for b in f["blocks"]]
    if "points_mm" in f:
        out["points_mm"] = image_points(f["points_mm"])
    return out


def with_images(crystal_features, south):
    """The manifest's feature list: the crystals, the south rock and cliff features, then their
    images in the same order, every added feature seeded with its index in the list."""
    out = list(crystal_features)
    for f in south + [image_feature(f) for f in south]:
        out.append(dict(f, seed=len(out)))
    return out


# ---- Manifest ----------------------------------------------------------------------------------

def mm(v):
    return int(round(v * 1000.0))


def image_points(points):
    return [[-x, -y] for x, y in points]


def rect_ccw(x0, x1, y0, y1):
    return [[mm(x0), mm(y0)], [mm(x1), mm(y0)], [mm(x1), mm(y1)], [mm(x0), mm(y1)]]


def manifest(lay, features):
    bx, by, bz = lay.box_center
    box = {"kind": "box", "center_mm": [mm(bx), mm(by), mm(bz)], "half_mm": [mm(v) for v in lay.box_half],
           "yaw_deg": 0, "top_inset_mm": [0, 0, 0, mm(lay.box_top_inset)]}
    box_image = dict(box, center_mm=[mm(-bx), mm(-by), mm(bz)], yaw_deg=180)
    notch = [[mm(x), mm(y)] for x, y in lay.spawn_notch]
    zones = [rect_ccw(*lay.spawn_strips[0]), notch, rect_ccw(*lay.spawn_strips[1])]
    span = [mm(lay.spawn_z[0]), mm(lay.spawn_z[1])]
    spawn = [{"shape": "polygon", "points_mm": z, "team": 1, "z_span_mm": list(span)} for z in zones]
    spawn += [{"shape": "polygon", "points_mm": image_points(z), "team": 2, "z_span_mm": list(span)}
              for z in zones]
    pool = [[mm(lay.pool_r * math.cos(2.0 * math.pi * k / 32)), mm(lay.pool_r * math.sin(2.0 * math.pi * k / 32))]
            for k in range(32)]
    name = lay.name
    return {
        "name": name,
        "cell_size_mm": 1000,
        "layers": [
            {"heightmap": name + "_layer0.png", "z_zero_mm": 0, "z_step_mm": Z_STEP_MM,
             "fill_color": FLOOR_FILL, "grid_color": [0.30, 0.24, 0.17, 0.35],
             "height_line_color": [0.26, 0.20, 0.14, 0.45], "fade_color": FLOOR_FADE,
             "fade_heights_mm": [mm(lay.floor_fade_m[0]), mm(lay.floor_fade_m[1])]},
            {"heightmap": name + "_layer1.png", "z_zero_mm": 0, "z_step_mm": Z_STEP_MM,
             "fill_color": CEIL_FILL, "grid_color": [0.25, 0.24, 0.22, 0.30],
             "height_line_color": [0.22, 0.21, 0.19, 0.40], "fade_color": CEIL_FADE,
             "fade_heights_mm": [mm(lay.ceil_fade_m[0]), mm(lay.ceil_fade_m[1])]},
            {"heightmap": name + "_layer2.png", "z_zero_mm": 0, "z_step_mm": Z_STEP_MM,
             "fill_color": [0.36, 0.35, 0.33, 1.0], "grid_color": [0.25, 0.24, 0.22, 0.30],
             "height_line_color": [0.22, 0.21, 0.19, 0.40], "fade_color": [0.30, 0.25, 0.20, 1.0],
             "fade_heights_mm": [mm(lay.ceil_fade_m[0]), mm(lay.ceil_fade_m[1])]},
        ],
        "spawn_layer": 0,
        # ISSUE 26-11-29-08 ubd_stalactite minimap: gangways merge into the wall ring
        "overview_layer": 0,
        "structure_fill_color": [0.47, 0.46, 0.44, 1.0],
        "structure_grid_color": [0.30, 0.29, 0.27, 0.35],
        "structure_outline_color": [0.20, 0.19, 0.18, 0.8],
        "structures": [box, box_image],
        "features": features,
        "terrain_paints": [{"layers": [0], "points_mm": pool, "fill_color": [0.60, 0.07, 0.10, 0.90],
                            "grid_color": [0.85, 0.20, 0.20, 0.40]}],
        "spawn_zones": spawn,
        "objectives": [
            {"kind": "flag_stand", "team": 1, "position_mm": [0, mm(-lay.flag_y), mm(lay.flag_z)],
             "ground_relative": False},
            {"kind": "flag_stand", "team": 2, "position_mm": [0, mm(lay.flag_y), mm(lay.flag_z)],
             "ground_relative": False},
            {"kind": "flag_stand", "team": 0, "position_mm": [0, 0, mm(lay.pool_z)], "ground_relative": False},
        ],
        "modes": ["one_flag", "two_flag"],
        "skybox": {"stars": False,
                   "sun": {"azimuth_deg": 40, "elevation_deg": 65, "diameter_deg": 0, "color": [0.95, 0.90, 0.82],
                           "intensity": 0.8, "ambient": 0.75}},
    }


def png16_bytes(q):
    n = len(q)

    def chunk(tag, data):
        body = tag + data
        return struct.pack(">I", len(data)) + body + struct.pack(">I", zlib.crc32(body) & 0xFFFFFFFF)
    ihdr = struct.pack(">IIBBBBB", n, n, 16, 0, 0, 0, 0)
    raw = bytearray()
    for iy in range(n - 1, -1, -1):
        row = array.array("H", q[iy])
        if sys.byteorder == "little":
            row.byteswap()
        raw += b"\x00" + row.tobytes()
    return (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", ihdr) + chunk(b"IDAT", zlib.compress(bytes(raw), 9))
            + chunk(b"IEND", b""))


# ---- Sight lines -------------------------------------------------------------------------------

def lattice(x0, x1, y0, y1, step=12.0):
    """nx = max(1, floor(width / step)) columns at x0 + (i + 0.5) width / nx, the same in y."""
    nx = max(1, int((x1 - x0) // step))
    ny = max(1, int((y1 - y0) // step))
    return [(x0 + (i + 0.5) * (x1 - x0) / nx, y0 + (j + 0.5) * (y1 - y0) / ny) for i in range(nx) for j in range(ny)]


def in_box_plan(lay, x, y):
    """Whether (x, y) lies in an overhang box rectangle |x| <= box_half[0], los_box_y[0] <= |y| <=
    los_box_y[1] (31 m, 352 to 370 m in stalactite_layout)."""
    return abs(x) <= lay.box_half[0] and lay.los_box_y[0] <= abs(y) <= lay.los_box_y[1]


def ground(lay, fq, x, y):
    """The floor by the two-triangle rule, at least flag_z inside a box rectangle."""
    z = surface_at(lay, fq, x, y)
    if in_box_plan(lay, x, y):
        z = max(z, lay.flag_z)
    return z


def clear(lay, fq, cq, a, b):
    """Whether none of the points k / n of segment a -> b, k = 1..n-1, n = floor(|b - a|), has
    z >= ceiling, z <= floor or lies inside a box (z in los_box_z over a box rectangle)."""
    ax, ay, az = a
    bx, by, bz = b
    n = int(math.sqrt((bx - ax) ** 2 + (by - ay) ** 2 + (bz - az) ** 2))
    z_lo, z_hi = lay.los_box_z
    for k in range(1, n):
        t = k / n
        x = ax + (bx - ax) * t
        y = ay + (by - ay) * t
        z = az + (bz - az) * t
        if z >= surface_at(lay, cq, x, y) or z <= surface_at(lay, fq, x, y):
            return False
        if z_lo <= z <= z_hi and in_box_plan(lay, x, y):
            return False
    return True


def sight_lines(lay, fq, cq):
    """(bastion pct, spawn pct): the visible share of the pairs (team-1 spawn, bastion and flag
    points) x (team-2 bastion points and flag), and of (team-1 spawn points) x (team-2 spawn
    points). An observer's eye is ground + 2 m; a team-2 point's body is ground + 1 m and + 2 m; the
    team-2 flag is (0, flag_y) at flag_z + 0.5, 1.5 and 3 m. A pair is visible when a segment from the
    eye to any target point is clear. Team 2 -> team 1 is the same by point symmetry."""
    spawn = [p for r in lay.spawn_rects for p in lattice(*r)]
    bastion = lattice(*lay.bastion_main)

    def eye(p):
        return (p[0], p[1], ground(lay, fq, p[0], p[1]) + 2.0)

    def body(p):
        x, y = -p[0], -p[1]
        z = ground(lay, fq, x, y)
        return [(x, y, z + 1.0), (x, y, z + 2.0)]

    fy, fz = lay.flag_y, lay.flag_z
    flag_t = [(0.0, fy, fz + 0.5), (0.0, fy, fz + 1.5), (0.0, fy, fz + 3.0)]

    def share(observers, targets):
        vis = 0
        for p in observers:
            e = eye(p)
            for tgt in targets:
                if any(clear(lay, fq, cq, e, q) for q in tgt):
                    vis += 1
        return 100.0 * vis / (len(observers) * len(targets))

    return (share(spawn + bastion + [(0.0, -fy)], [body(p) for p in bastion] + [flag_t]),
            share(spawn, [body(p) for p in spawn]))


# ---- Guards and build --------------------------------------------------------------------------

def ramp_steepest(ps):
    ramp = [p for p in ps if p[0] == "ramp"][0][1]
    worst = 0.0
    for (ax, ay, za, _), (bx, by, zb, _) in zip(ramp, ramp[1:]):
        worst = max(worst, abs(za - zb) / math.hypot(bx - ax, by - ay))
    return worst


def interp(lay, grid, x, y):
    """A float grid at (x, y) by bilinear interpolation of its four surrounding samples."""
    fx = x + lay.half
    fy = y + lay.half
    i = min(lay.n - 2, max(0, int(math.floor(fx))))
    j = min(lay.n - 2, max(0, int(math.floor(fy))))
    xp = fx - i
    yp = fy - j
    lo = grid[j][i] + (grid[j][i + 1] - grid[j][i]) * xp
    hi = grid[j + 1][i] + (grid[j + 1][i + 1] - grid[j + 1][i]) * xp
    return lo + (hi - lo) * yp


def walked_line_misses(lay, floor, ps):
    """The number of south walked-line samples of ramp, chute, spur and the serpentine strips where
    the float floor (bilinear between samples) is more than 0.05 m off the way's profile height.
    A path sample within 1 m of the serpentine block is left out: the block is written over the
    paths, so the spur's first metres carry strip 7's landing height, and the strips are sampled
    on their own."""
    misses = 0
    sx0, sx1 = lay.serp_x
    sy0, sy1 = lay.serp_y
    for x, y, z, w in walked_lines(lay, [p for p in ps if p[4] is None]):
        if w != SERP_STRIP_M / 2.0 and in_rect(x, y, sx0 - 1.0, sx1 + 1.0, sy0 - 1.0, sy1 + 1.0):
            continue
        if abs(interp(lay, floor, x, y) - z) > 0.05:
            misses += 1
    return misses


def build(lay):
    """(outputs by file name, stats) for layout lay; main writes the outputs to or checks them in
    lay.out_dir."""
    ctx = Ctx(lay)
    n, half = lay.n, lay.half
    floor, way, ps = floor_pre(ctx)
    walked = walked_line_misses(lay, floor, ps)
    tau_all = [t for p in ps if p[4] is not None for t in p[4].taus[:p[4].metres]]
    bowl_slope, bowl_counter = bowl_guard(ctx, floor)
    cb = ceiling_base(lay, floor, way)
    ceil, stal = ceiling(lay, floor, way, cb)
    for iy in range(n):
        y = iy - half
        for ix in range(n):
            if not inside_outline(lay, ix - half, y):
                floor[iy][ix] = ceil[iy][ix]
    fq = quantise(floor)
    cq = quantise(ceil)
    tq = [[int(lay.roof_z * 100.0)] * n for _ in range(n)]
    order = 0
    clamps = 0
    min_path = 1e9
    for iy in range(n):
        y = iy - half
        frow, crow, wrow = fq[iy], cq[iy], way[iy]
        for ix in range(n):
            if frow[ix] > crow[ix] or crow[ix] > tq[iy][ix]:
                order += 1
            if not (0 <= frow[ix] <= 65535 and 0 <= crow[ix] <= 65535 and tq[iy][ix] <= 65535):
                clamps += 1
            if wrow[ix] and inside_outline(lay, ix - half, y):
                min_path = min(min_path, (crow[ix] - frow[ix]) / 100.0)
    features, misses = crystals(lay, fq, cq, stal, cb)
    stones, ring = ring_stones(lay)
    cliff_features, cliff_faces = cliffs(lay, fq, ps)
    wedge_feature = wedge(lay, cq)
    south = stones + gates(lay) + cliff_features + [wedge_feature]
    los_bastion, los_spawn = sight_lines(lay, fq, cq)
    stats = {"order": order, "clamps": clamps, "min_path": min_path, "misses": misses,
             "minors": 2 * len(stal[4]), "mediums": 2 * len(stal[3]), "crystals": len(features), "ring": ring, "cliff_faces": cliff_faces,
             "ring_stones": 2 * len(stones), "ramp": ramp_steepest(ps),
             "bowl_slope": bowl_slope, "bowl_counter": bowl_counter,
             "los_bastion": los_bastion, "los_spawn": los_spawn, "walked": walked,
             "lip_tau": sum(tau_all) / len(tau_all)}
    outputs = {lay.name + ".json": (json.dumps(manifest(lay, with_images(features, south)), indent=2) + "\n").encode(),
               lay.name + "_layer0.png": png16_bytes(fq), lay.name + "_layer1.png": png16_bytes(cq),
               lay.name + "_layer2.png": png16_bytes(tq)}
    return outputs, stats


def guard_failure(lay, stats):
    """The first failed generator guard of a built layout as the message after 'refusing to write: ',
    or None when every guard passes."""
    n_min, f_min, gap_min, gap_max, post_min, post_max, sink_min, wide_min, wide_max = stats["ring"]
    if (n_min < 1 or f_min < 1.0 or gap_min < 0.05 or gap_max > 0.55 or wide_min < 1.8 or wide_max > 3.7
            or post_min < 0.05 or post_max > 0.4
            or lay.ring_axis_z < lay.plateau_z + SUIT_RADIUS_MAX_M or sink_min < 0.05 - 1e-9):
        return ("ring guard failed (least arc count {}, least scale {:.3f}, "
                    "gaps {:.3f} to {:.3f} m, wide {:.3f} to {:.3f} m, post gaps {:.3f} to {:.3f} m, axis {:.2f} m, least sink {:.3f} m)".format(
                    n_min, f_min, gap_min, gap_max, wide_min, wide_max, post_min, post_max, lay.ring_axis_z, sink_min))
    if stats["walked"] > 0:
        return ("walked-line guard failed ({} samples)".format(stats["walked"]))
    if stats["order"] > 0:
        return ("layer order guard failed ({} samples)".format(stats["order"]))
    if stats["clamps"] > 0:
        return ("quantisation guard failed ({} samples)".format(stats["clamps"]))
    if stats["ramp"] > TAN_RAMP:
        return ("ramp guard failed (steepest step {:.2f} deg)".format(
                math.degrees(math.atan(stats["ramp"]))))
    if stats["misses"] > 0:
        return ("crystal guard failed ({} blocks without a host within 60 m)".format(
                stats["misses"]))
    if stats["bowl_slope"] > 60.0 or stats["bowl_counter"] > 0:
        return ("bowl guard failed (max slope {:.1f} deg, counter-slope samples {})".format(
                stats["bowl_slope"], stats["bowl_counter"]))
    if stats["los_bastion"] > 1.0 or stats["los_spawn"] > 25.0:
        return ("sight-line guard failed (bastion {:.2f} %, spawn {:.2f} %)".format(
                stats["los_bastion"], stats["los_spawn"]))
    back_min, front_min = stats["cliff_faces"]
    if back_min < lay.cliff_z[1] - CLIFF_TOL_M or front_min < lay.cliff_z[0]:
        return ("cliff guard failed (least floor at a back face {:.2f} m, "
                    "at a front face {:.2f} m)".format(back_min, front_min))
    return None


LAYOUTS = (stalactite_layout, stalactite_s_layout)


def main():
    built = []
    for make in LAYOUTS:
        lay = make()
        outputs, stats = build(lay)
        built.append((lay, outputs, stats))
    for lay, outputs, stats in built:
        print(lay.name + ": minors {}, mediums {}, crystals {}, min_clearance_path_m {:.2f}, los_bastion_pct {:.2f}, "
              "los_spawn_pct {:.2f}, bowl_slope_max_deg {:.1f}, ring_stones {}, lip_tau_mean {:.3f}".format(
                  stats["minors"], stats["mediums"], stats["crystals"], stats["min_path"], stats["los_bastion"],
                  stats["los_spawn"], stats["bowl_slope"], stats["ring_stones"], stats["lip_tau"]))
    for lay, outputs, stats in built:
        failure = guard_failure(lay, stats)
        if failure is not None:
            print(lay.name + ": refusing to write: " + failure)
            return 1
    if "--check" in sys.argv[1:]:
        for lay, outputs, stats in built:
            for name, data in outputs.items():
                path = os.path.join(lay.out_dir, name)
                if not os.path.exists(path) or open(path, "rb").read() != data:
                    print(name + " differs")
                    return 1
        return 0
    for lay, outputs, stats in built:
        os.makedirs(lay.out_dir, exist_ok=True)
        for name, data in outputs.items():
            with open(os.path.join(lay.out_dir, name), "wb") as f:
                f.write(data)
    return 0


if __name__ == "__main__":
    sys.exit(main())
