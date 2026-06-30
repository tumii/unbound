# unbound via ai

This is toy project to test capabilities of AI models in helping me with designing a game.

* game shall be platform independent (utilizing the newest SDL (https://github.com/libsdl-org/SDL) as basis)
* it will become an fps-z (starsiege-tribes-like), i.e., a jetpack shooter
* we will start with simple 2d to set up the framework
* basic thread structure as follows
  * main thread (orchestration)
  * physics thread (100Hz physics simulation, independent from rendering or input)
  * input thread (capturing user input, mouse and keyboard)
  * render thread (bringing the physics to the screen)
* important design decisions
  * game shall be deterministically re-computable, i.e.: from inputs and any given game state, we can forward simulate and get the same end result.
    Every state/input has timestamp (ns since map/round start).
    Locally, the game is played forward, but the states can be corrected by updated from the server (ground truth).
  * input and physics have top priority, independent from rendering (this allows portability to any render engine).
    For now, we use SDL for everything, but that might change.
  * game state is saved in fixed-point (millimeter x,y,z, millimeter/s vx,vy, vz per player etc.) and internally is also always rounded to this every n milliseconds (n is a parameter that is initially 10)
* there is a comprehensive write up of the core concept and more ideas in `csvs/` for more context
* game shall be implemented in C++20, main compiler clang, build system bazel