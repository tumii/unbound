modelling has taken two full week's budgets and did not really improve.

New following guidelines to clean up and have an acceptable status to develop onwards with features:

* first of: improve the scene viewer so the agents can determine
  - where an external camera is, relative to the model (3d pose and 3d point as target (both forming then the view vector))
  - current view vector of the model (e.g., suit) in question (i think loadouts are already configurable?)
  - update guidelines to shoot in 720p only (only HUD-related items are to be additionally shot in 1080p)
  - add a model viewer to the configure page where you can set the same things:
    -- model viewed (e.g., medium suit, and fidelity capsule, body, mesh,...)
    -- with colors x,
    -- loadout y (including carries flag) and
    -- view direction z
  (for better review by player)

* also improve the F5 debugging cam to use the spectator hud by default (allowing to attach to player and use different views on them, also the free cam, so tester can judge the model from all sides during all animations in game)

* general priorities and procedure to be planned:
  1) every weapon should be holdable in either the right hand or with the utility arms at every pitch. Currently, the straight down still holds the arm forward rather than moving the arm down leading to artifacts in the wrist movement. Same for straight up, weapons like the chaingun would easily work if the weapon would not be held so far foward but just naturally rotated up with the arm.
  2) the weapon shall be aligned as physically possible with the view vector WHILE NOT blocking the screen for more than 30 percent (including arms).
  3) the weapon shall be visible in most pitches, it is fine if we do not see it when shooting up, but it is not fine that we do not see the arm weapons at all at the moment.
  4) the points where the weapons are held and the weapons shapes are totally open for change (e.g., the chainguns could get a side bar for the left hand to hold)
  5) all hand-held L/M guns shall fire from roughly the same position, changing the kernel is absolutely no issue at the moment. The throwing position is also subject to change to a nicer animation (of of this scope).
  6) utility-arm held weapon's fire point needs to change such that the weapon is visible in normal fireing positions (with the body/head tilt, this should be easily achievable) and allow for a steady grip of the weapon in the arm.
  6) the second arm steadying is nice to have, nothing more.
  7) the aux arm refactor was REALLY bad (the links are FAR to long, the idea was to have a chain of SMALL links (like 3x8cm)). For now, let's implement the arm of the still generic model with the CORE style (instead of the DEEP mechanical style). The CORE style are extensible, flexible tubes. I.e.:
    * Remove current aux arms.
    * Use following handover procedure
      - weapon lies grip back on the stow
      - weapon is taken from aux arm at the weapons rear (not the handhold, that needs to be free for the arm to take over...)
      - weapon is rotated more or less around a body-relative point in space such that the gun first points backwards, grip upwards (swing out around point and rotate around its forwards axis).
        The point in space moves slightly moving outwards to the right during this.
        Then the weapon is tilted, around roughly that holding point to point downwards into the handover position.
      - this means, the attachment point between weapon and aux arm does a small circling motion around the waist and downwards.
        The gun itself clears the main thrusters at all times and the reach of the aux arms does not really need to be very large.
      - for the heavy, where we have a waist-thruster, the handover will move the gun between it and the main thrusters. It is then an (out of scope) point in the animation of the jets to cut them out for some milliseconds while the gun is passed, that is a non-issue now.
      - for the medium slot, the movement is to be very similar, with the difference that more height needs to be overcome, but the handover positions shall be the same.
    * for the retrieval:
      - weapon is tilted to point left
      - left arm takes weapon at a frontal upper point, and swings it around so it is at a mirrored handover position, on the left, pointing up, grip pointing back.
      - the left aux arm attaches to the weapons front and swings it around to the stow position. The trajectory is practically mirrored from the handover movement.
      - note that the medium stow uses the same gun orientation as the light stow (grip right, pointing backwards)
    * the utility arm should never be considered in the way since it can simply lift for the handover procedure
    * The aux arms are flexible, extensible tubes that have their base at the "backpack's" sides (they are so flat that their base can be between the body and the gun), while stowed, they may reach around, more or less forming a U shape.
* to stress the point: changing where the bullets spawn is natural part of this, this shall never be a constraint but is rather a result of where the weapon is held!
  1) hold gun, always
  2) aim it in the best possible way (aligned with the view without blocking the view)
  3) fire it (this is the result, not a precondition/constraint)