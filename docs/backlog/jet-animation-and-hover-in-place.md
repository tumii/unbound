  after backside plan:
  * improve thruster animation:
    - thrusters point into the direction you are steering, independent on whether jet is pressed or not
    - jet starts fireing with 50ms delay, which is the time from idle thrusters to the fireing direction; when direction is changed while fireing, it is fine to see the sweep rather than an instant jump in direction.
  * hover-in-place jet:
    - key: jet + no direction means
    - target: try to hover in place
      => jets apply force to keep ego steady, energy consumption dependent on required acceleration
    - optically: when close to standstill point all jets outwards (shoulders to top left/right, waist to straight left/right, main thrusters: fan, feet: bottom left/right, for heavy: each foot bottom left/right)    