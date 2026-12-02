/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>

// Plain data, deliberately apart from the funnel algorithm that acts on it
// (join_flow.hpp) and the session code that produces it (the thread mains in
// //src/unbound/session), so either can name it without pulling in the other. A body makes the
// value moot -- every producer publishes k_owed then, and no consumer reads it.
namespace unbound::ui {

/// The reasons a session can be bodiless once LocalPlayerView::has_body is false.
enum class BodilessKind : std::uint8_t {
    k_owed,          ///< the join funnel is not yet walked -- belongs on the map screen
    k_watching,      ///< asked to watch (Spectate) -- gets the spectator cameras
    k_waiting_turn,  ///< a shootout player on team 1 or 2 without a body while a shootout round
                     ///< runs (game/round_roster.hpp shootoutRoundRunning): out of the round or
                     ///< not yet up -- gets the spectator cameras; the spawn screen only on M
};

}  // namespace unbound::ui
