# Mortar shell self-splash question and unarmed per-tick hits

Area: weapons
Where: mortar shell splash / arming time; k_ball per-contact rule; mortar shell

Mortar shell self-splash question and unarmed per-tick hits. Done when every item below is fixed, or recorded as a decision where it says developer call.

- [ ] (a) Heavy's shield drains in mortar_two_shots scene with no enemy: QUESTION: in `mortar_two_shots_*` the heavy's shield is full at 150 ms and nearly empty at 1950 ms with no enemy in the scene - its own shell's 12 m splash in the 16 m test box, or a shell detonating before its arming time. Check the scene trace's damage events and fix if the shell detonates early.
- [ ] (b) Agent walking into a slow unarmed shell may take a direct hit per tick: An agent walking into a slow unarmed mortar shell may take a direct hit per tick until it is kicked clear (inherited `k_ball` per-contact rule); push-out usually separates them in one tick. Untested: add a test and a per-shell hit cooldown if it repeats.
