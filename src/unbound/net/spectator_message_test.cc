/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/net/spectator_message.hpp"

#include <cstddef>
#include <cstdint>
#include <limits>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/net/fragment.hpp"
#include "src/unbound/net/messages.hpp"
#include "unbound/common/enum.hpp"
#include "unbound/state/spectator_list.hpp"

// The k_spectators codec.
namespace unbound {
namespace {

using Bytes = std::vector<std::byte>;

std::string const k_longest_name(k_max_player_name_bytes, 'x');

/// \brief One name of rawDatagram: `length` is what the wire claims, whatever `bytes` holds.
struct RawName {
    std::size_t length = 0;
    std::string bytes;
};
RawName honest(std::string const& name) { return {name.size(), name}; }

/// \brief A datagram of the documented layout with every field free to be out of range.
Bytes rawDatagram(std::size_t total, std::size_t count, std::vector<RawName> const& names,
                  MessageType type = MessageType::k_spectators) {
    Bytes out{std::byte{toUnderlying(type)}, static_cast<std::byte>(total),
              static_cast<std::byte>(count)};
    for (RawName const& name : names) {
        out.push_back(static_cast<std::byte>(name.length));
        for (char const c : name.bytes) out.push_back(static_cast<std::byte>(c));
    }
    return out;
}

SpectatorList longestList() {
    return {.total = std::numeric_limits<std::uint8_t>::max(),
            .names = std::vector<std::string>(k_max_listed_spectators, k_longest_name)};
}

TEST(SpectatorMessageTest, RoundTripsEveryClassOfList) {
    std::vector<std::pair<std::string, SpectatorList>> const classes = {
        {"empty", {}},
        {"one name", {.total = 1, .names = {"ada"}}},
        {"an empty name between two others", {.total = 3, .names = {"ada", "", "bob"}}},
        {"the longest name", {.total = 1, .names = {k_longest_name}}},
        {"as many names as fit",
         {.total = k_max_listed_spectators,
          .names = std::vector<std::string>(k_max_listed_spectators, "n")}},
        {"more people than names", {.total = 200, .names = {"ada", "bob"}}},
        {"people without a name listed", {.total = 7, .names = {}}},
        {"the longest list", longestList()},
        {"the same name twice", {.total = 2, .names = {"ada", "ada"}}},
    };
    for (auto const& [name, list] : classes) {
        Bytes const datagram = encodeSpectators(list);
        EXPECT_EQ(messageType(datagram), MessageType::k_spectators) << name;
        EXPECT_TRUE(decodeSpectators(datagram) == list) << name;
    }
}

// Names are bytes: what is no text comes back as it was sent.
TEST(SpectatorMessageTest, NamesThatAreNoValidTextRoundTrip) {
    SpectatorList const list{
        .total = 4, .names = {std::string("a\0b", 3), "\xFF\xFE", "\xC3", "line\nfeed\x1B[31m"}};
    EXPECT_TRUE(decodeSpectators(encodeSpectators(list)) == list);
}

TEST(SpectatorMessageTest, HasTheDocumentedLayout) {
    EXPECT_EQ(encodeSpectators({.total = 9, .names = {"ada", "", "bo"}}),
              rawDatagram(9, 3, {honest("ada"), honest(""), honest("bo")}));
    EXPECT_EQ(encodeSpectators({}), rawDatagram(0, 0, {}));
}

TEST(SpectatorMessageTest, TheLongestListNeedsNoFragments) {
    EXPECT_LE(encodeSpectators(longestList()).size(), k_max_whole_payload_bytes);
}

TEST(SpectatorMessageTest, AnotherMessageTypeThrows) {
    Bytes const other = rawDatagram(1, 1, {honest("ada")}, MessageType::k_roster);
    EXPECT_THROW((void)decodeSpectators(other), std::runtime_error);
    EXPECT_THROW((void)decodeSpectators(encodePing(1)), std::runtime_error);
}

// Cut anywhere: inside the counts, before a name's length and inside a name.
TEST(SpectatorMessageTest, EveryTruncationThrows) {
    Bytes const whole = encodeSpectators({.total = 5, .names = {"ada", "", "bob"}});
    for (std::size_t size = 0; size < whole.size(); ++size) {
        Bytes const cut(whole.begin(), whole.begin() + static_cast<std::ptrdiff_t>(size));
        EXPECT_THROW((void)decodeSpectators(cut), std::runtime_error) << size << " bytes";
    }
}

TEST(SpectatorMessageTest, ANameCountAboveTheMaximumThrows) {
    auto const listing = [](std::size_t count) {
        return rawDatagram(255, count, std::vector<RawName>(count, honest("n")));
    };
    EXPECT_EQ(decodeSpectators(listing(k_max_listed_spectators)).names.size(),
              k_max_listed_spectators);
    EXPECT_THROW((void)decodeSpectators(listing(k_max_listed_spectators + 1)), std::runtime_error);
    EXPECT_THROW((void)decodeSpectators(listing(255)), std::runtime_error);
}

TEST(SpectatorMessageTest, ANameCountAboveTheTotalThrows) {
    std::vector<RawName> const two = {honest("ada"), honest("bob")};
    EXPECT_EQ(decodeSpectators(rawDatagram(2, 2, two)).names.size(), 2u);
    EXPECT_THROW((void)decodeSpectators(rawDatagram(1, 2, two)), std::runtime_error);
    EXPECT_THROW((void)decodeSpectators(rawDatagram(0, 1, {honest("ada")})), std::runtime_error);
}

// Every byte the length claims is there, so the length alone is what is wrong.
TEST(SpectatorMessageTest, ANameLengthAboveTheMaximumThrows) {
    for (std::size_t const length : {k_max_player_name_bytes + 1, std::size_t{255}}) {
        Bytes const datagram = rawDatagram(1, 1, {honest(std::string(length, 'x'))});
        EXPECT_THROW((void)decodeSpectators(datagram), std::runtime_error) << length;
    }
}

TEST(SpectatorMessageTest, ANameLengthPastTheEndThrows) {
    EXPECT_THROW((void)decodeSpectators(rawDatagram(1, 1, {{4, "ada"}})), std::runtime_error);
    EXPECT_THROW((void)decodeSpectators(rawDatagram(1, 1, {{k_max_player_name_bytes, ""}})),
                 std::runtime_error);
    // The second name's length reaches past the end although the first one's is honest.
    EXPECT_THROW((void)decodeSpectators(rawDatagram(2, 2, {honest("ada"), {4, "bob"}})),
                 std::runtime_error);
}

TEST(SpectatorMessageTest, BytesAfterTheLastNameAreIgnored) {
    for (SpectatorList const& list :
         {SpectatorList{}, SpectatorList{.total = 3, .names = {"ada", "bob"}}}) {
        Bytes datagram = encodeSpectators(list);
        datagram.insert(datagram.end(), {std::byte{0xFF}, std::byte{0x00}, std::byte{0x41}});
        EXPECT_TRUE(decodeSpectators(datagram) == list);
    }
}

}  // namespace
}  // namespace unbound
