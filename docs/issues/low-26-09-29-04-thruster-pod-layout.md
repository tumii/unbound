# Fix thruster pod, strut and back layout

Area: render-3d
Where: suit pack / carrier arm layout; nozzle geometry; heavy hip orbs, pack struts; thrusterMounts (animation/thruster_mount.cpp), shoulder ray rule; medium/heavy lower mains, heavy hip, light harness

Pack/pod/strut layout (thrusterMounts). Done when each item below is fixed.

- [ ] (a) [suit pack / carrier arm layout; nozzle geometry] The heavy's back is still a tangle (pairs cross the pack, guns cover half of it). The thruster nozzles read as balls half proud of the pack face, the light's two like buttocks, the heavy's shoulder columns as big as the shoulder joints; the nozzles may still read as bolted on rather than embedded. Needs a layout pass and a nozzle-look follow-up; judge again against current renders.
- [ ] (b) [heavy hip orbs, pack struts] In profile the heavy's hip orbs float about a forearm's length behind the waist with nothing connecting them (c_pack/heavy_1280x720/side); from behind they read attached. Add struts from the pack to the shoulder and waist pods.
- [ ] (c) [thrusterMounts (animation/thruster_mount.cpp), shoulder ray rule] The two shoulder struts cross in an X behind the neck and pass through each other on the midplane (hidden behind the raised carrier tube today). Each should end on its own side of the spine. The shoulder ray rule in `thrusterMounts` takes the first host hit, which lies past the midline.
- [ ] (d) [medium/heavy lower mains, heavy hip, light harness] In profile the medium/heavy lower mains hang about one orb behind the pack's rear face and the heavy hip stands on a stalk behind the waist (A11 'hips at the waist'); the light's H harness does not read from any camera; from straight behind the heavy's two upper side orbs overlap into a pile.
