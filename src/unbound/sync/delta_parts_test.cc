/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/sync/delta_parts.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <optional>
#include <span>
#include <utility>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/sync/snapshot_records.hpp"

namespace unbound {
namespace {

using Bytes = std::vector<std::byte>;
using Parts = std::vector<Bytes>;
/// A section's entries, or one part's share of them, as plain lists.
using Entries = std::vector<Bytes>;
using Sections = std::array<Entries, k_record_section_count>;

constexpr std::size_t k_no_limit = std::size_t{1} << 20;

Bytes filled(std::size_t n, int value) { return Bytes(n, static_cast<std::byte>(value)); }

/// `count` entries of `size` bytes, each filled with its own value from `first` on.
Entries entries(std::size_t count, std::size_t size, int first = 1) {
    Entries out;
    for (std::size_t i = 0; i < count; ++i)
        out.push_back(filled(size, first + static_cast<int>(i)));
    return out;
}

Entries& at(Sections& s, RecordSection section) { return s[static_cast<std::size_t>(section)]; }

Bytes const k_head = filled(6, 0xA1);
Bytes const k_tail = filled(3, 0xB2);

/// The bytes of one part holding `s`: head, per section the count as LEB128 and the entries, tail.
Bytes partOf(Sections const& s) {
    Bytes out = k_head;
    for (Entries const& list : s) {
        std::size_t count = list.size();
        for (; count >= 0x80; count >>= 7) out.push_back(static_cast<std::byte>(count | 0x80));
        out.push_back(static_cast<std::byte>(count));
        for (Bytes const& e : list) out.insert(out.end(), e.begin(), e.end());
    }
    out.insert(out.end(), k_tail.begin(), k_tail.end());
    return out;
}

EncodedSection encoded(Entries const& list) {
    EncodedSection out;
    for (Bytes const& e : list) {
        out.bytes.insert(out.bytes.end(), e.begin(), e.end());
        out.ends.push_back(out.bytes.size());
    }
    return out;
}

using Replacements = std::array<std::vector<EntryReplacement>, k_record_section_count>;

/// packDeltaParts of `s` as shared entries, some of them replaced; an empty section is null.
std::optional<Parts> pack(Sections const& s, std::size_t limit, Replacements replaced = {}) {
    std::array<EncodedSection, k_record_section_count> shared;
    std::array<SectionEntries, k_record_section_count> sections;
    for (std::size_t i = 0; i < k_record_section_count; ++i) {
        if (s[i].empty()) continue;
        shared[i] = encoded(s[i]);
        sections[i] = {&shared[i], std::move(replaced[i])};
    }
    return packDeltaParts(k_head, sections, k_tail, limit);
}

/// A few entries in every section.
Sections everySection() {
    Sections s;
    at(s, RecordSection::k_agents) = entries(5, 20, 1);
    at(s, RecordSection::k_projectiles) = entries(4, 9, 20);
    at(s, RecordSection::k_explosions) = entries(3, 7, 40);
    at(s, RecordSection::k_deployables) = entries(2, 11, 60);
    at(s, RecordSection::k_flags) = entries(1, 5, 80);
    at(s, RecordSection::k_rubber_patches) = entries(1, 4, 90);
    return s;
}

TEST(EntryBytesTest, GivesEachEntrysOwnBytes) {
    Entries const list{filled(3, 1), filled(1, 2), filled(200, 3)};
    EncodedSection const section = encoded(list);
    for (std::size_t i = 0; i < list.size(); ++i) {
        std::span<std::byte const> const got = entryBytes(section, i);
        EXPECT_EQ(Bytes(got.begin(), got.end()), list[i]) << i;
    }
}

TEST(EntryBytesTest, EqualOffsetsAndAFirstOffsetOfZeroAreEmptyEntries) {
    EncodedSection const section{.bytes = {std::byte{1}, std::byte{2}, std::byte{3}},
                                 .ends = {0, 2, 2, 3, 3}};
    Entries const want{{}, {std::byte{1}, std::byte{2}}, {}, {std::byte{3}}, {}};
    for (std::size_t i = 0; i < want.size(); ++i) {
        std::span<std::byte const> const got = entryBytes(section, i);
        EXPECT_EQ(Bytes(got.begin(), got.end()), want[i]) << i;
    }
}

TEST(PackDeltaPartsTest, WithoutEntriesThereIsOnePartWhateverTheLimit) {
    for (std::size_t limit : {std::size_t{1}, k_no_limit}) {
        EXPECT_EQ(pack({}, limit), Parts{partOf({})}) << limit;
    }
}

TEST(PackDeltaPartsTest, WithRoomEveryEntryIsInPartZeroInSectionOrder) {
    EXPECT_EQ(pack(everySection(), k_no_limit), Parts{partOf(everySection())});
}

TEST(PackDeltaPartsTest, EntriesFillingAPartExactlyStayInItAndOneByteLessOpensANewOne) {
    for (RecordSection last :
         {RecordSection::k_agents, RecordSection::k_projectiles, RecordSection::k_explosions}) {
        SCOPED_TRACE(static_cast<int>(last));
        // The section of the last entry that can move; the later ones are empty.
        Sections s = everySection();
        for (RecordSection later : {RecordSection::k_projectiles, RecordSection::k_explosions}) {
            if (later > last) at(s, later).clear();
        }
        std::size_t const exact = partOf(s).size();
        EXPECT_EQ(pack(s, exact), Parts{partOf(s)});

        Sections first = s;
        at(first, last).pop_back();
        Sections second;
        at(second, last) = {at(s, last).back()};
        EXPECT_EQ(pack(s, exact - 1), (Parts{partOf(first), partOf(second)}));
    }
}

TEST(PackDeltaPartsTest, TheSecondCountByteOfThe128thEntryCountsAgainstTheLimit) {
    for (RecordSection section :
         {RecordSection::k_agents, RecordSection::k_projectiles, RecordSection::k_explosions}) {
        SCOPED_TRACE(static_cast<int>(section));
        Sections full;
        at(full, section) = entries(128, 2, 0);
        std::size_t const with_two_count_bytes = partOf(full).size();
        EXPECT_EQ(pack(full, with_two_count_bytes), Parts{partOf(full)});

        Sections first = full;
        at(first, section).pop_back();
        Sections second;
        at(second, section) = {at(full, section).back()};
        // Room for the entry's own bytes, but not for the longer count.
        ASSERT_EQ(partOf(first).size() + 2, with_two_count_bytes - 1);
        EXPECT_EQ(pack(full, with_two_count_bytes - 1), (Parts{partOf(first), partOf(second)}));
    }
}

TEST(PackDeltaPartsTest, PartsFillInAgentProjectileExplosionOrder) {
    Sections const s = everySection();
    Parts want;
    Sections frame;
    for (RecordSection f :
         {RecordSection::k_deployables, RecordSection::k_flags, RecordSection::k_rubber_patches}) {
        at(frame, f) = s[static_cast<std::size_t>(f)];
    }
    want.push_back(partOf(frame));
    for (RecordSection m :
         {RecordSection::k_agents, RecordSection::k_projectiles, RecordSection::k_explosions}) {
        for (Bytes const& e : s[static_cast<std::size_t>(m)]) {
            Sections lone;
            at(lone, m) = {e};
            want.push_back(partOf(lone));
        }
    }
    EXPECT_EQ(pack(s, 1), want);
}

TEST(PackDeltaPartsTest, EmptySharedEntriesCountLikeAnyOther) {
    Bytes const five = filled(5, 0x55);
    for (RecordSection section :
         {RecordSection::k_agents, RecordSection::k_projectiles, RecordSection::k_explosions}) {
        SCOPED_TRACE(static_cast<int>(section));
        auto only = [section](Entries list) {
            Sections s;
            at(s, section) = std::move(list);
            return s;
        };
        Sections const s = only({{}, five, {}});
        std::size_t const whole = partOf(s).size();
        EXPECT_EQ(pack(s, whole), Parts{partOf(s)});
        // The middle entry is over the limit, so it stands alone and the last opens a part.
        EXPECT_EQ(pack(s, whole - 1),
                  (Parts{partOf(only({{}})), partOf(only({five})), partOf(only({{}}))}));
    }
    for (RecordSection section :
         {RecordSection::k_deployables, RecordSection::k_flags, RecordSection::k_rubber_patches}) {
        SCOPED_TRACE(static_cast<int>(section));
        Sections s;
        at(s, section) = {{}, five, {}};
        EXPECT_EQ(pack(s, 1), Parts{partOf(s)});
    }
}

/// `s` with `replaced` written into it: what the viewer gets.
Sections applied(Sections s, Replacements const& replaced) {
    for (std::size_t i = 0; i < k_record_section_count; ++i) {
        for (EntryReplacement const& r : replaced[i]) s[i].at(r.index) = r.bytes;
    }
    return s;
}

/// Replacing entries equals packing the replaced bytes directly, for every limit up to the whole.
void expectAsIfDirect(Sections const& s, Replacements const& replaced) {
    Sections const direct = applied(s, replaced);
    std::size_t const whole = partOf(direct).size();
    for (std::size_t limit = 1; limit <= whole + 1; ++limit) {
        EXPECT_EQ(pack(s, limit, replaced), pack(direct, limit)) << "limit " << limit;
    }
    EXPECT_EQ(pack(s, whole, replaced), Parts{partOf(direct)});
}

TEST(PackDeltaPartsTest, AReplacedEntryPacksAsIfItWereTheSharedOne) {
    Sections const s = everySection();
    for (std::size_t section = 0; section < k_record_section_count; ++section) {
        std::size_t const count = s[section].size();
        std::size_t const shared_size = s[section][0].size();
        for (std::size_t index : {std::size_t{0}, count / 2, count - 1}) {
            for (std::size_t size : {std::size_t{0}, shared_size - 1, shared_size, shared_size + 1,
                                     shared_size + 150}) {
                SCOPED_TRACE(::testing::Message()
                             << "section " << section << " index " << index << " size " << size);
                Replacements replaced;
                replaced[section] = {{index, filled(size, 0xEE)}};
                expectAsIfDirect(s, replaced);
            }
        }
    }
}

TEST(PackDeltaPartsTest, SeveralReplacementsInOneAndInTwoSectionsPackAsIfShared) {
    Sections const s = everySection();
    auto const agents = static_cast<std::size_t>(RecordSection::k_agents);
    auto const projectiles = static_cast<std::size_t>(RecordSection::k_projectiles);
    Replacements neighbours;
    neighbours[agents] = {{1, filled(33, 0xE1)}, {2, filled(4, 0xE2)}};
    expectAsIfDirect(s, neighbours);
    Replacements both;
    both[agents] = {{0, filled(33, 0xE1)}, {4, {}}};
    both[projectiles] = {{0, filled(2, 0xE2)}, {3, filled(40, 0xE3)}};
    expectAsIfDirect(s, both);
}

TEST(PackDeltaPartsTest, AReplacementsSizeMovesTheCutOfLaterEntries) {
    Entries const e = entries(4, 10);
    auto agents_only = [](Entries list) {
        Sections s;
        at(s, RecordSection::k_agents) = std::move(list);
        return s;
    };
    std::size_t const two_fit = partOf(agents_only({e[0], e[1]})).size();
    EXPECT_EQ(pack(agents_only(e), two_fit),
              (Parts{partOf(agents_only({e[0], e[1]})), partOf(agents_only({e[2], e[3]}))}));

    Bytes const longer = filled(11, 0xEE);
    Replacements replaced;
    replaced[static_cast<std::size_t>(RecordSection::k_agents)] = {{0, longer}};
    EXPECT_EQ(pack(agents_only(e), two_fit, replaced),
              (Parts{partOf(agents_only({longer})), partOf(agents_only({e[1], e[2]})),
                     partOf(agents_only({e[3]}))}));
}

TEST(PackDeltaPartsTest, FrameEntriesOverTheLimitStayInPartZeroAlone) {
    Sections frame;
    at(frame, RecordSection::k_deployables) = entries(3, 40, 60);
    at(frame, RecordSection::k_flags) = entries(2, 30, 80);
    at(frame, RecordSection::k_rubber_patches) = entries(2, 30, 90);
    Sections moving;
    at(moving, RecordSection::k_agents) = entries(2, 1, 1);
    at(moving, RecordSection::k_explosions) = entries(1, 1, 5);
    Sections all = frame;
    at(all, RecordSection::k_agents) = at(moving, RecordSection::k_agents);
    at(all, RecordSection::k_explosions) = at(moving, RecordSection::k_explosions);

    std::size_t const limit = partOf(frame).size() - 1;
    ASSERT_LE(partOf(moving).size(), limit);
    EXPECT_EQ(pack(all, limit), (Parts{partOf(frame), partOf(moving)}));
}

TEST(PackDeltaPartsTest, AnEntryOverTheLimitStandsAlone) {
    Bytes const huge = filled(500, 0x77);
    Entries const small = entries(2, 5);
    Sections s;
    at(s, RecordSection::k_agents) = {small[0], huge, small[1]};
    auto lone = [](Bytes const& e) {
        Sections one;
        at(one, RecordSection::k_agents) = {e};
        return partOf(one);
    };
    EXPECT_EQ(pack(s, 100), (Parts{lone(small[0]), lone(huge), lone(small[1])}));
    // As the first entry it leaves part 0 without entries.
    at(s, RecordSection::k_agents) = {huge, small[0]};
    EXPECT_EQ(pack(s, 100), (Parts{partOf({}), lone(huge), lone(small[0])}));
}

TEST(PackDeltaPartsTest, MoreThanTheMostPartsIsNullopt) {
    Sections s;
    at(s, RecordSection::k_agents) = entries(100, 1);
    at(s, RecordSection::k_projectiles) = entries(100, 1);
    at(s, RecordSection::k_explosions) = entries(k_max_delta_parts - 201, 1);
    std::optional<Parts> const most = pack(s, 1);
    ASSERT_TRUE(most.has_value());
    EXPECT_EQ(most->size(), k_max_delta_parts);

    at(s, RecordSection::k_explosions).push_back(filled(1, 9));
    EXPECT_FALSE(pack(s, 1).has_value());
    EXPECT_EQ(pack(s, k_no_limit), Parts{partOf(s)});
}

}  // namespace
}  // namespace unbound
