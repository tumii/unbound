# Mount search ignores the airborne gun clearance and the view ray

Area: tools, animation
Where: tools/arm_layout/layout_search.hpp (`searchHeldMounts`)

- [ ] (a) `searchHeldMounts` scores candidate hand and sidearm mounts against the held-arm model only. It does not check that the airborne gun stays clear of the body at every pitch, so its output can break that clearance. The shipped medium and heavy hand rows were raised by hand above the search result to keep it, which is why the rows and the search output differ.
- [ ] (b) The search does not score how far the gun sits from the view ray. The right offsets (hand 120 / 140 / 170 mm, sidearm 80 / 130 / 150 mm for light / medium / heavy) come only from reach, so the developer's concern about an off-centre aim is not measured.
- [ ] (c) Add the clearance as a hard constraint and the view-ray offset as a score term, then re-run the search so that its output can be used as the rows unchanged.
