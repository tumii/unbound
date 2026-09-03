#ifndef UNBOUND_UI_BODILESS_KIND_HPP
#define UNBOUND_UI_BODILESS_KIND_HPP

#include <cstdint>

// Plain data, deliberately apart from the funnel algorithm that acts on it
// (join_flow.hpp) and the session code that produces it (session.cpp), so
// either can name it without pulling in the other. A body makes the value
// moot -- every producer publishes k_owed then, and no consumer reads it.
namespace unbound::ui {

/// The two reasons a session can be bodiless once LocalPlayerView::has_body is
/// false.
enum class BodilessKind : std::uint8_t {
    k_owed,      ///< the join funnel is not yet walked -- belongs on the map screen
    k_watching,  ///< asked to watch (F8) -- gets the spectator cameras
};

}  // namespace unbound::ui

#endif  // UNBOUND_UI_BODILESS_KIND_HPP
