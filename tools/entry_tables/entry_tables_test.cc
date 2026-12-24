/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include <array>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <limits>
#include <map>
#include <optional>
#include <span>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/sync/agent_entry.hpp"
#include "src/unbound/sync/agent_fields.hpp"
#include "src/unbound/sync/agent_model.hpp"
#include "src/unbound/sync/record_delta.hpp"
#include "src/unbound/sync/serialization.hpp"
#include "src/unbound/sync/snapshot_records.hpp"
#include "src/unbound/sync/varint.hpp"
#include "tools/entry_tables/corpus.hpp"
#include "tools/entry_tables/train.hpp"

namespace unbound::entry_tables {
namespace {

using Bytes = std::vector<std::byte>;
using Corpus = std::vector<CorpusFrame>;
using F = AgentField;
using S = SnapshotSections;

/// The base age of a snapshot entry in play.
constexpr std::int64_t k_base_age_ns = 150'000'000;
/// The mean bytes of a public entry, base k_base_age_ns old, of the training files in the order of
/// k_corpus_files, as the zero runs and literals of its fields' differences from a prediction.
constexpr std::array<double, k_corpus_files.size()> k_run_coded_means = {35.83, 26.86};
/// The most an entry may take of that size.
constexpr double k_most_of_run_coding = 0.545;

/// The committed training files, in the order of k_corpus_files.
std::vector<Corpus> const& committedCorpora() {
    static std::vector<Corpus> const k_corpora = [] {
        std::vector<Corpus> read;
        for (std::string_view const path : k_corpus_files)
            read.push_back(readCorpus(readFileBytes(path)));
        return read;
    }();
    return k_corpora;
}

AgentFields agentWith(std::initializer_list<std::pair<F, std::int64_t>> values) {
    AgentFields fields;
    fields[F::k_form] = 1;
    for (auto const& [f, value] : values) fields[f] = value;
    return fields;
}

// ---- training files ----

/// Two frames in which an agent stays, one leaves and one joins, with outermost values.
Corpus sampleCorpus() {
    constexpr std::int64_t k_lowest = std::numeric_limits<std::int64_t>::min();
    constexpr std::int64_t k_highest = std::numeric_limits<std::int64_t>::max();
    return {{.tick_ns = 0,
             .agents = {agentWith({{F::k_agent_id, 1}, {F::k_armor, 70}, {F::k_shots, k_lowest}}),
                        agentWith({{F::k_agent_id, 300}, {F::k_held, 0x7FF}})}},
            {.tick_ns = 50'000'000,
             .agents = {agentWith({{F::k_agent_id, 1}, {F::k_armor, -7}, {F::k_shots, k_highest}}),
                        agentWith({{F::k_agent_id, 9}, {F::k_laser_mark, 5}})}},
            {.tick_ns = 100'000'000, .agents = {}}};
}

TEST(CorpusTest, FramesAreReadBackAsWritten) {
    EXPECT_EQ(readCorpus(writeCorpus(sampleCorpus())), sampleCorpus());
    EXPECT_EQ(readCorpus(writeCorpus({})), Corpus{});
    for (Corpus const& corpus : committedCorpora()) {
        ASSERT_FALSE(corpus.empty());
        EXPECT_EQ(readCorpus(writeCorpus(corpus)), corpus);
    }
}

/// A training file with the given first two lines and then `numbers` as varints.
Bytes corpusFile(std::string_view first_line, std::string_view names,
                 std::initializer_list<std::uint64_t> numbers) {
    Bytes bytes;
    for (std::string_view const line : {first_line, names}) {
        for (char const c : line) bytes.push_back(static_cast<std::byte>(c));
        bytes.push_back(static_cast<std::byte>('\n'));
    }
    for (std::uint64_t const n : numbers) appendVarint(bytes, n);
    return bytes;
}

constexpr std::string_view k_first_line = "unbound agent corpus 1";

TEST(CorpusTest, AFileThatNamesOtherFieldsReadsTheKnownOnesAndZeroForTheRest) {
    // One agent, id 7, in two frames; its first values are 7 7 7, then armor grows by 1 and the
    // unknown field by 2.
    Bytes const file = corpusFile(k_first_line, "agent_id no_such_field armor",
                                  {0, 1, 7, 0, zigzag(7), 0, zigzag(7), 0, zigzag(7),  //
                                   50, 1, 7, 1, zigzag(2), 0, zigzag(1)});
    AgentFields first;
    first[F::k_agent_id] = 7;
    first[F::k_armor] = 7;
    AgentFields second = first;
    second[F::k_armor] = 8;
    EXPECT_EQ(readCorpus(file),
              (Corpus{{.tick_ns = 0, .agents = {first}}, {.tick_ns = 50, .agents = {second}}}));
}

TEST(CorpusTest, ACutFileThrowsUnlessTheCutIsBetweenFrames) {
    Bytes const none = writeCorpus({});
    Corpus const frame = {sampleCorpus().front()};
    Bytes const file = writeCorpus(frame);
    for (std::size_t length = 0; length < file.size(); ++length) {
        std::span<std::byte const> const cut = std::span(file).first(length);
        if (length == none.size()) {
            EXPECT_EQ(readCorpus(cut), Corpus{});
        } else {
            EXPECT_THROW(static_cast<void>(readCorpus(cut)), std::runtime_error) << length;
        }
    }
}

TEST(CorpusTest, MalformedFilesThrow) {
    auto const rejects = [](Bytes const& file) {
        EXPECT_THROW(static_cast<void>(readCorpus(file)), std::runtime_error);
    };
    rejects({});
    rejects(corpusFile("unbound agent corpus 2", "agent_id armor", {}));
    rejects(corpusFile(k_first_line, "agent_id  armor", {}));
    rejects(corpusFile(k_first_line, "agent_id armor armor", {}));
    // A run past the last named field, and a flag of 2.
    rejects(corpusFile(k_first_line, "agent_id armor", {0, 1, 7, 3}));
    rejects(corpusFile(k_first_line, "grounded", {0, 1, 7, 0, zigzag(2)}));
}

TEST(CorpusTest, AFileThatIsNotThereThrows) {
    EXPECT_THROW(static_cast<void>(readFileBytes("tools/entry_tables/corpus/no_such_file")),
                 std::runtime_error);
}

// ---- pairs and records ----

TEST(CorpusPairsTest, PairsAnAgentWithItselfInTheFrameExactlyTheAgeBefore) {
    AgentFields const stays = agentWith({{F::k_agent_id, 1}});
    AgentFields const joins = agentWith({{F::k_agent_id, 2}});
    Corpus const corpus = {{.tick_ns = 0, .agents = {stays}},
                           {.tick_ns = 90, .agents = {stays}},
                           {.tick_ns = 100, .agents = {joins, stays}}};
    std::vector<CorpusPair> const pairs = corpusPairs(corpus, 100);
    ASSERT_EQ(pairs.size(), 1U);
    EXPECT_EQ(pairs[0].base, &corpus[0].agents[0]);
    EXPECT_EQ(pairs[0].target, &corpus[2].agents[1]);
    EXPECT_EQ(pairs[0].base_tick_ns, 0);
    EXPECT_EQ(pairs[0].target_tick_ns, 100);
    EXPECT_TRUE(corpusPairs(corpus, 95).empty());
}

TEST(AgentRecordBytesTest, TheFormFollowsOwnerAndSections) {
    AgentFields const agent = agentWith({{F::k_agent_id, 1}, {F::k_prev_position_x, 5}});
    AgentFields as_public = agent;
    as_public[F::k_form] = 0;
    as_public[F::k_prev_position_x] = 0;
    EXPECT_EQ(
        readAgentFields(k_network_sections, agentRecordBytes(agent, k_network_sections, true)),
        agent);
    EXPECT_EQ(
        readAgentFields(k_network_sections, agentRecordBytes(agent, k_network_sections, false)),
        as_public);
    EXPECT_EQ(readAgentFields(S::k_loadouts, agentRecordBytes(agent, S::k_loadouts, false)), agent);
}

// ---- the table ----

TEST(TrainAgentModelTest, TheShippedTableIsTheOneTheCommittedFilesTrainInAnyOrder) {
    std::vector<Corpus> const& corpora = committedCorpora();
    std::vector<Corpus> const reversed(corpora.rbegin(), corpora.rend());
    EXPECT_TRUE(trainAgentModel(corpora) == shippedAgentModel())
        << "rebuild the table: bazel run //tools/entry_tables -- train";
    EXPECT_TRUE(trainAgentModel(reversed) == shippedAgentModel());
}

TEST(ModelSourceTest, IsACommentLineThenEveryProbabilityInNodeOrderFollowedByAComma) {
    AgentModel model;
    for (std::size_t i = 0; i < model.p0.size(); ++i)
        model.p0.at(i) = static_cast<std::uint16_t>(4 + i % 4000);
    std::istringstream source(modelSource(model));
    std::string comment;
    std::getline(source, comment);
    EXPECT_TRUE(comment.starts_with("//")) << comment;
    std::vector<unsigned> read;
    unsigned p0 = 0;
    char comma = 0;
    while (source >> p0) {
        ASSERT_TRUE(source >> comma);
        ASSERT_EQ(comma, ',');
        read.push_back(p0);
    }
    EXPECT_TRUE(source.eof());
    EXPECT_EQ(read, std::vector<unsigned>(model.p0.begin(), model.p0.end()));
}

// ---- sizes ----

TEST(MeanEntryBytesTest, AnUnchangedAgentCostsItsKeyAndOneByteAndANewOneNothing) {
    AgentFields const stays = agentWith({{F::k_agent_id, 1}});
    AgentFields const joins = agentWith({{F::k_agent_id, 2}});
    Corpus const corpus = {{.tick_ns = 0, .agents = {stays}},
                           {.tick_ns = k_base_age_ns, .agents = {stays, joins}}};
    EXPECT_DOUBLE_EQ(meanEntryBytes(corpus, shippedAgentModel(), k_base_age_ns), 2.0);
    EXPECT_DOUBLE_EQ(meanEntryBytes(corpus, shippedAgentModel(), 2 * k_base_age_ns), 0.0);
}

/// The mean bytes of the same entries as meanEntryBytes', written by appendRecordEntry.
double meanAppendedEntry(Corpus const& corpus) {
    std::vector<CorpusPair> const pairs = corpusPairs(corpus, k_base_age_ns);
    Bytes entries;
    for (CorpusPair const& pair : pairs) {
        auto const key = static_cast<std::uint64_t>((*pair.target)[F::k_agent_id]);
        SnapshotRecord const base{.key = key,
                                  .bytes = agentRecordBytes(*pair.base, k_network_sections, false)};
        SnapshotRecord const target{
            .key = key, .bytes = agentRecordBytes(*pair.target, k_network_sections, false)};
        appendRecordEntry(
            entries, RecordSection::k_agents, &base, target, AgentEntryCoding::k_fields,
            RecordHeads{
                .base = SnapshotHead{.sections = k_network_sections, .tick_ns = pair.base_tick_ns},
                .target = {.sections = k_network_sections, .tick_ns = pair.target_tick_ns}});
    }
    return static_cast<double>(entries.size()) / static_cast<double>(pairs.size());
}

TEST(MeanEntryBytesTest, EntriesTakeAboutHalfOfTheRunCodingAlsoOnAMapTheTableNeverSaw) {
    std::vector<Corpus> const& corpora = committedCorpora();
    ASSERT_EQ(corpora.size(), 2U);
    for (std::size_t i = 0; i < corpora.size(); ++i) {
        SCOPED_TRACE(k_corpus_files.at(i));
        double const most = k_most_of_run_coding * k_run_coded_means.at(i);
        AgentModel const other = trainAgentModel(std::span(corpora).subspan(1 - i, 1));
        double const shipped_mean = meanEntryBytes(corpora[i], shippedAgentModel(), k_base_age_ns);
        double const other_mean = meanEntryBytes(corpora[i], other, k_base_age_ns);
        EXPECT_GT(shipped_mean, 0.0);
        EXPECT_LE(shipped_mean, most);
        EXPECT_GT(other_mean, 0.0);
        EXPECT_LE(other_mean, most);
        EXPECT_DOUBLE_EQ(meanAppendedEntry(corpora[i]), shipped_mean)
            << "the wire's entries are not the measured ones";
    }
}

// ---- the whole way ----

/// An agent's record in a snapshot, with its base record 150 ms before if it had one.
struct SentAgent {
    std::optional<Bytes> base;
    Bytes target;
};

TEST(EntryTablesSmokeTest, EveryAgentOfARecordingArrivesInFramesOfJoinedBodies) {
    Corpus const& corpus = committedCorpora().front();
    std::map<std::int64_t, CorpusFrame const*> by_tick;
    std::size_t sent = 0;
    for (CorpusFrame const& frame : corpus) {
        std::map<std::int64_t, AgentFields const*> before;
        auto const base_frame = by_tick.find(frame.tick_ns - k_base_age_ns);
        if (base_frame != by_tick.end())
            for (AgentFields const& a : base_frame->second->agents) before[a[F::k_agent_id]] = &a;
        by_tick[frame.tick_ns] = &frame;

        SnapshotHead const base_head{.sections = k_network_sections,
                                     .tick_ns = frame.tick_ns - k_base_age_ns};
        SnapshotHead const target_head{.sections = k_network_sections, .tick_ns = frame.tick_ns};
        std::vector<SentAgent> agents;
        Bytes bytes;
        for (AgentFields const& a : frame.agents) {
            SentAgent agent{.base = std::nullopt,
                            .target = agentRecordBytes(a, k_network_sections, false)};
            std::optional<std::span<std::byte const>> base;
            if (auto const old = before.find(a[F::k_agent_id]); old != before.end()) {
                agent.base = agentRecordBytes(*old->second, k_network_sections, false);
                base = *agent.base;
            }
            appendAgentBody(bytes, base, agent.target, base_head, target_head);
            agents.push_back(agent);
        }
        std::size_t pos = 0;
        for (SentAgent const& agent : agents) {
            std::optional<std::span<std::byte const>> base;
            if (agent.base.has_value()) base = *agent.base;
            ASSERT_EQ(
                readAgentBody(bytes, pos, base, k_max_agent_record_bytes, base_head, target_head),
                agent.target)
                << frame.tick_ns;
            ++sent;
        }
        ASSERT_EQ(pos, bytes.size());
    }
    EXPECT_GT(sent, 0U);
}

}  // namespace
}  // namespace unbound::entry_tables
