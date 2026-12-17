# Mannequin copies the female seat helpers

Area: presentation (suit body, render)
Where: `render/mannequin_mesh.cpp` (`smoothMin`, `cheekOutsideMm`, the female pelvis join) against the private helpers of `render/female_form.cpp`

- [ ] The female mannequin's pelvis restates the cheek join and the smooth minimum that `femaleSeatOutsideMm` uses, line for line, because `female_form.hpp` exposes only the ungrown forms. Two copies of the seat rule can drift apart while the mannequin header promises it joins the cheeks "as `femaleSeatOutsideMm` does".
Done when one definition of the seat join (for a given growth) serves both the undersuit and the mannequin, and the copies are gone.
