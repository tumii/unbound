# dependency-graph.sh cannot see third-party edges

Area: build/hygiene
Where: scripts/dependency-graph.sh; scripts/depgraph.py

`scripts/dependency-graph.sh --check` keeps only `cc_library`/`cc_binary` under `//...`, so external repos and aliases fall out of its graph, and a plan criterion such as "one new third-party edge" cannot be checked by it. Include external and alias edges, or state the limit in the script's help so plans stop relying on it.
