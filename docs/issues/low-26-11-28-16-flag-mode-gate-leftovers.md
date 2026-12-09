# Flag mode gate announces a mode change before refusing it

Area: modes
Where: `src/unbound/server/chat_commands.cpp` (parser reply)

- [ ] (c) The chat parser announces "changing mode to ctf" before the executor refuses, and a vote can pass before the refusal arrives; refusing at parse time was the plan's follow-up. Decided: refuse at parse time: the parser consults the map catalogue and the rules.
