# Decide: Do the stalactite cave's open look questions need work?
Area: maps
Where: `maps/ubd_stalactite_source/gen_stalactite.py` (`stalactite_layout()`, `build`); `src/unbound/world/stalactite_map_test.cc`

A player in `ubd_stalactite` walks from a flag down a serpentine, ramp or chute to a round plateau under a ceiling of stalactites. Several looks were left to the developer's taste in P-MAP-110, P-MAP-113 and P-MAP-116; each item is done when it is accepted or turned into map work.
The geometry is generated from one `Layout` record and pinned by `stalactite_map_test.cc` (sight lines between bases at most 1 %, headroom over the plateau at least 25 m, gangway edge, wall bands, ring stones and gates by their guards).
- [ ] (a) From the plateau the serpentine reads as a wall with a faint sawtooth; should its ledges stand out? (P-MAP-110)
- [ ] (b) Big stalactites meet the ceiling at a crease like hanging pots, the giant's lower 80 m is a needle, the minor ceiling is a uniform busy backdrop behind high suits, crystals are specks beyond about 100 m, and the ground level is dark brown monochrome (art critic). (P-MAP-110)
- [ ] (c) From the flag, the view north is a dense forest of same-grey trunks: does depth read? (P-MAP-113 (a))
- [ ] (d) Do the vaults over the ramp, chute and spur read as cave passages rather than stamped-out grooves, and does the plateau still read as the destination from the chute's top? (P-MAP-113 (b))
- [ ] (e) The base's overhang box is faintly visible through a gap from the plateau and hidden from the serpentine: is that enough of a landmark? (P-MAP-113)
- [ ] (f) The west gangway's middle 169 m is a straight edge above the ramp; the wall's rock bands may be hard to find from the plateau; the plateau ring's stones stand at chest height (lower stones need a physics change to lying round solids). (P-MAP-116)
Options per item: (1) accept; (2) change the generator's `Layout` values or rules for that item.
