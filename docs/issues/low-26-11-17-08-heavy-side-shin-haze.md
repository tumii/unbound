# Pale haze arc in front of the heavy's far shin seen from the side

Severity: low
Area: render

From the side, a default-model heavy at idle shows a soft white arc rising about 200 mm in front of the far shin, with a faint grey smear over the far toe; it belongs to no visible part and does not show from behind (art critic: `scene_viewer --suit heavy --camera side --distance 3000 --at 500`, and a free camera at the feet `--camera free --camera-at 1200,50,400 --look-at 200,50,150`).
It also appears in shots from a build whose foot pods were still behind the heel, so it is not tied to the foot thruster placement.
Face-on from the side and invisible from behind suggests something flat between the legs (a glow sprite, a billboard or a specular highlight).

Pointer: the thruster idle glow and orb drawing in `src/unbound/render/entity_effects.cpp` are the first place to look; compare `--mesh-view clay`, which drops effects.
