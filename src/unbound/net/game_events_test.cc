#include "src/unbound/net/game_events.hpp"

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <stdexcept>
#include <vector>

#include "src/unbound/core/units.hpp"
#include "src/unbound/net/messages.hpp"
#include "src/unbound/physics/projectile.hpp"
#include "unbound/common/weapon/weapon_type.hpp"

// PLAN-client-actions Phase 3: the k_game_events codec -- round trips of every kind with every
// payload, and each rejection decodeGameEvents documents, poking its documented byte layout.
namespace unbound {
namespace {

using weapon::WeaponType;

constexpr std::size_t k_header = 1 + 4 + 1;
constexpr std::size_t k_event_bytes = 106;
constexpr std::size_t k_kind_at = 0;
constexpr std::size_t k_weapon_at = 1 + 8 + 8 + 8;
constexpr std::size_t k_attach_offset_at = k_weapon_at + 1 + 24 + 24 + 8;

NetGameEvent eventOf(NetEventKind kind, std::size_t i) {
    auto const n = static_cast<std::int64_t>(i);
    NetGameEvent e;
    e.kind = kind;
    e.tick = tickFromNanos(n * 10'000'000 + 7);
    e.owner = (std::uint64_t{1} << 40) + i;
    e.projectile_id = (e.owner << 20) | i;
    e.weapon = static_cast<WeaponType>(i % toUnderlying(WeaponType::k_count));
    e.position = Vec3Point<ExactLength>{(1000 + n) * mm, -(2000 + n) * mm, 3 * mm};
    e.velocity = Vec3<ExactSpeed>{-(5 + n) * (mm / s), 0 * (mm / s), 90'000 * (mm / s)};
    e.attached_agent = 77 + i;
    e.attach_offset = Vec3<ExactLength>{-k_max_wire_attach_offset_mm * mm, 12 * mm,
                                        k_max_wire_attach_offset_mm * mm};
    return e;
}

void expectSameEvent(NetGameEvent const& a, NetGameEvent const& b) {
    EXPECT_EQ(a.kind, b.kind);
    EXPECT_EQ(a.tick, b.tick);
    EXPECT_EQ(a.owner, b.owner);
    EXPECT_EQ(a.projectile_id, b.projectile_id);
    EXPECT_EQ(a.weapon, b.weapon);
    EXPECT_EQ(a.position.x, b.position.x);
    EXPECT_EQ(a.position.y, b.position.y);
    EXPECT_EQ(a.position.z, b.position.z);
    EXPECT_EQ(a.velocity.x, b.velocity.x);
    EXPECT_EQ(a.velocity.y, b.velocity.y);
    EXPECT_EQ(a.velocity.z, b.velocity.z);
    EXPECT_EQ(a.attached_agent, b.attached_agent);
    EXPECT_EQ(a.attach_offset.x, b.attach_offset.x);
    EXPECT_EQ(a.attach_offset.y, b.attach_offset.y);
    EXPECT_EQ(a.attach_offset.z, b.attach_offset.z);
}

constexpr NetEventKind k_kinds[] = {NetEventKind::k_fire, NetEventKind::k_explosion,
                                    NetEventKind::k_despawn, NetEventKind::k_attach};

TEST(GameEventsCodecTest, TheMapGenerationRoundTrips) {
    for (std::uint32_t const generation : {0U, 1U, 0xFFFF'FFFFU}) {
        std::vector<std::byte> const dg =
            encodeGameEvents({eventOf(NetEventKind::k_fire, 1)}, generation);
        EXPECT_EQ(decodeGameEventsMapGeneration(dg), generation);
        EXPECT_EQ(decodeGameEvents(dg).size(), 1U);
    }
    std::vector<std::byte> cut = encodeGameEvents({}, 7);
    cut.resize(3);
    EXPECT_THROW((void)decodeGameEventsMapGeneration(cut), std::runtime_error);
}

TEST(GameEventsCodecTest, EmptyBatchRoundTrips) {
    std::vector<std::byte> const dg = encodeGameEvents({});
    EXPECT_EQ(messageType(dg), MessageType::k_game_events);
    EXPECT_TRUE(decodeGameEvents(dg).empty());
}

TEST(GameEventsCodecTest, OneAndAFullBatchOfEachKindRoundTripEveryField) {
    for (NetEventKind const kind : k_kinds) {
        for (std::size_t const n : {std::size_t{1}, k_max_game_events_per_message}) {
            std::vector<NetGameEvent> in;
            for (std::size_t i = 0; i < n; ++i) in.push_back(eventOf(kind, i));
            std::vector<std::byte> const dg = encodeGameEvents(in);
            EXPECT_EQ(dg.size(), k_header + n * k_event_bytes);
            std::vector<NetGameEvent> const out = decodeGameEvents(dg);
            ASSERT_EQ(out.size(), n);
            for (std::size_t i = 0; i < n; ++i) expectSameEvent(out[i], in[i]);
        }
    }
}

TEST(GameEventsCodecTest, AMixedBatchKeepsItsOrderAndTrailingBytesAreIgnored) {
    std::vector<NetGameEvent> in;
    for (std::size_t i = 0; i < 8; ++i) in.push_back(eventOf(k_kinds[i % 4], i));
    std::vector<std::byte> dg = encodeGameEvents(in);
    dg.push_back(std::byte{0x5A});
    std::vector<NetGameEvent> const out = decodeGameEvents(dg);
    ASSERT_EQ(out.size(), in.size());
    for (std::size_t i = 0; i < in.size(); ++i) expectSameEvent(out[i], in[i]);
}

TEST(GameEventsCodecTest, DecodeRejectsAWrongTagAndEveryTruncation) {
    std::vector<std::byte> const dg = encodeGameEvents({eventOf(NetEventKind::k_attach, 3)});
    std::vector<std::byte> wrong = dg;
    wrong[0] = static_cast<std::byte>(MessageType::k_agent_loadouts);
    EXPECT_THROW((void)decodeGameEvents(wrong), std::runtime_error);
    for (std::size_t n = 0; n < dg.size(); ++n) {
        std::vector<std::byte> const cut(dg.begin(), dg.begin() + static_cast<std::ptrdiff_t>(n));
        EXPECT_THROW((void)decodeGameEvents(cut), std::runtime_error) << n << " bytes";
    }
}

TEST(GameEventsCodecTest, DecodeRejectsAKindPastAttach) {
    std::vector<std::byte> dg = encodeGameEvents({eventOf(NetEventKind::k_fire, 3)});
    dg[k_header + k_kind_at] = static_cast<std::byte>(toUnderlying(NetEventKind::k_attach) + 1);
    EXPECT_THROW((void)decodeGameEvents(dg), std::runtime_error);
}

TEST(GameEventsCodecTest, DecodeRejectsAWeaponAtOrPastTheWeaponCount) {
    std::vector<std::byte> dg = encodeGameEvents({eventOf(NetEventKind::k_fire, 3)});
    dg[k_header + k_weapon_at] = static_cast<std::byte>(toUnderlying(WeaponType::k_count));
    EXPECT_THROW((void)decodeGameEvents(dg), std::runtime_error);
}

TEST(GameEventsCodecTest, DecodeRejectsAnAttachOffsetBeyondTheWireBound) {
    for (std::size_t axis = 0; axis < 3; ++axis) {
        for (std::int64_t const sign : {std::int64_t{1}, std::int64_t{-1}}) {
            NetGameEvent e = eventOf(NetEventKind::k_attach, 3);
            e.attach_offset = Vec3<ExactLength>{0 * mm, 0 * mm, 0 * mm};
            std::vector<std::byte> dg = encodeGameEvents({e});
            std::uint64_t const bits =
                static_cast<std::uint64_t>(sign * (k_max_wire_attach_offset_mm + 1));
            for (std::size_t b = 0; b < 8; ++b) {
                dg[k_header + k_attach_offset_at + axis * 8 + b] =
                    static_cast<std::byte>((bits >> (8 * b)) & 0xFF);
            }
            EXPECT_THROW((void)decodeGameEvents(dg), std::runtime_error)
                << "axis " << axis << " sign " << sign;
        }
    }
}

}  // namespace
}  // namespace unbound
