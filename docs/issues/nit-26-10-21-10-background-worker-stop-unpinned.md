# BackgroundWorker: dropping a queued job on destruction is unpinned

Area: sync, tests
Where: `src/unbound/sync/background_worker.hpp` (`~BackgroundWorker`), `src/unbound/sync/background_worker_test.cc` (`DestructionReturnsOnlyAfterTheRunningJobFinished`)

- [ ] The destructor promises "a queued job never runs", and the implementation does that (the stop is checked between jobs, the queued job is dropped). No test pins it: the header offers no public signal that a stop has been requested, so a latch-only test cannot order the stop before the running job ends, and the test contract forbids sleeps. Either give the header an observable (for example a stop token passed to `Work`, or a `stopping()` query) and pin it, or accept it as documented-only. Impact today: at worst one queued knowledge step runs at exit.
