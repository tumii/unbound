# Remote thrown flag, trail timing and short-lived remote rounds

Area: netcode
Where: client flag reconstruction; tracer trail; client round despawn; reconstructor observeRounds

Remote thrown flag, trail timing and short-lived remote rounds. Done when every item below is fixed, or recorded as a decision where it says developer call.

- [ ] (a) Remote thrown flag is held between full snapshots on a client: A remote player's thrown flag on a joined client is held between full snapshots; there is no smooth flight until the next full snapshot. Reconstruct the flight like other remote rounds.
- [ ] (b) Trail and client despawn timing at the map edge: A trail whose last snapshot came before stamp + fade lingers faintly for its own window (snapshot gaps only), and clients drop an out-of-map round one tick before the server (fade is 0 then; same as lifetime). Also AC1 ("present for the whole fade") cannot hold for short-lifetime rows (railgun 100 ms): the implementation keeps lifetime expiry.
- [ ] (c) Joiner never sees remote rounds shorter than the fire-event delay: On a joiner a remote round whose whole flight is shorter than the fire-event delay (about one RTT: close shotgun volleys, fast chaingun rounds out to tens of metres) is never observed and stays undrawn (pre-existing in the reconstructor; see `observeRounds` `\detail`). Reconstruct from the fire event.
