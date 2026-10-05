We are going to depart a bit from the usual workflow and  orchestrate first the generation of a set of plans before you orchestrate them. There is a clean planner agent up and you will always post a part of the bigger picture to it, I will then interact with it to finalize the plan. Then, we will reset the planner to get a new context. The idea is that a larger plan would degrade the quality of each step so we feed it step by step; you keep the bigger picture in mind and let the detailed investigation and planning to the planner.

The task at hand is the re-design of the player models. We were iterating back and forth a lot; now I have a good idea of how to finalize it for the first demo release.
We will start from the skeleton up and fix one thing after the other, designing each feature after the one before is fixed (and remains fixed for now). This way, the degrees of freedom become less, but since we have a good idea of the interplay, everything should work out.

Step 1: revisit the player skeleton.

We found issues with the proportions of the head so we will revisit the whole skeleton. The mid-detail level shall be modelled as a Mannequin from simple primitives (cylinder,spheres, capsules, potentially conic capsules (upper legs?), squares with rounded corners, trapezoids with rounded corners). They shall be based on the real human proportions of athletic male persons. The amount of shapes used shall be almost minimal (i.e., use as few as possible but if a few primitives more improve visual fidelity a lot, don't hesitate to use them).
Hands shall just be spheres (or ellipsoids) where the weapon handles are then placed in. The head/helm may consist of multiple primitives, a sphere is not enough, but is shall still be helmet-shaped, not model physiology.

The lights skeleton shall be 176cm in height and of a lean decathlon-athlete stature.
The medium skeleton shall be 192cm in height and of a muscular sprinter stature.
The heavy skeleton shall be 208cm in height and of an extrem robust linebacker stature.
The skeletons shall have joints modelled etc. Like today.

The skeletons are also the base for the high fidelity (mesh) rendering.

For the mid quality rendering, the mannequins shapes shall al be inflated by (2,4,6 cm in radius, leading to the desired 180,200,220 overall dimensions. (For high, this gives room for the armor/suit meshes keeping a similar visual mass in both modes). It is accepted that the inflation leads to some clipping, the un-inflated, however shall be able to handle the desired motion range without clipping/artefacts.

For the medium mannequin, Color wise, the body is team color, the joints areplayer color. (Same as flowing details on high). We add the glowing eyes details where the high detail will have them once we model that, until then, a row of glowing orbs is placed at the best guess locations with not too much effort.

Step 2: model the thrusters

For medium detail, model the thrusters as simple orbs with spherical cut outs for the flames. (should be status quo, not sure).

We position the orbs for medium detail as flying objects with fixed relative positiones to the suit; the later high will use the exact same positions.

Positions are always symmerical:
- Light:
   - main: 2 thrusters behind the lower back, next to each other (left, right), can clip, but at 45 degree to the bottom-side, the open part of the inner must not be free still.
  - shoulder: positioned over and behind the shoulders such that it has a clear field to fire forward, backdward and downward. its center is approximately at chin height and its outer y-border is approx at the outer y-border of the shoulder joint; it is set some centimeter  behind the back so diagonal  down-sidewards thrust would be possible (without a lot of equipment on the back) 
- Medium, same as light, plus
  - main: 2 additional thrusters slighly diagonal upwards outwards from inner. Same rules for compactness. Must be able to fire side-wards-downwards in all directions, downwards as well as in all backwards positions
  - ankle: thrust-orb positoned at the ankle backwards-outwards for free field of fire also diagonally backwards-inwards as well as forwards.
- Heavy, same as medium, plus:
  - main: 4 additonal thrusters, 2 diagonally upwards-sidewards from the lower 2, 2 diagonally upwards-sidwards from the upper to, forming an inverse double pyramide with cut of top
  - hip: like shoulders, but at waist height, forming a trapezoid by being a bit more inwards (to allow all fireing down at the same time), but should still be able to fire forwards (given waists are small than shoulders)
  - ankle: 2 additonal ones, mirrored on the inner side (so they can also fire in all backwards/downwards positions)

they shall always aim exactly at the opposite of the current thrust direction in world coordinates (i.e., if the body is leaning etc., they shall still fire there.

Thrusters shall  be able to fire in all directions except:
- Light:
  - main: opposite side (left directly to right etc.), any upwards, any forwards
  - shoulder: opposite side, forward downward, forward inward
- Medium as light plus:
  - ankle: opposite side, forwards inwards
- Heavy as medium plus:
  - ankle: inner angle thrusters not diretly to any side, not forwards own-foot-wards
  - hip: opposite side, forward upward, foward inward
 
The Backpack in medium details shall be a slim trapezoid rectangle with rounded corners fitting on the back of the model, its lower edge defined by the main thrusters

Step 3: model the utility arm and weapons

Given the fixed other positions, the utility arm base is at the top center of the backpack directly behind the player neck for medium and light. For heavy, there are two utility arm bases, to the left and to the right; in y middle between the pods and the head.

Stowed weapons are placed as they are now, lying flat on the backpack (their down pointing backwards, their muzzle pointing left.

The utility arms rest position and arm-segment lengths is chosen such that
* no clipping with any weapon on any suit
* aiming of arm weapons has fireing solutions for all angles

Note that weapons mounted on the arm may move freely (rail attached) and are assumed to be mounted instead of the third segment, i.e., straight downward aim should be possible with the arm segments reaching around the head (trivial for heavy, but that one has a larger chest) and pointing forward (the gun then downward).

Else for the weapons we just set the key frames (stow positon, hand over positon (muzzle down, grip back, right of right hip, slighly before body so real arm can comfortably grip) and fireing position.

The stowing and readying animation for the arm weapons shall fulfill the following requirements:
* when hanging, the stowed arm weapon shall not clip any other stowed weapon (though there does not need to be any margin between them)
* there shall not be clipping when readying the weapon and no extensive/snappy motion of any part. Utilize the rail under the weapons for a smooth forward glide while the arm moves from hanging (muzzle up) to  firing (muzzle forward) position.  Some roll etc. is accpeted and preferable to too fast motions. Note that there are two parts to consider: light and medium where the stow is central and the aim is over the right shoulder and heavy where the stow hangs left and right of the center and the fireing position is left and right of the head.
* side-arm utility-arm handling can be postponed, these shall use the third segment and have the grip in the end-effector of the arm. 

Step 4: Revisit the high model

Given the medium model that now mechanically works from an animation, thruster and gunplay perspective, enable the high model again.

4a) increase fidelity of mannequin -> model the shape of the body with more primitives to show all major muscle groups/ give a more than mannequin outline. Also : hands are added back.

4b) meshes where they are now, adapted to new shape and sizes BUT
- backpacks are integrated into the suit/armor as one mesh, no gap.
- houseing of the thrusters must be re-meshed to allow the range of motion. For the main thrusters it could be almost only a pan in the armor, for the shoulder/waist thrusters, we need a support struct/straight arm that goes from the backpack's edges  (lower mid sides) to the pod positions and  provides a pan (for the blocked fireing positons and potentially the y-yoke to explain the swivel, but that should also rotate with the orb (as if the y's stem would be able to rotate)
- light: chevron straps go to the breast belt and back to the backpack (H-form). Straps seemlesly integrate into the backpack
- medium: alpha: scale mail shall not have any gaps (e.g., hips) -> I guess in the next refactor (once the rendering system is able to), the mail _could_ be done via textures for performance and convenience?  beta: frontal armor chevrons shall be more delicate, fitting tighter to the armor and the full front shall read as ONE stack of chevrons when standing upright.
- heavy: shall get a set of heavy armor plates in addition to medium, postponed once more until medium and light are done.

Step 5: Animate the weapon handover

Here is the step were actually the auxilliary arms are re-added.
Their position, number of segments etc. shall be derived as good solution from the constraints there are (positions, place left).
They may be rather thin (e.g., 10x2x1 cm links) and have excentering joints (so two can be stowed right ontop each other without adding an angle. But these are just ideas. Anything that can hand them over (right arm always handing them down) and catching them/taking them fromt the left arm) is fine.
More important is the correct animation of the real arms that shall not clip and move with reasonable speed to human-reachable positions.


Hint for the whole proceedure:
Any constraints on parts that will be reworked can be ignored in the former steps.
Each step may consist of a number of plans.
You hand the step to the planner, I plan how many plans there will be with it.
Always give enough context, but don't flood the planner with details, it has a narrow scope and may assume the other steps to be done.
If the amount of uncertainty grows, we can leave some plans in draft and re-visit them once some critical uncertainties are resolved.