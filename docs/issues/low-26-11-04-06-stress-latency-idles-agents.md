# Stress harness with --ping measures idle agents

Area: tools
Where: `tests/stress/stress_client.cpp` (`k_input_lead_ticks`)

With `--ping 60 --jitter 10` (with or without `--loss 5`), the stress clients' agents barely change: agent delta entries average 6 to 7 B against 37 to 46 B without ping, nobody dies, a joiner's first raw full is 111 B (no agents), and server out falls from about 21 MB to about 5 MB (32 clients, 15 s, `drop`). `--loss 5` alone matches the lossless run (entries 37 B, deaths, about 22 MB out). The client stamps controls a fixed 3 ticks (30 ms) ahead of the last server tick it saw; with 30 ms or more of one-way delay they likely arrive after their tick and are dropped. Whether the real client's lead adapts to RTT, and so whether this is harness-only, is unverified. Until fixed, latency runs cannot stand for a loaded server, including for 26-10-26-03.
