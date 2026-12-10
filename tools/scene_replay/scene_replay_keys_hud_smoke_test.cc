/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// End-to-end smoke for the keymap of a replayed agent: a scripted two-agent roam scene recorded by
// runSceneReplay, published through SpoolPublisher into a SessionView, then turned into a HudState
// through hudStateInputFrom and buildHudState with the shell following agent 1, lights agent 1's
// recorded jet, thrust and walk keys while the script holds them.

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

#include "src/unbound/audio/sound_queue.hpp"
#include "src/unbound/config/game_config.hpp"
#include "src/unbound/config/loadout_config.hpp"
#include "src/unbound/render/view_state.hpp"
#include "src/unbound/replay/playback_clock.hpp"
#include "src/unbound/replay/reader.hpp"
#include "src/unbound/replay/replay_codec.hpp"
#include "src/unbound/session/session_feed.hpp"
#include "src/unbound/session/session_view.hpp"
#include "src/unbound/shell/hud_state.hpp"
#include "src/unbound/shell/session_datums.hpp"
#include "src/unbound/world/map_data.hpp"
#include "tools/scene_replay/scene_replay_args.hpp"
#include "tools/scene_replay/scene_replay_run.hpp"
#include "tools/scene_viewer/scene_map.hpp"
#include "tools/scene_viewer/scene_runner.hpp"
#include "unbound/common/units.hpp"
#include "unbound/state/agent.hpp"

namespace unbound::tools {
namespace {

constexpr std::int64_t k_ms = 1'000'000;

std::vector<std::byte> readBytes(std::filesystem::path const& path) {
    std::ifstream in(path, std::ios::binary);
    std::string const text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    std::vector<std::byte> bytes(text.size());
    for (std::size_t i = 0; i < text.size(); ++i) bytes[i] = static_cast<std::byte>(text[i]);
    return bytes;
}

PlayerState const* agentIn(SessionView const& view, std::uint64_t id) {
    for (PlayerState const& s : *view.others) {
        if (s.spawn.agent_id == id) return &s;
    }
    return nullptr;
}

TEST(SceneReplayKeysHudSmoke, FollowingAReplayedAgentLightsItsRecordedKeys) {
    std::vector<std::string_view> const args = {
        "--out",      "keys.replay.ubd",
        "--mode",     "roam",
        "--map",      "t2_katabatic",
        "--spawn-xy", "0,0",
        "--ego-team", "0",
        "--agent",    "team=0,x=6000,y=0",
        "--do",       "1:jet:500@100,1:thrust_z:u:500@100,1:move:f:500@100,1:jump@1000",
        "--until",    "1300"};
    auto const parsed = parseSceneReplayArgs(args);
    ASSERT_TRUE(std::holds_alternative<SceneReplayArgs>(parsed)) << std::get<std::string>(parsed);
    SceneReplayArgs const& scene = std::get<SceneReplayArgs>(parsed);
    installLoadoutChoices();
    GameMap const map = resolveSceneMap(scene.script.map_name);
    GameConfig const config = loadSceneConfig(scene.script);
    std::filesystem::path const work =
        std::filesystem::path(::testing::TempDir()) / "scene_replay_keys_hud_smoke";
    std::filesystem::remove_all(work);
    std::filesystem::create_directories(work);
    SceneReplayResult const result = runSceneReplay(scene, map, config, work, {});

    replay::ReplayReader reader(replay::decodeReplay(readBytes(result.file)));
    ASSERT_TRUE(reader.hasWorld());
    replay::PlaybackClock clock(reader.start(), reader.end());
    SpoolPublisher publisher;
    SessionViewBuilder view;
    SoundQueue sounds;
    SoundSceneQueue loops;
    auto hud_at = [&](std::int64_t ms) {
        clock.jumpTo(reader.start() + NanosecondI64{ms * k_ms * ns});
        publisher.publish(reader, clock, true, false, false, "keys", 0, &view, &sounds, &loops);
        SessionView const current = view.current();
        PlayerState const* followed = agentIn(current, 1);
        EXPECT_NE(followed, nullptr);
        app::ShellHudInputs shell;
        shell.followed = followed;
        return app::buildHudState(app::hudStateInputFrom(current, shell));
    };

    HudState const jetting = hud_at(300);
    EXPECT_TRUE(jetting.keymap_followed);
    EXPECT_TRUE(jetting.keys.jet);
    EXPECT_TRUE(jetting.keys.up);
    EXPECT_TRUE(jetting.keys.move_forward);

    HudState const done = hud_at(700);
    EXPECT_FALSE(done.keys.jet);
}

}  // namespace
}  // namespace unbound::tools
