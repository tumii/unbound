# Server status tab in --configure (track and stop spawned servers)

Area: config/front-end
Where: serve/ConfigServer

`serve/ConfigServer` is a launcher: each start action `posix_spawn`s an independent child and nothing tracks or stops the children, so a started server cannot be stopped from the panel, and starting another on the same port throws a runtime error. Wanted: a per-running-server status tab (pid, port, config set; editable settings; restart/stop; live low-fidelity map view as preview). The panel must own child handles and survive its own restart. A smaller first step: track children, offer stop, and turn 'port already in use' into a readable panel error.
