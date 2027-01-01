# A clamped local respawn moved to another zone keeps the plane of its pick

Area: session
Where: `src/unbound/session/local_session.cpp` (`serve_ego_respawn`, `clampedTo(request.slice)`)

In a clamped (2D) local session a respawn whose point is moved to another zone keeps the slice of the original pick. After the move at go-live the first live tick projects the player onto that old plane, up to 90 m from his zone on `ubdev_side_base`. The shell's own `active_slice` would have to move with the body.

Done when a moved respawn in a clamped session plays on a plane through the point it was placed at, in the session and in the shell.
