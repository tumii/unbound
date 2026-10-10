# depgraph.py main lacks docstring; exit 2 untested

Area: tools
Where: scripts/depgraph.py:main

`main` has no docstring, and its exit code 2 on a `//unbound` / `//src/unbound` package-name collision is untested. Add the docstring and a test for the collision exit.
