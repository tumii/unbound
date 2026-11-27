  * pistol: secondary hand position supports the pistol hand, primary hand is straighter, further forward to make the wrist angle smaller (currently, they would brake the wrist of the person firing a weapon...), this will also enable the animation improvement below.
    -> same arm pose applies to all side-arms
  * side-arms: the joint needs to be reworked:
    -> metal bar can be modelled as ring (rectangle back, round front, elongated)penetrating the arm between Elle and Speiche on its back and the side-arms grip at almost its lowest farthest behind point with its front
    - for getting the gun, the hand is opened, the sidearm is rotated from its currently correct place on the lower arm bone into the open palm, hand then closes.
    - note that the side-arm holding positions will be adapted before to have a straighter wrist; I guess, however, that after gripping, the gun will still be tilted/snapped into position by the hand, which is fine
    - the stowaway animation has the same in reverse, straighten the gun, let the mechanism take it back, while reaching for another gun.
  * side arms: pistol will be split into light and heavy pistol.
    - light pistol gets the normal chaingun bullets (33 damage iirc) and gets full auto mode (dps kept in range by frequent reload)
    - heavy pistol gets the heavy bullets (55 now, can be raised to 66 damage per), but have a limited rate of fire (kept in same dps range) and only a 6 bullet magazine
    - modelling:
      - light pistol may get a bit smaller in all dimensions (except the grip, that stays) and gets a round muzzle, heavy pistol remains square
      - magazines: light pistol magazine becomes box within grip (a bit smaller but longer -> peaking out at the bottom for some cm); heavy pistol has a cylindrical magazine (size enough to hold 6 bullets (length wise and if they would lie in it) => like a classic revolver drum) that is swapped whole when reloading (cylinder is ejected to the right, left hand puts a new one into the square hole)
      - heavy bullet is a bit darker shade of light bullets, same speed, same size for now, just more punch.