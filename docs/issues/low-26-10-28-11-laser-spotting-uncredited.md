# Wrist-laser marks credit no spotting

Area: rules, stats
Where: the spotting step of the match-stats fold (`src/unbound/rules/`, `foldMatchStatsStep`)

Spotted carriers count only marker-turret marks (`DeployableLive::marked_agent`). The sim now resolves each shown wrist laser into `AgentLook::laser_mark` every tick, but the match-stats spotting fold does not read it yet, so a wrist laser resting on an enemy who then grabs the spotter's flag credits nothing.

Done when a laser mark adds the lasering agent to the marked life's spotters, once per (spotter, life) together with marker marks.
