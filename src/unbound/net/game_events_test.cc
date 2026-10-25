#include "src/unbound/net/game_events.hpp"

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <iterator>
#include <optional>
#include <stdexcept>
#include <utility>
#include <vector>

#include "src/unbound/net/fragment.hpp"
#include "src/unbound/net/messages.hpp"
#include "src/unbound/sync/serialization.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/state/events.hpp"
#include "unbound/state/projectile.hpp"

// The k_game_events codec -- round trips of every kind with every
// payload, and each rejection decodeGameEvents documents, poking its documented byte layout.
namespace unbound {
namespace {

using weapon::WeaponType;

constexpr std::size_t k_header = 1 + 4 + 1;
constexpr std::size_t k_event_bytes = 106;
constexpr std::size_t k_kind_at = 0;
constexpr std::size_t k_weapon_at = 1 + 8 + 8 + 8;
constexpr std::size_t k_position_at = k_weapon_at + 1;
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
    e.attach_offset =
        Vec3<ExactLength>{-k_max_wire_coordinate_mm * mm, 12 * mm, k_max_wire_coordinate_mm * mm};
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

constexpr NetEventKind k_kinds[] = {NetEventKind::k_fire,    NetEventKind::k_explosion,
                                    NetEventKind::k_despawn, NetEventKind::k_attach,
                                    NetEventKind::k_bounce,  NetEventKind::k_melee_swing};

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
    for (std::size_t i = 0; i < 8; ++i) in.push_back(eventOf(k_kinds[i % std::size(k_kinds)], i));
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

TEST(GameEventsCodecTest, DecodeRejectsAKindPastMeleeSwing) {
    std::vector<std::byte> dg = encodeGameEvents({eventOf(NetEventKind::k_fire, 3)});
    dg[k_header + k_kind_at] =
        static_cast<std::byte>(toUnderlying(NetEventKind::k_melee_swing) + 1);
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
                static_cast<std::uint64_t>(sign * (k_max_wire_coordinate_mm + 1));
            for (std::size_t b = 0; b < 8; ++b) {
                dg[k_header + k_attach_offset_at + axis * 8 + b] =
                    static_cast<std::byte>((bits >> (8 * b)) & 0xFF);
            }
            EXPECT_THROW((void)decodeGameEvents(dg), std::runtime_error)
                << "axis " << axis << " sign " << sign;
        }
    }
}

TEST(GameEventsCodecTest, DecodeRejectsAPositionBeyondTheWireBound) {
    for (std::size_t axis = 0; axis < 3; ++axis) {
        for (std::int64_t const sign : {std::int64_t{1}, std::int64_t{-1}}) {
            std::vector<std::byte> dg = encodeGameEvents({eventOf(NetEventKind::k_attach, 3)});
            std::uint64_t const bits =
                static_cast<std::uint64_t>(sign * (k_max_wire_coordinate_mm + 1));
            for (std::size_t b = 0; b < 8; ++b) {
                dg[k_header + k_position_at + axis * 8 + b] =
                    static_cast<std::byte>((bits >> (8 * b)) & 0xFF);
            }
            EXPECT_THROW((void)decodeGameEvents(dg), std::runtime_error)
                << "axis " << axis << " sign " << sign;
        }
    }
}

// position and attach_offset against k_max_wire_coordinate_mm, velocity against
// k_max_wire_speed_mm_s: +-bound decodes, +-(bound + 1) throws. Forged by encoding the value.
TEST(GameEventsCodecTest, DecodeBoundsPositionVelocityAndAttachOffsetComponents) {
    enum class Field { k_position, k_velocity, k_attach_offset };
    for (Field const field : {Field::k_position, Field::k_velocity, Field::k_attach_offset}) {
        std::int64_t const bound =
            field == Field::k_velocity ? k_max_wire_speed_mm_s : k_max_wire_coordinate_mm;
        for (int axis = 0; axis < 3; ++axis) {
            for (std::int64_t const sign : {std::int64_t{1}, std::int64_t{-1}}) {
                auto const encode_with = [&](std::int64_t v) {
                    NetGameEvent e = eventOf(NetEventKind::k_attach, 3);
                    e.attach_offset = Vec3<ExactLength>{0 * mm, 0 * mm, 0 * mm};
                    if (field == Field::k_velocity) {
                        (axis == 0   ? e.velocity.x
                         : axis == 1 ? e.velocity.y
                                     : e.velocity.z) = v * (mm / s);
                    } else if (field == Field::k_position) {
                        (axis == 0   ? e.position.x
                         : axis == 1 ? e.position.y
                                     : e.position.z) = v * mm;
                    } else {
                        (axis == 0   ? e.attach_offset.x
                         : axis == 1 ? e.attach_offset.y
                                     : e.attach_offset.z) = v * mm;
                    }
                    return encodeGameEvents({e});
                };
                EXPECT_NO_THROW((void)decodeGameEvents(encode_with(sign * bound)))
                    << static_cast<int>(field) << " axis " << axis << " sign " << sign;
                EXPECT_THROW((void)decodeGameEvents(encode_with(sign * (bound + 1))),
                             std::runtime_error)
                    << static_cast<int>(field) << " axis " << axis << " sign " << sign;
            }
        }
    }
}

// A live batch of k_game_events_per_datagram events, in a reliable envelope, is one unfragmented
// datagram; one more event is not.
TEST(GameEventsCodecTest, PerDatagramBatchFitsOneWholeDatagramAndOneMoreDoesNot) {
    std::vector<NetGameEvent> events;
    for (std::size_t i = 0; i < k_game_events_per_datagram; ++i) {
        events.push_back(eventOf(NetEventKind::k_fire, i));
    }
    EXPECT_LE(encodeReliable(1, encodeGameEvents(events)).size(), k_max_whole_payload_bytes);
    events.push_back(eventOf(NetEventKind::k_fire, k_game_events_per_datagram));
    EXPECT_GT(encodeReliable(1, encodeGameEvents(events)).size(), k_max_whole_payload_bytes);
}

// ---- k_bounce (record-only) -------------------------------------------------------

BounceEvent bounceOf(std::size_t i) {
    auto const n = static_cast<std::int64_t>(i);
    return BounceEvent{
        .tick = tickFromNanos(n * 10'000'000 + 3),
        .owner = 40 + i,
        .projectile_id = 900 + i,
        .weapon = WeaponType::k_grenade_bouncy_explosive,
        .position = Vec3Point<ExactLength>{(10 + n) * mm, -(20 + n) * mm, 30 * mm},
        .velocity = Vec3<ExactSpeed>{(4'000 + n) * (mm / s), -7 * (mm / s), 6'000 * (mm / s)}};
}

TEST(BounceNetEventsTest, CopiesEveryFieldInOrder) {
    std::vector<BounceEvent> const bounces{bounceOf(0), bounceOf(1), bounceOf(2)};
    std::vector<NetGameEvent> const out = bounceNetEvents(bounces);
    ASSERT_EQ(out.size(), bounces.size());
    for (std::size_t i = 0; i < bounces.size(); ++i) {
        EXPECT_EQ(out[i].kind, NetEventKind::k_bounce);
        EXPECT_EQ(out[i].tick, bounces[i].tick);
        EXPECT_EQ(out[i].owner, bounces[i].owner);
        EXPECT_EQ(out[i].projectile_id, bounces[i].projectile_id);
        EXPECT_EQ(out[i].weapon, bounces[i].weapon);
        EXPECT_EQ(out[i].position.x, bounces[i].position.x);
        EXPECT_EQ(out[i].position.y, bounces[i].position.y);
        EXPECT_EQ(out[i].position.z, bounces[i].position.z);
        EXPECT_EQ(out[i].velocity.x, bounces[i].velocity.x);
        EXPECT_EQ(out[i].velocity.y, bounces[i].velocity.y);
        EXPECT_EQ(out[i].velocity.z, bounces[i].velocity.z);
        EXPECT_EQ(out[i].attached_agent, 0U);
        EXPECT_EQ(out[i].attach_offset.x, 0 * mm);
        EXPECT_EQ(out[i].attach_offset.y, 0 * mm);
        EXPECT_EQ(out[i].attach_offset.z, 0 * mm);
    }
    EXPECT_TRUE(bounceNetEvents({}).empty());
}

TEST(BounceNetEventsTest, ABounceDatagramRoundTrips) {
    std::vector<NetGameEvent> const in = bounceNetEvents({bounceOf(0), bounceOf(5)});
    std::vector<NetGameEvent> const out = decodeGameEvents(encodeGameEvents(in));
    ASSERT_EQ(out.size(), in.size());
    for (std::size_t i = 0; i < in.size(); ++i) expectSameEvent(out[i], in[i]);
}

TEST(ToNetEventsTest, SwingsComeLastOnePerEventWithTheirDocumentedFields) {
    WorldStepEvents events;
    events.melee_swings.push_back(
        MeleeSwingEvent{.tick = tickFromNanos(30'000'000),
                        .owner = 4,
                        .position = Vec3Point<ExactLength>{10 * mm, -20 * mm, 30 * mm},
                        .yaw = 1234,
                        .pitch = -321});
    events.melee_swings.push_back(MeleeSwingEvent{.tick = tickFromNanos(30'000'000), .owner = 5});
    events.despawns.push_back(DespawnEvent{.owner = 1, .projectile_id = 8});
    events.explosions.push_back(ExplosionEvent{.owner = 1, .projectile_id = 8});
    events.attaches.push_back(AttachEvent{.owner = 1, .projectile_id = 9, .agent_id = 3});
    events.fires.push_back(
        FireEvent{.owner = 1, .projectile_id = 8, .weapon = WeaponType::k_pistol});
    std::vector<NetGameEvent> const out = toNetEvents(events);
    ASSERT_EQ(out.size(), 6U);
    EXPECT_EQ(out[0].kind, NetEventKind::k_fire);
    EXPECT_EQ(out[1].kind, NetEventKind::k_attach);
    EXPECT_EQ(out[2].kind, NetEventKind::k_explosion);
    EXPECT_EQ(out[3].kind, NetEventKind::k_despawn);
    for (std::size_t i = 0; i < 2; ++i) {
        NetGameEvent const& e = out[4 + i];
        MeleeSwingEvent const& swing = events.melee_swings[i];
        EXPECT_EQ(e.kind, NetEventKind::k_melee_swing);
        EXPECT_EQ(e.tick, swing.tick);
        EXPECT_EQ(e.owner, swing.owner);
        EXPECT_EQ(e.position.x, swing.position.x);
        EXPECT_EQ(e.position.y, swing.position.y);
        EXPECT_EQ(e.position.z, swing.position.z);
        EXPECT_EQ(e.weapon, WeaponType::k_none);
        EXPECT_EQ(e.projectile_id, 0U);
        EXPECT_EQ(e.velocity.x, 0 * (mm / s));
        EXPECT_EQ(e.velocity.y, 0 * (mm / s));
        EXPECT_EQ(e.velocity.z, 0 * (mm / s));
        EXPECT_EQ(e.attached_agent, 0U);
        EXPECT_EQ(e.attach_offset.x, 0 * mm);
        EXPECT_EQ(e.attach_offset.y, 0 * mm);
        EXPECT_EQ(e.attach_offset.z, 0 * mm);
    }
}

TEST(ToNetEventsTest, SwingsRoundTripTheCodec) {
    WorldStepEvents events;
    events.melee_swings.push_back(
        MeleeSwingEvent{.tick = tickFromNanos(20'000'000),
                        .owner = 4,
                        .position = Vec3Point<ExactLength>{10 * mm, -20 * mm, 30 * mm}});
    std::vector<NetGameEvent> const in = toNetEvents(events);
    std::vector<NetGameEvent> const out = decodeGameEvents(encodeGameEvents(in));
    ASSERT_EQ(out.size(), 1U);
    expectSameEvent(out[0], in[0]);
}

TEST(GameEventsCodecTest, TheMeleeSwingWireTagIsFive) {
    EXPECT_EQ(toUnderlying(NetEventKind::k_melee_swing), 5);
    std::vector<std::byte> dg = encodeGameEvents({eventOf(NetEventKind::k_fire, 3)});
    dg[k_header + k_kind_at] = std::byte{5};
    EXPECT_EQ(decodeGameEvents(dg).at(0).kind, NetEventKind::k_melee_swing);
    dg[k_header + k_kind_at] = std::byte{6};
    EXPECT_THROW((void)decodeGameEvents(dg), std::runtime_error);
}

TEST(ToNetEventsTest, BouncesAreNotStreamed) {
    WorldStepEvents events;
    events.fires.push_back(
        FireEvent{.owner = 1, .projectile_id = 2, .weapon = WeaponType::k_pistol});
    events.bounces.push_back(bounceOf(0));
    std::vector<NetGameEvent> const out = toNetEvents(events);
    ASSERT_EQ(out.size(), 1U);
    EXPECT_EQ(out[0].kind, NetEventKind::k_fire);
}

// ---- damageTakenBy ------------------------------------------------------------------

DamageEvent hit(std::uint64_t target, std::int32_t amount, DamageSource source) {
    return DamageEvent{
        .source_owner = 99, .target_agent = target, .amount = amount, .source = source};
}

TEST(DamageTakenByTest, NoDamageIsNullopt) {
    WorldStepEvents events;
    EXPECT_EQ(damageTakenBy(events, 5, 100), std::nullopt);
    events.damage.push_back(hit(5, 0, DamageSource::k_projectile));
    events.damage.push_back(hit(6, 30, DamageSource::k_projectile));
    EXPECT_EQ(damageTakenBy(events, 5, 100), std::nullopt);
}

TEST(DamageTakenByTest, SumsAndNamesTheLargestSource) {
    WorldStepEvents events;
    events.damage.push_back(hit(5, 10, DamageSource::k_projectile));
    events.damage.push_back(hit(7, 500, DamageSource::k_melee));
    events.damage.push_back(hit(5, 40, DamageSource::k_explosion));
    events.damage.push_back(hit(5, 0, DamageSource::k_collision));
    events.damage.push_back(hit(5, 25, DamageSource::k_environment));
    std::optional<DamageTakenData> const taken = damageTakenBy(events, 5, 80);
    ASSERT_TRUE(taken.has_value());
    EXPECT_EQ(taken->amount, 75);
    EXPECT_EQ(taken->source, DamageSource::k_explosion);
    EXPECT_EQ(taken->pool_after, 80);
}

TEST(DamageTakenByTest, TiesNameTheFirst) {
    WorldStepEvents events;
    events.damage.push_back(hit(5, 30, DamageSource::k_melee));
    events.damage.push_back(hit(5, 30, DamageSource::k_collision));
    std::optional<DamageTakenData> const taken = damageTakenBy(events, 5, 10);
    ASSERT_TRUE(taken.has_value());
    EXPECT_EQ(taken->source, DamageSource::k_melee);
}

TEST(DamageTakenByTest, NegativePoolCountsAsZero) {
    WorldStepEvents events;
    events.damage.push_back(hit(5, 30, DamageSource::k_projectile));
    std::optional<DamageTakenData> const taken = damageTakenBy(events, 5, -12);
    ASSERT_TRUE(taken.has_value());
    EXPECT_EQ(taken->pool_after, 0);
}

// hitConfirmFor.
DamageEvent hit(std::uint64_t source, std::uint64_t target, std::int32_t amount, bool midair) {
    DamageEvent d;
    d.source_owner = source;
    d.target_agent = target;
    d.amount = amount;
    d.midair = midair;
    return d;
}

WorldStepEvents withDamage(std::vector<DamageEvent> damage) {
    WorldStepEvents e;
    e.damage = std::move(damage);
    return e;
}

TEST(HitConfirmForTest, NoConfirmedHitGivesNothing) {
    EXPECT_FALSE(hitConfirmFor(WorldStepEvents{}, 1).has_value());
    EXPECT_FALSE(hitConfirmFor(withDamage({hit(1, 1, 10, false)}), 1).has_value()) << "self-hit";
    EXPECT_FALSE(hitConfirmFor(withDamage({hit(1, 2, 0, true)}), 1).has_value()) << "zero amount";
    EXPECT_FALSE(hitConfirmFor(withDamage({hit(3, 2, 10, true)}), 1).has_value()) << "other owner";
}

TEST(HitConfirmForTest, OnePlainHitNamesItsTarget) {
    EXPECT_EQ(hitConfirmFor(withDamage({hit(1, 2, 10, false)}), 1),
              (std::optional<HitConfirmData>{HitConfirmData{2, false}}));
}

TEST(HitConfirmForTest, AMidairHitWinsInEitherOrder) {
    std::optional<HitConfirmData> const want = HitConfirmData{3, true};
    EXPECT_EQ(hitConfirmFor(withDamage({hit(1, 2, 10, false), hit(1, 3, 10, true)}), 1), want);
    EXPECT_EQ(hitConfirmFor(withDamage({hit(1, 3, 10, true), hit(1, 2, 10, false)}), 1), want);
}

TEST(HitConfirmForTest, TwoPlainHitsNameTheFirstTarget) {
    EXPECT_EQ(hitConfirmFor(withDamage({hit(1, 4, 10, false), hit(1, 2, 10, false)}), 1),
              (std::optional<HitConfirmData>{HitConfirmData{4, false}}));
}

}  // namespace
}  // namespace unbound
