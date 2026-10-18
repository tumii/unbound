# runAndWait leaves zombies of panel-launched games

Area: platform, serve
Where: `src/unbound/platform/process_posix.cpp` `runAndWait` (SIGCHLD reset)

`runAndWait` sets SIGCHLD to `SIG_DFL` for up to 30 s so it can `waitpid` its model-shot child, then restores `SIG_IGN` (which `spawnSelf` set so the panel's launched games and servers are reaped automatically). A game or server launched from the configure panel that exits during a model render becomes a zombie, and restoring `SIG_IGN` does not reap it on Linux. Done when the panel never leaves zombies (e.g. reap with `waitpid` on the known pid only and keep `SIG_IGN` semantics for the others, or reap spawned children explicitly).
