/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <limits>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

#include "src/unbound/replay/reader.hpp"
#include "src/unbound/replay/replay_codec.hpp"
#include "src/unbound/sync/agent_entry.hpp"
#include "src/unbound/sync/agent_fields.hpp"
#include "src/unbound/sync/agent_model.hpp"
#include "src/unbound/sync/record_delta.hpp"
#include "src/unbound/sync/serialization.hpp"
#include "src/unbound/sync/snapshot_records.hpp"
#include "src/unbound/sync/varint.hpp"
#include "tools/entry_tables/corpus.hpp"
#include "tools/entry_tables/train.hpp"
#include "unbound/common/units.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/state/world.hpp"

// tools/entry_tables: the probability table of the agent entry coding.
//   extract <replay> <out> <start_s> <duration_s>  a training file from a recording, 20 frames/s
//   train                                          writes src/unbound/sync/agent_model_data.inc
//   report                                         sizes and speed on the training files
// Seconds are 0 to 1e9. `train` and `report` read the committed training files. Exit codes:
// 0 success, 1 an unreadable file or a failed write, 2 a bad argument.

namespace {

using namespace unbound;
using namespace unbound::entry_tables;

constexpr std::string_view k_usage =
    "usage: entry_tables extract <replay> <out> <start_s> <duration_s> | train | report\n";
constexpr std::int64_t k_frame_step_ns = 50'000'000;
constexpr std::int64_t k_network_base_age_ns = 150'000'000;
constexpr std::int64_t k_delay_base_age_ns = 50'000'000;
constexpr int k_timing_passes = 20;
/// \brief The longest time an argument may name; in ns it stays well inside 64 bits.
constexpr double k_max_seconds = 1e9;

/// \brief `path` resolved against $BUILD_WORKING_DIRECTORY when set (bazel run), else as given.
std::filesystem::path resolvePath(std::string const& path) {
    char const* base = std::getenv("BUILD_WORKING_DIRECTORY");
    return base != nullptr ? std::filesystem::path{base} / path : std::filesystem::path{path};
}

/// \brief Writes `bytes` to `path`.
/// \throws std::runtime_error when that fails.
void writeFile(std::filesystem::path const& path, std::span<std::byte const> bytes) {
    std::ofstream out{path, std::ios::binary};
    for (std::byte const b : bytes) out.put(static_cast<char>(b));
    out.close();
    if (!out) throw std::runtime_error("cannot write " + path.string());
}

/// \brief The committed training files, read.
std::vector<std::vector<CorpusFrame>> loadCorpora() {
    std::vector<std::vector<CorpusFrame>> corpora;
    for (std::string_view const file : k_corpus_files)
        corpora.push_back(readCorpus(readFileBytes(file)));
    return corpora;
}

/// \brief The agents of `world` as a corpus frame.
/// \throws std::runtime_error when the field table does not cut a record.
CorpusFrame corpusFrame(WorldState const& world) {
    constexpr SnapshotSections k_sections = k_network_sections | SnapshotSections::k_loadouts;
    CorpusFrame frame{.tick_ns = toNanos(world.tick), .agents = {}};
    for (PlayerState const& agent : world.agents) {
        std::optional<SnapshotRecord> const record =
            ownerAgentRecord(world, k_sections, agent.spawn.agent_id);
        std::optional<AgentFields> const fields =
            record ? readAgentFields(k_sections, record->bytes) : std::nullopt;
        if (!fields) throw std::runtime_error("the field table does not fit the agent record");
        frame.agents.push_back(*fields);
    }
    return frame;
}

/// \brief The `extract` command.
void extract(std::string const& replay_file, std::string const& out_file, double start_s,
             double duration_s) {
    replay::ReplayReader reader(replay::decodeReplay(readFileBytes(resolvePath(replay_file))));
    std::int64_t const from = toNanos(reader.start()) + static_cast<std::int64_t>(start_s * 1e9);
    std::int64_t const to =
        std::min(toNanos(reader.end()), from + static_cast<std::int64_t>(duration_s * 1e9));
    std::vector<CorpusFrame> frames;
    for (std::int64_t t = from; t <= to; t += k_frame_step_ns)
        frames.push_back(corpusFrame(reader.worldAt(fromNanos(t))));
    std::vector<std::byte> const bytes = writeCorpus(frames);
    writeFile(resolvePath(out_file), bytes);
    std::cout << frames.size() << " frames, " << bytes.size() << " bytes\n";
}

/// \brief The `train` command.
/// \throws std::runtime_error outside of `bazel run`.
void train() {
    char const* workspace = std::getenv("BUILD_WORKSPACE_DIRECTORY");
    if (workspace == nullptr) throw std::runtime_error("run it with `bazel run`");
    std::string const text = modelSource(trainAgentModel(loadCorpora()));
    writeFile(std::filesystem::path{workspace} / "src/unbound/sync/agent_model_data.inc",
              std::as_bytes(std::span(text)));
}

/// \brief One entry's input, ready to code.
struct PreparedEntry {
    SnapshotRecord base;
    SnapshotRecord target;
    RecordHeads heads;
};

/// \brief `agent` with the countdowns, expiry ticks of `tick_ns`, turned into remaining times.
/// \detail Names every countdown of the record: each field walkAgent predicts to run down. One that
///   is missing here would stay an expiry tick in the report's delay stream entries.
AgentFields withRemainingTimes(AgentFields agent, std::int64_t tick_ns) {
    auto const convert = [&](AgentField f, std::int64_t k) {
        if (agent[f] != 0) agent[f] = (agent[f] - tick_ns) / k;
    };
    for (AgentField const f :
         {AgentField::k_jump_cooldown, AgentField::k_spawn_hold, AgentField::k_overcharge,
          AgentField::k_arm_cooldown, AgentField::k_arm_refill, AgentField::k_grapple_remaining,
          AgentField::k_melee_swing, AgentField::k_melee_cooldown})
        convert(f, 1);
    for (std::size_t slot = 0; slot < k_inventory_slot_count; ++slot) {
        std::int64_t const k =
            agent[AgentField::k_current_slot] == static_cast<std::int64_t>(slot) ? 1 : 2;
        convert(agentFieldAfter(AgentField::k_cooldown_0, slot), k);
        convert(agentFieldAfter(AgentField::k_reload_0, slot), k);
    }
    return agent;
}

/// \brief The public network entries of `corpus` with a base of k_network_base_age_ns.
std::vector<PreparedEntry> networkEntries(std::span<CorpusFrame const> corpus) {
    std::vector<PreparedEntry> entries;
    for (CorpusPair const& pair : corpusPairs(corpus, k_network_base_age_ns)) {
        auto const key = static_cast<std::uint64_t>((*pair.target)[AgentField::k_agent_id]);
        entries.push_back(
            {.base = {.key = key, .bytes = agentRecordBytes(*pair.base, k_network_sections, false)},
             .target = {.key = key,
                        .bytes = agentRecordBytes(*pair.target, k_network_sections, false)},
             .heads = {
                 .base = {.sections = k_network_sections, .tick_ns = pair.base_tick_ns},
                 .target = {.sections = k_network_sections, .tick_ns = pair.target_tick_ns}}});
    }
    return entries;
}

/// \brief The entries of `corpus` as the delay stream writes them, with a base of
///   k_delay_base_age_ns.
std::vector<PreparedEntry> delayEntries(std::span<CorpusFrame const> corpus) {
    constexpr SnapshotSections k_sections = SnapshotSections::k_loadouts;
    std::vector<PreparedEntry> entries;
    for (CorpusPair const& pair : corpusPairs(corpus, k_delay_base_age_ns)) {
        auto const key = static_cast<std::uint64_t>((*pair.target)[AgentField::k_agent_id]);
        AgentFields const base = withRemainingTimes(*pair.base, pair.base_tick_ns);
        AgentFields const target = withRemainingTimes(*pair.target, pair.target_tick_ns);
        entries.push_back(
            {.base = {.key = key, .bytes = agentRecordBytes(base, k_sections, true)},
             .target = {.key = key, .bytes = agentRecordBytes(target, k_sections, true)},
             .heads = {.base = {.sections = k_sections, .tick_ns = pair.base_tick_ns},
                       .target = {.sections = k_sections, .tick_ns = pair.target_tick_ns}}});
    }
    return entries;
}

/// \brief Appends `entry` in the byte coding of record_delta (k_fields).
void appendByteCoded(std::vector<std::byte>& out, PreparedEntry const& entry) {
    appendRecordEntry(out, RecordSection::k_agents, &entry.base, entry.target,
                      AgentEntryCoding::k_fields, entry.heads);
}

/// \brief Appends the range-coded body of `entry` with the shipped table.
void appendRangeCoded(std::vector<std::byte>& out, PreparedEntry const& entry) {
    appendAgentBody(out, entry.base.bytes, entry.target.bytes, entry.heads.base,
                    entry.heads.target);
}

/// \brief The mean bytes per entry of the byte coding, key included.
double meanByteCoded(std::span<PreparedEntry const> entries) {
    std::vector<std::byte> out;
    for (PreparedEntry const& entry : entries) appendByteCoded(out, entry);
    return static_cast<double>(out.size()) / static_cast<double>(entries.size());
}

/// \brief The mean bytes per entry of the range coding with the shipped table, key included.
double meanRangeCoded(std::span<PreparedEntry const> entries) {
    std::vector<std::byte> out;
    for (PreparedEntry const& entry : entries) {
        appendVarint(out, entry.target.key);
        appendRangeCoded(out, entry);
    }
    return static_cast<double>(out.size()) / static_cast<double>(entries.size());
}

/// \brief The nanoseconds the fastest of k_timing_passes calls of `pass` takes, per entry.
template <class Pass>
double fastestPass(std::size_t entries, Pass const& pass) {
    double best = std::numeric_limits<double>::max();
    for (int i = 0; i < k_timing_passes; ++i) {
        auto const start = std::chrono::steady_clock::now();
        pass();
        std::chrono::duration<double, std::nano> const taken =
            std::chrono::steady_clock::now() - start;
        best = std::min(best, taken.count());
    }
    return best / static_cast<double>(entries);
}

/// \brief Prints the speed of both codings on the changed ones of `entries`.
/// \throws std::runtime_error when a range-coded entry does not decode to its record.
void reportSpeed(std::vector<PreparedEntry> entries) {
    std::erase_if(entries, [](PreparedEntry const& e) { return e.base.bytes == e.target.bytes; });
    std::vector<std::byte> out;
    double const today = fastestPass(entries.size(), [&] {
        out.clear();
        for (PreparedEntry const& entry : entries) appendByteCoded(out, entry);
    });
    double const encode = fastestPass(entries.size(), [&] {
        out.clear();
        for (PreparedEntry const& entry : entries) appendRangeCoded(out, entry);
    });
    std::size_t wrong = 0;
    double const decode = fastestPass(entries.size(), [&] {
        std::size_t pos = 0;
        for (PreparedEntry const& entry : entries)
            if (readAgentBody(out, pos, entry.base.bytes, k_max_record_bytes, entry.heads.base,
                              entry.heads.target) != entry.target.bytes)
                ++wrong;
    });
    if (wrong != 0) throw std::runtime_error("an entry does not decode to its record");
    std::printf("  ns per changed entry (%zu): encode %.0f, decode %.0f, byte coding encode %.0f\n",
                entries.size(), encode, decode, today);
}

/// \brief The `report` command.
void report() {
    std::vector<std::vector<CorpusFrame>> const corpora = loadCorpora();
    for (std::size_t i = 0; i < corpora.size(); ++i) {
        std::vector<CorpusFrame> const& corpus = corpora[i];
        std::vector<PreparedEntry> const network = networkEntries(corpus);
        std::vector<PreparedEntry> const delay = delayEntries(corpus);
        AgentModel const other =
            trainAgentModel(std::span(corpora).subspan(corpora.size() - 1 - i, 1));
        double const today = meanByteCoded(network);
        double const shipped = meanEntryBytes(corpus, shippedAgentModel(), k_network_base_age_ns);
        double const crossed = meanEntryBytes(corpus, other, k_network_base_age_ns);
        double const delay_today = meanByteCoded(delay);
        double const delay_shipped = meanRangeCoded(delay);
        std::printf("%s\n", std::string(k_corpus_files[i]).c_str());
        std::printf("  bytes per public entry, base 150 ms (%zu entries): byte coding %.2f\n",
                    network.size(), today);
        std::printf("    shipped table %.2f (%.3f), trained on the other file %.2f (%.3f)\n",
                    shipped, shipped / today, crossed, crossed / today);
        std::printf("  bytes per delay stream entry, base 50 ms (%zu entries): byte coding %.2f\n",
                    delay.size(), delay_today);
        std::printf("    shipped table %.2f (%.3f)\n", delay_shipped, delay_shipped / delay_today);
        reportSpeed(network);
    }
}

/// \brief `text` as seconds; nullopt when it is no number in 0..k_max_seconds (nan is none).
std::optional<double> parseSeconds(std::string const& text) {
    try {
        double const seconds = std::stod(text);
        if (seconds >= 0.0 && seconds <= k_max_seconds) return seconds;
    } catch (std::logic_error const&) {
        return std::nullopt;
    }
    return std::nullopt;
}

/// \brief Runs the CLI; returns the exit code.
int run(std::vector<std::string> const& args) {
    try {
        if (args.size() == 5 && args[0] == "extract") {
            std::optional<double> const start_s = parseSeconds(args[3]);
            std::optional<double> const duration_s = parseSeconds(args[4]);
            if (!start_s.has_value() || !duration_s.has_value()) {
                std::cerr << k_usage;
                return 2;
            }
            extract(args[1], args[2], *start_s, *duration_s);
        } else if (args.size() == 1 && args[0] == "train") {
            train();
        } else if (args.size() == 1 && args[0] == "report") {
            report();
        } else {
            std::cerr << k_usage;
            return 2;
        }
    } catch (std::exception const& e) {
        std::cerr << "entry_tables: " << e.what() << "\n";
        return 1;
    }
    return 0;
}

}  // namespace

int main(int argc, char** argv) { return run({argv + 1, argv + argc}); }
