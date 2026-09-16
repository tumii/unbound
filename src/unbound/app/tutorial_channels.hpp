#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "src/unbound/physics/events.hpp"
#include "src/unbound/server/game_server.hpp"
#include "src/unbound/sync/snapshot_buffer.hpp"
#include "src/unbound/ui/tutorial_view.hpp"

// The tutorial's cross-thread channel types (PLAN-tutorial-map), split out of app/
// tutorial_director.hpp so app/session.hpp can name them without creating an
// app:session <-> app:tutorial target cycle: app:tutorial (the director) depends on
// app:session for makeSpawnState, so session.hpp/.cpp cannot include tutorial_director.hpp
// back. This leaf depends only on server:game_server (already an app:session dependency) and
// ui:tutorial_view.
namespace unbound::app {

/// \brief The view kind the shell is showing, published to the director every frame.
enum class TutorialViewKind : std::uint8_t { k_side_2d, k_side_3d, k_third, k_first };

/// \brief What the shell tells the director every frame.
/// \detail `name_answered` flips true the frame the player's name was taken from chat and stays
///   true; `player_name` is that name (empty until then). `key_names` is the shell's current
///   binding table so the director can substitute placeholders in the lines it posts to chat.
struct TutorialAppState {
    TutorialViewKind view = TutorialViewKind::k_side_2d;
    bool name_answered = false;
    std::string player_name;
    ui::TutorialKeyNames key_names;
    /// \brief Set by the shell the frame the key walkthrough finished AND the player's own
    ///   config was written to disk; stays true. The k_keys phase's completion rule.
    bool keys_configured = false;
};

/// \brief The physics-thread-facing seam TutorialDirector implements (app/tutorial_director.hpp).
/// \detail A deliberate, narrow exception to "no runtime polymorphism unless strictly necessary"
///   (see the Channel interface precedent, GUIDELINES.md): runPhysicsThread (app:session) must
///   call into the director every tick, but the director needs app:session for makeSpawnState,
///   so app:session cannot name the concrete TutorialDirector class without a target cycle. This
///   interface is the seam that lets it call through a pointer instead.
class TutorialDirectorInterface {
   public:
    virtual ~TutorialDirectorInterface() = default;

    /// \brief See TutorialDirector::beforeTick.
    virtual void beforeTick(GameServer& server, TutorialAppState const& app_state) = 0;
    /// \brief See TutorialDirector::afterTick.
    virtual void afterTick(GameServer const& server, WorldStepEvents const& events) = 0;
    /// \brief See TutorialDirector::view.
    [[nodiscard]] virtual ui::TutorialView const& view() const = 0;
    /// \brief The last enemy's roster name (finding 5, physics/tutorial_course.hpp's
    ///   `k_boss_name`) -- so whichever roster/`PlayerTag` builder names `k_boss_agent_id` reads
    ///   it from the director instead of a second copy of the string.
    [[nodiscard]] virtual std::string_view bossName() const = 0;
    /// \brief Drains the chat lines the tutor wants posted since the last call, oldest first,
    ///   already substituted (no `{placeholder}` left). Empty when nothing happened. The caller
    ///   posts them as k_tutor_agent_id, scope k_all, in order.
    [[nodiscard]] virtual std::vector<std::string> takeTutorLines() = 0;
    /// \brief The `current_slot` of a fresh ego body the last `beforeTick` call wrote via
    ///   `GameServer::resetAgent` (the course's first spawn or a post-death respawn), or
    ///   `std::nullopt` if it wrote none. Consumes the value: a second call before the next
    ///   `beforeTick` returns `std::nullopt`.
    /// \detail The director writes the ego's `PlayerState` directly, never through the app's
    ///   `RespawnRequest` channel, so nothing else arms `runPhysicsThread`'s `ego_slot_override`
    ///   for these spawns; the caller must arm it from this instead, or the render thread's still-
    ///   stale mirror of the ego's previous-life `current_slot` reads as an explicit switch away
    ///   from the fresh loadout's own default slot the instant the next input is latched.
    [[nodiscard]] virtual std::optional<std::uint8_t> takeFreshEgoSlot() = 0;
};

/// \brief The two channels the local physics thread needs when a tutorial runs: null
///   `director` means no tutorial (`app_in` is then ignored).
/// \detail PLAN-session-view removed the third channel this struct used to carry
///   (`view_out`, a `SnapshotBuffer<ui::TutorialView>*`): main.cpp no longer reads the
///   director's view through a dedicated buffer, only through the published `SessionView`'s own
///   `tutorial` field (`SessionViewBuilder::setTutorial`, fed directly from
///   `TutorialDirectorInterface::view()` inside `runPhysicsThread`) -- keeping a buffer nothing
///   read would have been dead plumbing.
struct TutorialChannels {
    TutorialDirectorInterface* director = nullptr;
    SnapshotBuffer<TutorialAppState>* app_in = nullptr;
};

}  // namespace unbound::app
