- add module that handles the mapping of keys to actions
- note that there will be context aware actions, or options for the keys to behave differently
- this shall only be known in the keymapping module.
- input: ego state, sdl key captures, players input config
- output: concise commands to physics simulation.
- examples:
  - there will be a jump+jet binding that jumps, if the user is on the ground, else jets up => we need to be aware if we are standing/are attached
  - there will be a "no down jet" setting, or a separate down and ski config => we can move some logic in that regards from the simulation here!
  - there will most likely be some variants on the "attaching to surface" logic (hold key, or auto-attach, or .... ) => potential state machines land here, not in physics!

=> this task may involve some iteration on the public ego state as well as moving some logic from the simulation here. It is an important step for better modularity and separation of concerns!