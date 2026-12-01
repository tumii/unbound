/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include "src/unbound/sync/snapshot_buffer.hpp"
#include "src/unbound/tutorial/app_state.hpp"
#include "src/unbound/tutorial/director.hpp"

// The channels the local physics thread (session/local_session.hpp's runPhysicsThread) reads a
// tutorial run through: the director it calls between ticks and the shell's app-state buffer.
namespace unbound::tutorial {

/// \brief The two channels the local physics thread needs when a tutorial runs: null
///   `director` means no tutorial (`app_in` is then ignored).
/// \detail main.cpp reads the director's view only through the published `SessionView`'s own
///   `tutorial` field (`SessionViewBuilder::setTutorial`, fed directly from
///   `TutorialDirector::view()` inside `runPhysicsThread`), not through a dedicated buffer.
struct TutorialChannels {
    TutorialDirector* director = nullptr;
    SnapshotBuffer<TutorialAppState>* app_in = nullptr;
};

}  // namespace unbound::tutorial
