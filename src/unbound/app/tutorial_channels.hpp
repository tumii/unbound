#pragma once

#include <cstdint>

#include "src/unbound/sync/snapshot_buffer.hpp"
#include "src/unbound/ui/tutorial_view.hpp"

// The tutorial's cross-thread channel types (PLAN-tutorial-map), split out of app/
// tutorial_director.hpp so app/session.hpp can name them without creating an
// app:session <-> app:tutorial target cycle: app:tutorial (the director) depends on
// app:session for makeSpawnState, so session.hpp cannot include tutorial_director.hpp back.
// This leaf has no dependency on either.
namespace unbound::app {

/// \brief The view kind the shell is showing, published to the director every frame.
enum class TutorialViewKind : std::uint8_t { k_side_2d, k_side_3d, k_third, k_first };

struct TutorialAppState {
    TutorialViewKind view = TutorialViewKind::k_side_2d;
};

class TutorialDirector;

/// \brief The three channels the local physics thread needs when a tutorial runs: null
///   `director` means no tutorial (the other two are then ignored).
struct TutorialChannels {
    TutorialDirector* director = nullptr;
    SnapshotBuffer<TutorialAppState>* app_in = nullptr;
    SnapshotBuffer<ui::TutorialView>* view_out = nullptr;
};

}  // namespace unbound::app
