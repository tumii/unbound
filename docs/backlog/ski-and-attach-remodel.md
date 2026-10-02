we revisit the skiing and attachment mechanics.

skiing and attaching shall be possible to any surface in the lower hemisphere of the current up.

we will use the word ski for both in the following.

skiing applies an attraction of g/2 towards 10cm above the surface, i.e., it accelerates you downhill and pulls you towards a vertical wall, but also couchens an impact as it pulls you up.

For the animation this means that while ego goes to a crouch, the overall height should be closer to standing than today.

For the gameplay, this should allow smoother transitions without fall damage.

While omni skiing (i.e., skiing without any direction pressed), the ground friction is almost zero, and ego follows the shortest path downhill (+inertia) (should be the case today)

If the a direction is pressed, the friction in that direction is absolutely zero while the friction to the sides applies a force perpendicular to the movement direction which is a function of the current speed and the angle leading to slight rails in the direction one faces if it is aligned with the current velocity vector.

When the direction is velocity-forward-sidewards, there is active steering, i.e., the sidewards friction is used to steer at the cost of speed.

When pressing velocity-sidewards, a strong curving is desired.

There must be a difference that can be felt between the three modes:
* forward gets you almost on rails
* forward-sidewards is the normal steering, you feel your inertia but are able to slowly turn 
* sidewards is more like real ski carving, at the cost of speed you are able to change your momentum rather quickly.

turning the direction with the direction keys turns it physically not instantly, but at a certain rate (compare the current visual smoothing, shall become actual state and visualization shall follow that). Coming to think of it, there shall be an absolute rate limit, else a quick view turning could circumvent the ski-shields "inertia".

if you ski at a wall/almost vertical surface there shall be a something like wall running, facilitated by the skiing mechanic.

the default attraction of it already has one g/2, which already cancels parts of g (dependent on the angle).
the friction (perpendicular to the movement direction, assuming we always WANT to move horizontally) also contributes a part to cancel g.
the remaining function shall be cancelled by the jets.
the amount of required energy is a function of the current amount of gravity not overcome by the above and the jet thrust and the mass.

the user does not have to micro-manage the jets or the horizontal direction, we assume it is always the desired one as long as no direction key is pressed or forward is pressed.

The key mapper needs to decide when an attachment is desired as there are multiple ways of doing this and modes (like, hold ski to keep attached, or toggle, or sidewards to attach etc.)

if the jets are empty, or there is not enough thrust to overcome a current downward momentum, the horizontal cannot be held and the user will ski downwards on the wall, as dictated by physics (attraction and friction hold as described)

attachment is possible from a to-be-playtested distance, let's start with 0.5 m.

the arrow that shows if you can attach shall remain and show once you are attached. For simplicity let's not differentiate between skiing and attaching in any state. The only difference is that the wall is >60 deg steep.

Note that if you did not actively attach (e.g., half-pipe with omni ski or forward ski, you never lock into the horizontal).
Further note, the sidewards attachment does never cancel UPWARDs momentum, so if you run a more-than-half pipe, you can still go around.

If the player uses a sidewards button in the "down" direction (right when on wall to the left, left when on wall to the right), then the lock into horizontal is cancelled.

