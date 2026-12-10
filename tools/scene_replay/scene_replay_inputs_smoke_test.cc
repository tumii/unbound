/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// End-to-end smoke for the recorded inputs of a replay: a scripted two-agent roam scene recorded
// by runSceneReplay, opened with ReplayReader and published through SpoolPublisher, shows agent
// 1's jets, thrust, walk and jump in SessionView::replay_inputs at the times the script set them.

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <optional>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

#include "src/unbound/audio/sound_queue.hpp"
#include "src/unbound/config/game_config.hpp"
#include "src/unbound/config/loadout_config.hpp"
#include "src/unbound/replay/playback_clock.hpp"
#include "src/unbound/replay/reader.hpp"
#include "src/unbound/replay/replay_codec.hpp"
#include "src/unbound/session/session_feed.hpp"
#include "src/unbound/session/session_view.hpp"
#include "src/unbound/shell/session_datums.hpp"
#include "src/unbound/world/map_data.hpp"
#include "tools/scene_replay/scene_replay_args.hpp"
#include "tools/scene_replay/scene_replay_run.hpp"
#include "tools/scene_viewer/scene_map.hpp"
#include "tools/scene_viewer/scene_runner.hpp"
#include "unbound/common/units.hpp"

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

std::optional<ReplayAgentInput> entryOf(std::vector<ReplayAgentInput> const& inputs,
                                        std::uint64_t id) {
    for (ReplayAgentInput const& e : inputs) {
        if (e.agent_id == id) return e;
    }
    return std::nullopt;
}

TEST(SceneReplayInputsSmoke, ScriptedControlsShowInThePublishedReplayInputs) {
    std::vector<std::string_view> const args = {
        "--out",      "inputs.replay.ubd",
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
        std::filesystem::path(::testing::TempDir()) / "scene_replay_inputs_smoke";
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
    auto inputs_at = [&](std::int64_t ms) {
        clock.jumpTo(reader.start() + NanosecondI64{ms * k_ms * ns});
        publisher.publish(reader, clock, true, false, false, "inputs", 0, &view, &sounds, &loops);
        return *view.current().replay_inputs;
    };

    std::vector<ReplayAgentInput> const jetting = inputs_at(300);
    std::optional<ReplayAgentInput> const one = entryOf(jetting, 1);
    std::optional<ReplayAgentInput> const zero = entryOf(jetting, 0);
    ASSERT_TRUE(one.has_value());
    ASSERT_TRUE(zero.has_value());
    EXPECT_TRUE(one->input.controls.jet_held);
    EXPECT_GT(one->input.controls.thrust_z, 0);
    EXPECT_TRUE(one->input.controls.move_forward);
    EXPECT_FALSE(zero->input.controls.jet_held);
    EXPECT_EQ(zero->input.controls.thrust_z, 0);
    EXPECT_FALSE(zero->input.controls.move_forward);

    std::optional<ReplayAgentInput> const done = entryOf(inputs_at(700), 1);
    ASSERT_TRUE(done.has_value());
    EXPECT_FALSE(done->input.controls.jet_held);

    std::optional<ReplayAgentInput> const jumped = entryOf(inputs_at(1050), 1);
    ASSERT_TRUE(jumped.has_value());
    EXPECT_TRUE(jumped->input.intents.jump_pressed);
}

}  // namespace
}  // namespace unbound::tools
