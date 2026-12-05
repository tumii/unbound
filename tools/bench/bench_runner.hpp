/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

#include "src/unbound/config/game_config.hpp"
#include "src/unbound/replay/replay_codec.hpp"
#include "src/unbound/world/map_data.hpp"
#include "tools/bench/client_frame_work.hpp"
#include "tools/scene_viewer/scene_script.hpp"
#include "unbound/common/units.hpp"
#include "unbound/profile/profile_data.hpp"

namespace unbound::bench {

/// \brief What a bench run measured: threads[0] "sim" (budget k_physics_tick_ns), threads[1]
///   "main" (budget k_main_frame_budget_ns), threads[2] "knowledge" (budget k_knowledge_period;
///   one frame per knowledge step, each holding one depth-0 "knowledge.step"), threads[3]
///   "overlays" (budget k_main_frame_budget_ns; one frame per overlays job, each holding the
///   depth-0 "overlays.parts" then "overlays.tilts"), and with debris enabled threads[4] "debris"
///   (budget k_main_frame_budget_ns; one frame per debris job, each holding one depth-0
///   "debris.step"), every frame kept, no warm-up; agent counts of the first and last world; ticks
///   = sim frames.
struct BenchResult {
    std::vector<profile::ThreadCapture> threads;
    std::size_t agents_first = 0;
    std::size_t agents_last = 0;
    std::int64_t ticks = 0;
};

/// \brief Runs `script` from buildSceneSetup(script, base_map, config) for ticks 0 to
///   lastSceneTick(script) inclusive.
/// \detail Per tick, a "sim" frame: scope "sim.step_world" around stepWorld(world,
///   sceneInputsForTick(script, world, tick), map, &timing), with recordStepTiming(timing)
///   called while it is open (the nine sim.* at depth 1). Then, when the stepped world holds
///   agent 0, a "main" frame: ClientFrameWork::run(stepped, nullptr, 0, that tick's agent-0
///   controls, map), after which, outside the frame, the knowledge step and overlays job it
///   submitted (if any) are
///   waited for (ClientFrameWork::settle). agents_first = the setup world's agent count,
///   agents_last = the last stepped world's. The scope names and counts are the same on every run
///   of the same script; only durations differ. The calling thread's installed profile is restored
///   on return.
///   The ClientFrameWork is built with `debris` (the "main.debris" scope when enabled).
/// \pre `script` came from parseSceneArgs.
[[nodiscard]] BenchResult runSceneBench(tools::SceneScript const& script, GameMap const& base_map,
                                        GameConfig const& config, DebrisBenchOptions debris = {});

/// \brief Where and for whom a replay bench runs.
struct ReplayBenchOptions {
    std::optional<std::uint64_t> viewer;
    NanosecondI64 from{};
    std::optional<NanosecondI64> to;
    /// The ClientFrameWork's debris mirror.
    DebrisBenchOptions debris;
};

/// \brief Runs the records of `replay` in file order through a ChainDecoder.
/// \detail A decoded world record (deserializeWorldState with its presentation) becomes the
///   current world; the one it replaces becomes `before`. A decoded input record at time t, with
///   t in [from, to] (to empty: no upper bound), the current world's time equal to t and `before`
///   present, yields one "sim" frame: "sim.step_world" around stepWorld(before with
///   rules.constraint = freeHeading(), input, map, &timing) plus recordStepTiming. A world record
///   at time t in [from, to] whose viewer (options.viewer, else the agent of the latest k_viewer
///   record at or before t counted from the latest k_world_key at or before t -- a k_viewer written
///   after a key at the key's own time counts for that key's world; a k_viewer payload that is not
///   8 bytes is ignored) names an agent of that world yields one "main" frame:
///   ClientFrameWork::run(world, its presentation, viewer, PlayerControls{}, map), then settle
///   outside the frame (as in runSceneBench), run once the
///   records after it up to the next world or input record (or the end) have been read. Other
///   records are skipped. A server-high file of N ticks gives N - 1 sim frames; a client file gives
///   no sim frames; no viewer gives no main frames. agents_first/last = agent counts of the first
///   and last decoded world in the window (0 when none). The calling thread's installed profile is
///   restored on return.
/// \pre `replay` decoded from a file of this build (decodeReplay); `map` is the file's map.
/// \throws std::runtime_error when a record does not decode (ChainDecoder, deserialize*).
[[nodiscard]] BenchResult runReplayBench(replay::DecodedReplay const& replay, GameMap const& map,
                                         ReplayBenchOptions const& options);

}  // namespace unbound::bench
