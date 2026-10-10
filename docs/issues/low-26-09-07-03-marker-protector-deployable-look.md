# Fix held/placed marker and protector deployable look

Area: render-3d
Where: protector deployable; held protector, first person; held marker / protector draw (entity_effects.hpp); addOrientedBox; placed marker draw; marker deployable model (deployable.hpp, renderer); marker...

Marker and protector deployable models, held and placed. Done when each item below is fixed or decided.

- [ ] (a) [protector deployable] The protector's barrel reads as a nub/door handle at eye level (foreshortened at the scripted aim); a broadside read needs more length past the dome or muzzle articulation.
- [ ] (b) [held protector, first person] The held protector covers about 2/3 of the heavy's first-person view. Developer to decide.
- [ ] (c) [held marker / protector draw (entity_effects.hpp)] The held marker and protector are drawn at full placed size and cover 60-70 % of the first-person view (the heavy's charged protector fills it). The developer chose to keep full size for now; decide whether to scale down the held version in first person.
- [ ] (d) [addOrientedBox; placed marker draw] A placed marker draws as a lying 1 m slab with its emitter 250 mm above the box, because `addOrientedBox` maps the vertical half extent onto forward. The held marker is upright, so the two differ. Make the placed marker upright like the held one.
- [ ] (e) [marker deployable model (deployable.hpp, renderer)] The 5 cm ball's team colour cannot be read beyond ~5 m (a ~9 px dull maroon blob behind the navy shell at 4-5 m, lost in the beam at 10-20 m); without a beam nothing identifies the marker. Make the ball emissive (not a bigger box). Matters also for colour overrides. Done when the team colour reads at 20 m in scene_viewer pictures.
- [ ] (f) [marker deployable shell] The ~60 cm shield shell dominates the 30 cm gadget (inflate size is out of scope); the held marker is still full size in first person. Done when the shell/gadget proportions are decided.
