# Wrist-laser marks credit no spotting

Area: rules, stats
Where: the spotting step of the match-stats fold (`src/unbound/rules/`, `foldMatchStatsStep`)

Spotted carriers count only marker-turret marks (`DeployableLive::marked_agent`). A wrist laser resting on an enemy who then grabs the spotter's flag credits nothing, because the server does not know what a wrist laser rests on: resolving `AgentLook::laser_mark` in the sim costs about 26 ms per tick on the 16-agent `skatepark_laser` bench with today's fixed-step 1 km solid march (see also issue 26-10-28-04 (b), the same casts on the overlays worker).

Done when a laser mark resolved in the sim (a revised laser-mark plan on a faster march) adds the lasering agent to the marked life's spotters, once per (spotter, life) together with marker marks.
