# Decide: may the backpedal shoulder flames reach toward the crosshair in first person?
Area: render-3d, thrusters
Where: `src/unbound/animation/thruster_exhaust.hpp` (shoulder firing field); `unbound/modelling/suit/thruster_slide.hpp` `shoulderPassSlideMm`, `k_shoulder_pass_slides`; first-person self view (`self_view`, `src/unbound/render/first_person_subject.hpp`)

A player who jets straight back in first person with `self_view = high` sees the shoulder flames enter from the lower screen corners and run forward to near the crosshair: two flames on the light and medium, four on the heavy. In a fight that can cover the target being backed away from.
Shoulder orbs fire forward along the arms' outside when the exhaust points forward (the pass slide moves them out so the flames clear the shoulders); first person draws them like every flame at `self_view high`.
Options: (1) keep them (they tell the player the jet is working); (2) shorten or fade flames in the own first-person view near the screen centre; (3) hide the own forward shoulder flames in first person. Judged at P-REN-138.
