# Snapshot part 0 holds every frame entry unsplit

Area: network (snapshot encoding)
Code: `src/unbound/sync/record_delta.cpp`, the part split (frame sections all go into `parts[0]`)

Deployables, flags and rubber patches always go into part 0, unsplit; only agents, projectiles and explosions spill into further parts. On a snapshot with no base (join, reconnect) part 0 grows with the frame entries, about 3 KB with 40 deployables, and `UdpChannel` fragments it; at 5 % loss about 86 % of such parts arrive, so a joiner waits for the next full to see the world. The cost scales with deployables and loss.

Fix candidates: spill frame entries into further parts with a frame-incomplete flag, or give frame sections a part kind of their own. Changes the snapshot layout, so it lands in a wire series with a game-version row.
