# TA conversion runs out of memory on three levels

Area: maps (classic import, TA)
`ta_canyon_crusade` (SIGKILL after 175 s), `ta_ruins_of_harabec` (`BrokenProcessPool` after 52 min) and `ta_tartarus` (SIGKILL after 203 s) die in `maps/tools/ta_to_source.py` even with 2 fit workers (`PYTHON_CPU_COUNT`); free memory fell from 8.4 to 8.7 GB to about 1.0 GB each time. The fit's per-tile memory (`mesh_fit.py` process pool) needs a measurement (peak per worker, the tile or group that blows up) before a fix.

Correct: the three levels convert on a 16 GB machine and join the TA classic pack.
