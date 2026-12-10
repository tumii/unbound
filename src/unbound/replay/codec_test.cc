/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

#include "src/unbound/replay/replay_codec.hpp"
#include "src/unbound/replay/replay_format.hpp"
#include "src/unbound/sync/byte_delta.hpp"
#include "src/unbound/sync/serialization.hpp"
#include "unbound/common/game_version.hpp"
#include "unbound/common/units.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

// replay_codec.hpp: the header/record codec (byte layout from the Doxygen) and ChainDecoder.
namespace unbound::replay {
namespace {

// Offsets inside the documented header layout: u32 magic | u8 version year | u8 version week |
// u8 version letter | u8 snapshot | u8 role | u8 fidelity | i64 started | u8 stem length | stem.
constexpr std::size_t k_version_year_offset = 4;
constexpr std::size_t k_version_week_offset = 5;
constexpr std::size_t k_version_letter_offset = 6;
constexpr std::size_t k_snapshot_offset = 7;
constexpr std::size_t k_role_offset = 8;
constexpr std::size_t k_fidelity_offset = 9;
constexpr std::size_t k_fixed_header_bytes = 19;
// Inside one record: u8 kind | i64 time | u32 length.
constexpr std::size_t k_record_time_offset = 1;

std::vector<std::byte> bytesOf(std::string const& text) {
    std::vector<std::byte> out;
    for (char c : text) out.push_back(static_cast<std::byte>(c));
    return out;
}

Record rec(RecordKind kind, std::int64_t time_ns, std::vector<std::byte> payload) {
    return Record{kind, NanosecondI64{time_ns * ns}, std::move(payload)};
}

Header sampleHeader() {
    return Header{Role::k_client, Fidelity::k_high, "arx_novena_ta", 1'700'000'000};
}

std::vector<std::byte> fileOf(Header const& header, std::vector<Record> const& records) {
    std::vector<std::byte> out = encodeHeader(header);
    for (Record const& r : records) {
        std::vector<std::byte> const bytes = encodeRecord(r);
        out.insert(out.end(), bytes.begin(), bytes.end());
    }
    return out;
}

void expectSameRecords(std::vector<Record> const& expected, std::vector<Record> const& actual) {
    ASSERT_EQ(expected.size(), actual.size());
    for (std::size_t i = 0; i < expected.size(); ++i) {
        EXPECT_EQ(expected[i].kind, actual[i].kind) << i;
        EXPECT_QUANTITY_EQ(expected[i].time, actual[i].time);
        EXPECT_EQ(expected[i].payload, actual[i].payload) << i;
    }
}

std::vector<Record> sampleRecords() {
    return {rec(RecordKind::k_world_key, 0, bytesOf("world")),
            rec(RecordKind::k_message, 0, {}),
            rec(RecordKind::k_viewer, 0, bytesOf("12345678")),
            rec(RecordKind::k_world_delta, 10'000'000, bytesOf("d")),
            rec(RecordKind::k_input_key, 10'000'000, bytesOf("input")),
            rec(RecordKind::k_input_delta, 20'000'000, bytesOf("id")),
            rec(RecordKind::k_message, 30'000'000, bytesOf("message"))};
}

TEST(ReplayCodecTest, HeaderAndRecordsRoundTrip) {
    Header const header = sampleHeader();
    std::vector<Record> const records = sampleRecords();
    DecodedReplay const decoded = decodeReplay(fileOf(header, records));
    EXPECT_EQ(decoded.header.role, header.role);
    EXPECT_EQ(decoded.header.fidelity, header.fidelity);
    EXPECT_EQ(decoded.header.map_stem, header.map_stem);
    EXPECT_EQ(decoded.header.started_unix_s, header.started_unix_s);
    expectSameRecords(records, decoded.records);
    EXPECT_FALSE(decoded.truncated);
}

TEST(ReplayCodecTest, AHeaderWithNoRecordsDecodesToNoRecords) {
    DecodedReplay const decoded = decodeReplay(encodeHeader(sampleHeader()));
    EXPECT_TRUE(decoded.records.empty());
    EXPECT_FALSE(decoded.truncated);
    EXPECT_EQ(decoded.header.map_stem, sampleHeader().map_stem);
}

TEST(ReplayCodecTest, StemsOfZeroAnd255BytesRoundTrip) {
    for (std::size_t length : {std::size_t{0}, std::size_t{255}}) {
        Header header = sampleHeader();
        header.map_stem = std::string(length, 'x');
        std::vector<Record> const records = {rec(RecordKind::k_message, 5, bytesOf("m"))};
        DecodedReplay const decoded = decodeReplay(fileOf(header, records));
        EXPECT_EQ(decoded.header.map_stem, header.map_stem) << length;
        expectSameRecords(records, decoded.records);
    }
}

TEST(ReplayCodecTest, ARecordIsItsFixedPartPlusItsPayload) {
    EXPECT_EQ(encodeRecord(rec(RecordKind::k_message, 0, {})).size(), k_record_header_bytes);
    EXPECT_EQ(encodeRecord(rec(RecordKind::k_message, 0, bytesOf("abc"))).size(),
              k_record_header_bytes + 3);
}

TEST(ReplayCodecTest, CuttingInsideTheLastRecordDropsJustThatRecord) {
    std::vector<Record> const records = sampleRecords();
    std::vector<std::byte> const file = fileOf(sampleHeader(), records);
    std::size_t const last_start = file.size() - encodeRecord(records.back()).size();
    std::vector<Record> const kept(records.begin(), records.end() - 1);
    for (std::size_t cut = last_start + 1; cut < file.size(); ++cut) {
        std::vector<std::byte> const prefix(file.begin(),
                                            file.begin() + static_cast<std::ptrdiff_t>(cut));
        DecodedReplay const decoded = decodeReplay(prefix);
        EXPECT_TRUE(decoded.truncated) << cut;
        expectSameRecords(kept, decoded.records);
    }
}

TEST(ReplayCodecTest, CuttingInsideTheFixedHeaderThrows) {
    std::vector<std::byte> const file = encodeHeader(sampleHeader());
    for (std::size_t cut = 0; cut < k_fixed_header_bytes; ++cut) {
        std::vector<std::byte> const prefix(file.begin(),
                                            file.begin() + static_cast<std::ptrdiff_t>(cut));
        EXPECT_THROW((void)decodeReplay(prefix), std::runtime_error) << cut;
    }
}

TEST(ReplayCodecTest, AStemCutShortThrows) {
    std::vector<std::byte> file = encodeHeader(sampleHeader());
    file.pop_back();
    EXPECT_THROW((void)decodeReplay(file), std::runtime_error);
}

TEST(ReplayCodecTest, AWrongMagicThrows) {
    std::vector<std::byte> file = fileOf(sampleHeader(), sampleRecords());
    file[0] ^= std::byte{0xFF};
    EXPECT_THROW((void)decodeReplay(file), std::runtime_error);
}

void setVersionBytes(std::vector<std::byte>& file, GameVersion version) {
    file[k_version_year_offset] = std::byte{version.year};
    file[k_version_week_offset] = std::byte{version.week};
    file[k_version_letter_offset] = std::byte{static_cast<std::uint8_t>(version.letter)};
}

std::string whatOfDecode(std::vector<std::byte> const& file) {
    try {
        (void)decodeReplay(file);
    } catch (std::runtime_error const& error) {
        return error.what();
    }
    return {};
}

TEST(ReplayCodecTest, TheHeaderCarriesTheGameVersion) {
    std::vector<std::byte> const file = encodeHeader(sampleHeader());
    EXPECT_EQ(file[k_version_year_offset], std::byte{k_game_version.year});
    EXPECT_EQ(file[k_version_week_offset], std::byte{k_game_version.week});
    EXPECT_EQ(file[k_version_letter_offset],
              std::byte{static_cast<std::uint8_t>(k_game_version.letter)});
}

TEST(ReplayCodecTest, AnotherValidGameVersionThrowsNamingBoth) {
    for (GameVersion const version : {GameVersion{0, 1, 'A'}, GameVersion{99, 53, 'Z'}}) {
        std::vector<std::byte> file = encodeHeader(sampleHeader());
        setVersionBytes(file, version);
        EXPECT_EQ(whatOfDecode(file), "replay: recorded with " + formatGameVersion(version) +
                                          ", this build is " + formatGameVersion(k_game_version));
    }
}

TEST(ReplayCodecTest, AnInvalidGameVersionThrowsWithoutAVersionText) {
    std::string const expected =
        "replay: recorded by a build without a game version, this build is " +
        formatGameVersion(k_game_version);
    for (GameVersion const version :
         {GameVersion{26, 0, 'A'}, GameVersion{26, 50, 'a'}, GameVersion{9, 85, '\x01'}}) {
        std::vector<std::byte> file = encodeHeader(sampleHeader());
        setVersionBytes(file, version);
        EXPECT_EQ(whatOfDecode(file), expected);
    }
}

TEST(ScanReplayTest, GivesTheSameVersionTextsAsDecode) {
    for (GameVersion const version : {GameVersion{0, 1, 'A'}, GameVersion{99, 53, 'Z'},
                                      GameVersion{26, 0, 'A'}, GameVersion{9, 85, '\x01'}}) {
        std::vector<std::byte> file = fileOf(sampleHeader(), sampleRecords());
        setVersionBytes(file, version);
        std::string scan_what = "no throw";
        try {
            (void)scanReplay(file);
        } catch (std::runtime_error const& error) {
            scan_what = error.what();
        }
        EXPECT_EQ(scan_what, whatOfDecode(file)) << formatGameVersion(version);
    }
}

TEST(ReplayCodecTest, AnotherSnapshotVersionThrows) {
    std::vector<std::byte> file = encodeHeader(sampleHeader());
    EXPECT_EQ(file[k_snapshot_offset], std::byte{k_snapshot_format_version});
    file[k_snapshot_offset] = std::byte{static_cast<std::uint8_t>(k_snapshot_format_version + 1)};
    EXPECT_THROW((void)decodeReplay(file), std::runtime_error);
}

TEST(ReplayCodecTest, ARoleByteAtTheCountThrows) {
    std::vector<std::byte> file = encodeHeader(sampleHeader());
    file[k_role_offset] = std::byte{k_role_count};
    EXPECT_THROW((void)decodeReplay(file), std::runtime_error);
}

TEST(ReplayCodecTest, AFidelityByteAtTheCountThrows) {
    std::vector<std::byte> file = encodeHeader(sampleHeader());
    file[k_fidelity_offset] = std::byte{k_fidelity_count};
    EXPECT_THROW((void)decodeReplay(file), std::runtime_error);
}

TEST(ReplayCodecTest, ARecordKindByteAtTheCountThrows) {
    std::vector<std::byte> file = fileOf(sampleHeader(), {rec(RecordKind::k_message, 0, {})});
    file[encodeHeader(sampleHeader()).size()] = std::byte{k_record_kind_count};
    EXPECT_THROW((void)decodeReplay(file), std::runtime_error);
}

TEST(ReplayCodecTest, TheUnassignedRecordKindByteThrows) {
    std::vector<std::byte> file = fileOf(sampleHeader(), {rec(RecordKind::k_message, 0, {})});
    file[encodeHeader(sampleHeader()).size()] = std::byte{k_unassigned_record_kind};
    EXPECT_THROW((void)decodeReplay(file), std::runtime_error);
    EXPECT_THROW((void)scanReplay(file), std::runtime_error);
}

TEST(ReplayCodecTest, ARecordTimeBelowItsPredecessorThrows) {
    std::vector<Record> const records = {rec(RecordKind::k_message, 20, {}),
                                         rec(RecordKind::k_message, 19, {})};
    EXPECT_THROW((void)decodeReplay(fileOf(sampleHeader(), records)), std::runtime_error);
}

TEST(ReplayCodecTest, EqualConsecutiveTimesAreAccepted) {
    std::vector<Record> const records = {rec(RecordKind::k_message, 20, bytesOf("a")),
                                         rec(RecordKind::k_message, 20, bytesOf("b"))};
    expectSameRecords(records, decodeReplay(fileOf(sampleHeader(), records)).records);
}

TEST(ReplayCodecTest, TheTimeIsLittleEndianAfterTheKind) {
    std::vector<std::byte> const one = encodeRecord(rec(RecordKind::k_viewer, 0x0102, {}));
    EXPECT_EQ(one[0], std::byte{static_cast<std::uint8_t>(RecordKind::k_viewer)});
    EXPECT_EQ(one[k_record_time_offset], std::byte{0x02});
    EXPECT_EQ(one[k_record_time_offset + 1], std::byte{0x01});
}

// --- ChainDecoder -----------------------------------------------------------------------------

std::vector<std::byte> fullBytes(char seed, std::size_t size = 64) {
    std::vector<std::byte> out(size);
    for (std::size_t i = 0; i < size; ++i) {
        out[i] = static_cast<std::byte>(static_cast<std::uint8_t>(seed + (i * 7)));
    }
    return out;
}

TEST(ChainDecoderTest, AKeyYieldsItsPayload) {
    ChainDecoder decoder;
    std::vector<std::byte> const full = fullBytes('a');
    EXPECT_EQ(decoder.feed(rec(RecordKind::k_world_key, 0, full)), full);
    EXPECT_EQ(decoder.feed(rec(RecordKind::k_input_key, 0, full)), full);
}

TEST(ChainDecoderTest, DeltasAfterAKeyRebuildEachFullBuffer) {
    std::vector<std::vector<std::byte>> const fulls = {fullBytes('a'), fullBytes('b'),
                                                       fullBytes('b', 70), fullBytes('c', 10)};
    ChainDecoder decoder;
    EXPECT_EQ(decoder.feed(rec(RecordKind::k_world_key, 0, fulls[0])), fulls[0]);
    for (std::size_t i = 1; i < fulls.size(); ++i) {
        std::optional<std::vector<std::byte>> const rebuilt =
            decoder.feed(rec(RecordKind::k_world_delta, static_cast<std::int64_t>(i),
                             encodeByteDelta(fulls[i - 1], fulls[i])));
        EXPECT_EQ(rebuilt, fulls[i]) << i;
    }
    EXPECT_EQ(decoder.orphanDeltas(), 0u);
}

TEST(ChainDecoderTest, InterleavedWorldAndInputChainsAreIndependent) {
    std::vector<std::byte> const w0 = fullBytes('w');
    std::vector<std::byte> const w1 = fullBytes('x');
    std::vector<std::byte> const w2 = fullBytes('y');
    std::vector<std::byte> const i0 = fullBytes('1', 20);
    std::vector<std::byte> const i1 = fullBytes('2', 30);
    ChainDecoder decoder;
    EXPECT_EQ(decoder.feed(rec(RecordKind::k_world_key, 0, w0)), w0);
    EXPECT_EQ(decoder.feed(rec(RecordKind::k_input_key, 0, i0)), i0);
    EXPECT_EQ(decoder.feed(rec(RecordKind::k_world_delta, 1, encodeByteDelta(w0, w1))), w1);
    EXPECT_EQ(decoder.feed(rec(RecordKind::k_input_delta, 1, encodeByteDelta(i0, i1))), i1);
    EXPECT_EQ(decoder.feed(rec(RecordKind::k_world_delta, 2, encodeByteDelta(w1, w2))), w2);
}

TEST(ChainDecoderTest, AnOrphanDeltaIsCountedAndALaterKeyRestartsTheChain) {
    std::vector<std::byte> const a = fullBytes('a');
    std::vector<std::byte> const b = fullBytes('b');
    ChainDecoder decoder;
    EXPECT_FALSE(decoder.feed(rec(RecordKind::k_world_delta, 0, encodeByteDelta(a, b))));
    EXPECT_EQ(decoder.orphanDeltas(), 1u);
    EXPECT_EQ(decoder.feed(rec(RecordKind::k_world_key, 1, a)), a);
    // A world key does not start the input chain.
    EXPECT_FALSE(decoder.feed(rec(RecordKind::k_input_delta, 1, encodeByteDelta(a, b))));
    EXPECT_EQ(decoder.orphanDeltas(), 2u);
    EXPECT_EQ(decoder.feed(rec(RecordKind::k_world_delta, 2, encodeByteDelta(a, b))), b);
    EXPECT_EQ(decoder.orphanDeltas(), 2u);
}

TEST(ChainDecoderTest, NonChainKindsYieldNothingAndChangeNothing) {
    ChainDecoder decoder;
    std::vector<std::byte> const a = fullBytes('a');
    EXPECT_EQ(decoder.feed(rec(RecordKind::k_world_key, 0, a)), a);
    for (RecordKind kind : {RecordKind::k_message, RecordKind::k_viewer}) {
        EXPECT_FALSE(decoder.feed(rec(kind, 0, fullBytes('z'))).has_value());
    }
    EXPECT_EQ(decoder.orphanDeltas(), 0u);
    std::vector<std::byte> const b = fullBytes('b');
    EXPECT_EQ(decoder.feed(rec(RecordKind::k_world_delta, 1, encodeByteDelta(a, b))), b);
}

TEST(ChainDecoderTest, ADeltaAgainstTheWrongBaseDoesNotCrash) {
    std::vector<std::byte> const a = fullBytes('a');
    std::vector<std::byte> const b = fullBytes('b', 40);
    std::vector<std::byte> const c = fullBytes('c', 90);
    ChainDecoder decoder;
    (void)decoder.feed(rec(RecordKind::k_world_key, 0, b));
    try {
        // Meaningless bytes are allowed; only memory safety is promised.
        (void)decoder.feed(rec(RecordKind::k_world_delta, 1, encodeByteDelta(a, c)));
    } catch (std::runtime_error const&) {
    }
}

TEST(ChainDecoderTest, AMalformedDeltaThrowsAndKeepsTheBase) {
    std::vector<std::byte> const a = fullBytes('a');
    std::vector<std::byte> const b = fullBytes('b');
    ChainDecoder decoder;
    (void)decoder.feed(rec(RecordKind::k_world_key, 0, a));
    std::vector<std::byte> broken = encodeByteDelta(a, b);
    broken.resize(broken.size() / 2);
    EXPECT_THROW((void)decoder.feed(rec(RecordKind::k_world_delta, 1, broken)), std::runtime_error);
    EXPECT_EQ(decoder.feed(rec(RecordKind::k_world_delta, 2, encodeByteDelta(a, b))), b);
}

// --- scanReplay -------------------------------------------------------------------------------

std::size_t worldRecordCount(DecodedReplay const& decoded) {
    std::size_t n = 0;
    for (Record const& r : decoded.records) {
        if (r.kind == RecordKind::k_world_key || r.kind == RecordKind::k_world_delta) ++n;
    }
    return n;
}

void expectScanAgreesWithDecode(std::vector<std::byte> const& file) {
    DecodedReplay const decoded = decodeReplay(file);
    ReplayScan const scan = scanReplay(file);
    EXPECT_EQ(scan.header.role, decoded.header.role);
    EXPECT_EQ(scan.header.fidelity, decoded.header.fidelity);
    EXPECT_EQ(scan.header.map_stem, decoded.header.map_stem);
    EXPECT_EQ(scan.header.started_unix_s, decoded.header.started_unix_s);
    EXPECT_EQ(scan.truncated, decoded.truncated);
    EXPECT_EQ(scan.world_records, worldRecordCount(decoded));
    if (decoded.records.empty()) {
        EXPECT_QUANTITY_EQ(scan.first_time, NanosecondI64{0 * ns});
        EXPECT_QUANTITY_EQ(scan.last_time, NanosecondI64{0 * ns});
    } else {
        EXPECT_QUANTITY_EQ(scan.first_time, decoded.records.front().time);
        EXPECT_QUANTITY_EQ(scan.last_time, decoded.records.back().time);
    }
}

TEST(ScanReplayTest, AgreesWithDecodeOnANormalFile) {
    expectScanAgreesWithDecode(fileOf(sampleHeader(), sampleRecords()));
}

TEST(ScanReplayTest, AgreesWithDecodeOnAFileWithNoRecords) {
    expectScanAgreesWithDecode(encodeHeader(sampleHeader()));
}

TEST(ScanReplayTest, AgreesWithDecodeOnATruncatedFile) {
    std::vector<Record> records = sampleRecords();
    records.push_back(rec(RecordKind::k_world_delta, 40'000'000, bytesOf("tail")));
    std::vector<std::byte> const file = fileOf(sampleHeader(), records);
    std::size_t const last_start = file.size() - encodeRecord(records.back()).size();
    for (std::size_t cut = last_start + 1; cut < file.size(); ++cut) {
        std::vector<std::byte> const prefix(file.begin(),
                                            file.begin() + static_cast<std::ptrdiff_t>(cut));
        EXPECT_TRUE(scanReplay(prefix).truncated) << cut;
        expectScanAgreesWithDecode(prefix);
    }
}

TEST(ScanReplayTest, CountsOnlyWorldKeysAndDeltas) {
    std::vector<Record> const records = {rec(RecordKind::k_input_key, 0, bytesOf("i")),
                                         rec(RecordKind::k_world_key, 5, bytesOf("w")),
                                         rec(RecordKind::k_message, 6, {}),
                                         rec(RecordKind::k_world_delta, 7, bytesOf("d")),
                                         rec(RecordKind::k_input_delta, 9, bytesOf("x"))};
    ReplayScan const scan = scanReplay(fileOf(sampleHeader(), records));
    EXPECT_EQ(scan.world_records, 2u);
    EXPECT_QUANTITY_EQ(scan.first_time, NanosecondI64{0 * ns});
    EXPECT_QUANTITY_EQ(scan.last_time, NanosecondI64{9 * ns});
}

TEST(ScanReplayTest, TheWorldSpanRunsFromTheFirstKeyToTheLastRebuildableWorld) {
    std::vector<Record> const records = {rec(RecordKind::k_message, 0, {}),
                                         rec(RecordKind::k_world_delta, 2, bytesOf("orphan")),
                                         rec(RecordKind::k_world_key, 5, bytesOf("w")),
                                         rec(RecordKind::k_world_delta, 7, bytesOf("d")),
                                         rec(RecordKind::k_world_key, 8, bytesOf("w2")),
                                         rec(RecordKind::k_message, 12, {})};
    ReplayScan const scan = scanReplay(fileOf(sampleHeader(), records));
    EXPECT_QUANTITY_EQ(scan.world_start, NanosecondI64{5 * ns});
    EXPECT_QUANTITY_EQ(scan.world_end, NanosecondI64{8 * ns});
}

TEST(ScanReplayTest, AFileWithoutAWorldKeyHasAnEmptyWorldSpan) {
    std::vector<Record> const records = {rec(RecordKind::k_world_delta, 3, bytesOf("orphan")),
                                         rec(RecordKind::k_message, 9, {})};
    ReplayScan const scan = scanReplay(fileOf(sampleHeader(), records));
    EXPECT_QUANTITY_EQ(scan.world_start, NanosecondI64{0 * ns});
    EXPECT_QUANTITY_EQ(scan.world_end, NanosecondI64{0 * ns});
}

TEST(ScanReplayTest, ThrowsOnTheSameCorruptionsAsDecode) {
    std::vector<std::byte> const good = fileOf(sampleHeader(), sampleRecords());
    std::vector<std::vector<std::byte>> bad;
    auto corrupt = [&](std::size_t offset, std::byte value) {
        std::vector<std::byte> file = good;
        file[offset] = value;
        bad.push_back(file);
    };
    corrupt(0, good[0] ^ std::byte{0xFF});
    corrupt(k_version_week_offset, std::byte{0});
    corrupt(k_version_letter_offset, std::byte{'a'});
    corrupt(k_version_year_offset, std::byte{99});
    corrupt(k_snapshot_offset, std::byte{static_cast<std::uint8_t>(k_snapshot_format_version + 1)});
    corrupt(k_role_offset, std::byte{k_role_count});
    corrupt(k_fidelity_offset, std::byte{k_fidelity_count});
    corrupt(encodeHeader(sampleHeader()).size(), std::byte{k_record_kind_count});
    bad.push_back(fileOf(sampleHeader(),
                         {rec(RecordKind::k_message, 20, {}), rec(RecordKind::k_message, 19, {})}));
    std::vector<std::byte> const header = encodeHeader(sampleHeader());
    bad.emplace_back(header.begin(), header.begin() + 3);
    for (std::size_t i = 0; i < bad.size(); ++i) {
        EXPECT_THROW((void)decodeReplay(bad[i]), std::runtime_error) << i;
        EXPECT_THROW((void)scanReplay(bad[i]), std::runtime_error) << i;
    }
}

}  // namespace
}  // namespace unbound::replay
