# A round sliding along a deployable damages it on every tick

Area: physics
Where: `src/unbound/physics/world_step.cpp`

`step` deals a direct hit at the round's full speed before the step on every tick on which `impact_solid` names a deployable. A round that slides or rolls along a deployable, or flies parallel to its face in touch with it, also sets `impact_solid`, so a ball or grenade can deal many full hits in one pass. By reading; the damage is not measured.
Done when a slide deals no direct hit or only the part of the speed into the face counts, with a test of a ball rolling over a deployable.
