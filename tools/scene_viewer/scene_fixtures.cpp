#include "tools/scene_viewer/scene_fixtures.hpp"

#include <set>
#include <utility>

#include "src/unbound/shell/hud_weapon_keys.hpp"
#include "src/unbound/shell/killcam.hpp"
#include "unbound/common/units.hpp"
#include "unbound/game/bot_name.hpp"

namespace unbound::tools {

std::vector<ScoreRow> sceneScoreRows(WorldState const& world) {
    std::vector<ScoreRow> rows;
    std::set<std::uint8_t> teams;
    for (PlayerState const& agent : world.agents) {
        ScoreRow row;
        row.name = std::string(botDisplayName(agent.spawn.suit_type));
        row.team_id = agent.spawn.team_id;
        row.score = static_cast<std::int64_t>(agent.spawn.agent_id);
        rows.push_back(std::move(row));
        teams.insert(agent.spawn.team_id);
    }
    for (std::uint8_t const team : teams) {
        ScoreRow row;
        row.name = "left_the_match";
        row.team_id = team;
        row.present = false;
        rows.push_back(std::move(row));
    }
    return rows;
}

DeathPromptView sceneDeathPrompt(SceneDeathPrompt const& prompt, bool blink,
                                 GameConfig const& config, int width, int height,
                                 std::int64_t now_ns) {
    app::ScreenRect const rect = app::spawnButtonRect(width, height);
    return DeathPromptView{
        .respawn_key = app::bindingKeyLabel(config.bind_respawn),
        .map_key = app::bindingKeyLabel(config.bind_map),
        .timer_text = app::deathPromptTimerText(prompt.hold_left_ms * 1'000'000 * ns, prompt.ready),
        .visible = app::deathPromptVisible(blink, now_ns),
        .x = rect.x,
        .y = rect.y,
        .width = rect.width,
        .height = rect.height};
}

std::shared_ptr<profile::LiveProfile const> sceneLiveProfile(std::string const& thread_name) {
    auto live = std::make_shared<profile::LiveProfile>();
    live->summary.thread_name = thread_name;
    live->summary.frames = 240;
    live->summary.budget_ns = 8'333'333;
    live->summary.over_budget = 3;
    live->summary.slow_frames = 1;
    live->summary.frame = profile::DurationStats{5'200.0, 5'000.0, 7'400.0, 8'900.0, 12'100.0};
    live->summary.scopes = {
        profile::ScopeSummary{.name = "frame",
                              .depth = 0,
                              .calls = 240,
                              .frames_with = 240,
                              .total_ns = 1'248'000'000,
                              .share = 1.0,
                              .per_frame = live->summary.frame},
        profile::ScopeSummary{
            .name = "draw",
            .depth = 1,
            .calls = 240,
            .frames_with = 240,
            .total_ns = 816'000'000,
            .share = 0.65,
            .per_frame = profile::DurationStats{3'400.0, 3'300.0, 4'800.0, 5'900.0, 8'200.0}},
        profile::ScopeSummary{
            .name = "hud",
            .depth = 1,
            .calls = 240,
            .frames_with = 240,
            .total_ns = 192'000'000,
            .share = 0.15,
            .per_frame = profile::DurationStats{800.0, 780.0, 1'100.0, 1'400.0, 2'000.0}}};
    live->recent_frame_ms = {5.0f, 5.2f,  4.9f, 6.1f, 5.3f, 8.9f, 5.0f, 4.8f,
                             5.4f, 12.1f, 5.1f, 5.0f, 5.2f, 4.9f, 5.5f, 5.0f};
    return live;
}

}  // namespace unbound::tools
