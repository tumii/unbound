# Exited panel children stay zombies until the next launch or quit

Area: app, platform
Where: `src/unbound/app/launch.hpp` `PanelChildren`

The configure panel owns its children (`platform::spawnTracked`, default SIGCHLD) and reaps them only in `PanelChildren::launch`, `runningCount` and `stopAll`. A game, server or replay launched from the panel that exits stays a zombie until the next start from the page or until the panel quits. Done when the panel reaps exited children without waiting for a launch (e.g. a sweep per served request).
