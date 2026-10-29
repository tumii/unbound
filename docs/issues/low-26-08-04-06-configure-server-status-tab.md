# Server status tab in --configure (stop single children, restart)

Area: config/front-end
Where: serve/ConfigServer, app/launch (`PanelChildren`)

The panel tracks every child it launches (`app::PanelChildren`) and stops them all when it quits, but the page shows none of them: a started server cannot be stopped or restarted from the panel on its own, and starting another on the same port throws a runtime error. Wanted: a per-running-server status tab (pid, port, config set; editable settings; restart/stop; live low-fidelity map view as preview), a per-child stop, and 'port already in use' as a readable panel error. Children still survive the panel being killed by a signal or its console closing.
