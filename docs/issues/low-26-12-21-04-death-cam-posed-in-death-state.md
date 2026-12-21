# The death cam's posed flag lives on the death module's state

Area: presentation (shell, death cam)
Where: `src/unbound/shell/death.hpp` `DeathState::death_cam_posed`

`death_cam_posed` is per-frame shell state (whether this frame drew the death cam) but sits on `DeathState`, which the death module owns, so the death logic carries a render-frame flag. Done when the flag lives with the shell's frame state and `DeathState` holds only death logic.
