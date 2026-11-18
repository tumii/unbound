add jet trails:
* all thrusters, while fireing leave a trail.
* the trail is roughly modelled like a condensation trail of a plane:
  - first, it is very thin, then grows larger, but while doing so, gets ever thinner before it completely dissipates
  - for us this means: barely visible at first, maximally visible at 5s, cease to exist at 10s out.
  - model as volume that stays in place, expands (first half) and dimms. Make sure there is no minimum 1px thickness to this, as with bullet trails: it should be "hard to spot" if one is far away, at first