# Spawned children inherit the parent's sockets

Area: platform, net
Where: `src/unbound/platform/process_posix.cpp` (`spawnSelf`, `runAndWait`), `src/unbound/net/udp_channel.cpp`, `src/unbound/net/websocket_channel.cpp`, `src/unbound/platform/socket_windows.cpp`

On POSIX `spawnSelf` and `runAndWait` call `posix_spawn` with no file actions, and the net channels open their sockets without close-on-exec, so a child gets every socket the parent has open. A panel the game starts through HUD "Edit in browser" holds the game's UDP and WebSocket sockets, so a host's game port can stay bound after the game quits (follows from the code, not reproduced). The configure panel's own sockets are already non-inherited (`platform::openTcpSocketNoInherit`, `acceptNoInherit`). On Windows the sockets are inheritable by default and only `bInheritHandles = FALSE` keeps them out of children. Done when every socket is opened non-inheritable (or the spawns close inherited descriptors) on both OSes.
