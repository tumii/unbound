# Per-client snapshot baselines are cached per joiner (64 full snapshots each)

Area: netcode
Where: GameHost joiner baseline cache

Each joiner caches 64 full snapshots. Fine at prototype player counts; with `k_max_peers` clients the cache is the first thing to bound or share.
