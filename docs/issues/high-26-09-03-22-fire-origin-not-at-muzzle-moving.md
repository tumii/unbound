# Fired projectile does not start at the muzzle while moving

Area: netcode
Where: physics/projectile.hpp:spawnFiredProjectile; physics_world fire step; client/remote_projectile_reconstructor

When moving, even as host, the projectile's spawn position is not exactly the weapon muzzle, and trails do not start from the muzzle. Target: for every player shooting online with any ping, shooting feels like shooting without ping; the shooter's fire origin is authoritative (shooter's advantage as in hitscan games). A shot may spawn where the model no longer is (e.g. due to knockback a few ms earlier); that is accepted. Check: the tick the fire input is applied versus the state `muzzlePoint(state, aim)` is read from (`spawnFiredProjectile`, physics_world fire step order); the render-side interpolation of the held box versus the projectile's first rendered position; for clients, own shots are predicted and the server's confirmed origin must not replace the predicted one (`remote_projectile_reconstructor`, STATUS 'Client-side projectile prediction'). Done when the first rendered position of own projectile and trail equals the rendered muzzle while moving, on host and client.
