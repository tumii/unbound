#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "src/unbound/config/game_config.hpp"
#include "src/unbound/render/view_state.hpp"
#include "tools/scene_viewer/scene_script.hpp"
#include "unbound/profile/profile_data.hpp"
#include "unbound/state/world.hpp"

// The UI fixtures scene_viewer draws on request: data a scene cannot reach by stepping the world,
// built pure so it is testable without SDL, ImGui or a GPU.
namespace unbound::tools {

/// \brief The `--scoreboard` rows: one present row per agent of `world` (name by
///   `botDisplayName` of its suit, its team, the agent id as a distinct score so the rows order
///   deterministically), then one absent row per team that has agents (`present == false`), lowest
///   team first, so the grey row is on the board. Empty `world`: empty. Pure.
[[nodiscard]] std::vector<ScoreRow> sceneScoreRows(WorldState const& world);

/// \brief The K/M prompt on a `width` x `height` screen at `now_ns`.
/// \detail Keys from `config`'s `bind_respawn` and `bind_map` (`bindingKeyLabel`,
///   `shell/hud_weapon_keys.hpp`); timer from `app::deathPromptTimerText`; `visible =
///   app::deathPromptVisible(blink, now_ns)`; rect from `app::spawnButtonRect`. Pure.
/// \pre width > 0 && height > 0.
[[nodiscard]] DeathPromptView sceneDeathPrompt(SceneDeathPrompt const& prompt, bool blink,
                                               GameConfig const& config, int width, int height,
                                               std::int64_t now_ns);

/// \brief A canned live profile named `thread_name`: fixed frames, budget, scope rows and recent
///   frame times, independent of the clock, so two runs draw byte-identical shots. Never null.
///   Pure.
[[nodiscard]] std::shared_ptr<profile::LiveProfile const> sceneLiveProfile(
    std::string const& thread_name);

}  // namespace unbound::tools
