/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/replay/round_backfill.hpp"

#include <algorithm>
#include <cmath>
#include <exception>
#include <map>
#include <optional>
#include <utility>
#include <vector>

#include "src/unbound/net/game_events.hpp"
#include "src/unbound/net/launch_offset.hpp"
#include "src/unbound/net/messages.hpp"
#include "src/unbound/replay/replay_format.hpp"
#include "src/unbound/sync/byte_delta.hpp"
#include "src/unbound/sync/serialization.hpp"
#include "unbound/common/interp.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/projectile_properties.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/state/agent_presentation.hpp"
#include "unbound/state/world.hpp"

namespace unbound::replay {

namespace {

/// \brief One rebuildable world record: its record index, its decoded world and its full bytes.
struct WorldEntry {
    std::size_t record_index = 0;
    WorldState world;
    WorldPresentation presentation;
    std::vector<std::byte> full;
    bool changed = false;
};

/// \brief The recorded fires (the first per id) and end events (all, in file order) of a replay.
struct RecordedEvents {
    std::map<std::uint64_t, NetGameEvent> fires;
    std::map<std::uint64_t, std::vector<NetGameEvent>> ends;
};

/// \brief A projectile's first sighting: the world tick it was first recorded at, and a copy.
struct Sighting {
    TickPoint tick = tickFromNanos(0);
    ProjectileState round;
};

/// \brief An eligible fire's straight flight from p0 at t0 to pa at ta, and the round it inserts.
struct Anchor {
    TickPoint t0 = tickFromNanos(0);
    TickPoint ta = tickFromNanos(0);
    Vec3Point<ExactLength> p0;
    Vec3Point<ExactLength> pa;
    ProjectileState round;
    bool seen = false;
};

/// \brief The fires and end events of every `k_message` holding a `k_game_events` datagram that
///   decodes; any other or undecodable payload is skipped.
RecordedEvents collectEvents(std::vector<Record> const& records) {
    RecordedEvents events;
    for (Record const& record : records) {
        if (record.kind != RecordKind::k_message) continue;
        std::vector<NetGameEvent> batch;
        try {
            if (messageType(record.payload) != MessageType::k_game_events) continue;
            batch = decodeGameEvents(record.payload);
        } catch (std::exception const&) {
            continue;
        }
        for (NetGameEvent const& event : batch) {
            if (event.kind == NetEventKind::k_fire) {
                events.fires.emplace(event.projectile_id, event);
            } else if (event.kind == NetEventKind::k_despawn ||
                       event.kind == NetEventKind::k_explosion) {
                events.ends[event.projectile_id].push_back(event);
            }
        }
    }
    return events;
}

/// \brief Every rebuildable world record in file order, decoded through one ChainDecoder.
/// \throws std::runtime_error when a delta does not decode or a world does not deserialize.
std::vector<WorldEntry> decodeWorlds(std::vector<Record> const& records) {
    std::vector<WorldEntry> worlds;
    ChainDecoder chains;
    for (std::size_t i = 0; i < records.size(); ++i) {
        std::optional<std::vector<std::byte>> full = chains.feed(records[i]);
        if (!full) continue;
        RecordKind const kind = records[i].kind;
        if (kind != RecordKind::k_world_key && kind != RecordKind::k_world_delta) continue;
        WorldEntry entry;
        entry.record_index = i;
        entry.world = deserializeWorldState(*full, nullptr, &entry.presentation);
        entry.full = std::move(*full);
        worlds.push_back(std::move(entry));
    }
    return worlds;
}

/// \brief Per projectile id, its first sighting in file order.
std::map<std::uint64_t, Sighting> firstSightings(std::vector<WorldEntry> const& worlds) {
    std::map<std::uint64_t, Sighting> first;
    for (WorldEntry const& entry : worlds) {
        for (ProjectileState const& projectile : entry.world.projectiles) {
            first.try_emplace(projectile.spawn.id, Sighting{entry.world.tick, projectile});
        }
    }
    return first;
}

/// \brief `fire`'s anchor by the rule of `backfillRounds`, or nullopt when it inserts nothing.
std::optional<Anchor> anchorOf(NetGameEvent const& fire, RecordedEvents const& events,
                               std::map<std::uint64_t, Sighting> const& first) {
    if (fire.weapon == weapon::WeaponType::k_none ||
        isBeamProjectile(weapon::projectile(fire.weapon))) {
        return std::nullopt;
    }
    Anchor anchor;
    anchor.t0 = fire.tick;
    anchor.p0 = fire.position;
    auto const seen = first.find(fire.projectile_id);
    if (seen != first.end()) {
        Sighting const& sighting = seen->second;
        if (sighting.round.spawn.spawn_timestamp != fire.tick) return std::nullopt;
        anchor.seen = true;
        anchor.ta = sighting.tick;
        anchor.pa = sighting.round.live.position;
        anchor.round = sighting.round;
    } else {
        auto const ends = events.ends.find(fire.projectile_id);
        if (ends == events.ends.end()) return std::nullopt;
        std::optional<Vec3Point<ExactLength>> position;
        for (NetGameEvent const& end : ends->second) {
            if (end.tick < fire.tick) continue;
            position = endPosition(end, fire);
            if (!position) continue;
            anchor.ta = end.tick;
            break;
        }
        if (!position) return std::nullopt;
        anchor.pa = *position;
        anchor.round.spawn.id = fire.projectile_id;
        anchor.round.spawn.owner = fire.owner;
        anchor.round.spawn.spawn_timestamp = fire.tick;
        anchor.round.spawn.weapon = fire.weapon;
        anchor.round.spawn.origin = anchor.p0;
    }
    std::int64_t const span_ns = toNanos(anchor.ta) - toNanos(anchor.t0);
    if (span_ns <= 0 || span_ns > k_backfill_max_span_ticks * k_physics_tick_ns) {
        return std::nullopt;
    }
    return anchor;
}

/// \brief The chord speed of one axis, `delta` over `span_ns`, rounded to the mm/s and clamped to
///   +-k_max_wire_speed_mm_s.
ExactSpeed chordSpeed(ExactLength delta, std::int64_t span_ns) {
    double const raw =
        static_cast<double>(toMillimeters(delta)) * 1e9 / static_cast<double>(span_ns);
    std::int64_t const rounded = std::clamp(static_cast<std::int64_t>(std::llround(raw)),
                                            -k_max_wire_speed_mm_s, k_max_wire_speed_mm_s);
    return rounded * (mm / s);
}

/// \brief The owner agent's team in `world`, or 0 when `world` lacks the owner.
std::uint8_t ownerTeam(WorldState const& world, std::uint64_t owner) {
    for (PlayerState const& agent : world.agents) {
        if (agent.spawn.agent_id == owner) return agent.spawn.team_id;
    }
    return 0;
}

/// \brief Whether `world` holds a projectile with id `id`.
bool holdsProjectile(WorldState const& world, std::uint64_t id) {
    return std::any_of(world.projectiles.begin(), world.projectiles.end(),
                       [id](ProjectileState const& p) { return p.spawn.id == id; });
}

/// \brief Appends `anchor`'s round to every world with t0 <= tick < ta that lacks its id, flying
///   straight from p0 to pa; returns how many worlds got it.
std::size_t insertRound(Anchor const& anchor, std::vector<WorldEntry>& worlds) {
    std::int64_t const t0_ns = toNanos(anchor.t0);
    std::int64_t const ta_ns = toNanos(anchor.ta);
    double const span = static_cast<double>(ta_ns - t0_ns);
    auto const at = [&](std::int64_t tick_ns) {
        return lerpPoint(anchor.p0, anchor.pa, static_cast<double>(tick_ns - t0_ns) / span);
    };
    Vec3<ExactSpeed> const velocity{chordSpeed(anchor.pa.x - anchor.p0.x, ta_ns - t0_ns),
                                    chordSpeed(anchor.pa.y - anchor.p0.y, ta_ns - t0_ns),
                                    chordSpeed(anchor.pa.z - anchor.p0.z, ta_ns - t0_ns)};
    std::size_t inserted = 0;
    for (WorldEntry& entry : worlds) {
        std::int64_t const tick_ns = toNanos(entry.world.tick);
        if (tick_ns < t0_ns || tick_ns >= ta_ns) continue;
        if (holdsProjectile(entry.world, anchor.round.spawn.id)) continue;
        ProjectileState round = anchor.round;
        if (!anchor.seen) round.spawn.owner_team = ownerTeam(entry.world, round.spawn.owner);
        round.live = ProjectileLive{};
        round.live.position = at(tick_ns);
        round.live.prev_position = at(std::max(tick_ns - k_physics_tick_ns, t0_ns));
        round.live.velocity = velocity;
        round.scratch = ProjectileScratch{};
        entry.world.projectiles.push_back(round);
        entry.changed = true;
        ++inserted;
    }
    return inserted;
}

/// \brief Rewrites the world chain of `records` from `worlds`: a changed world is re-serialized, a
///   key holds its full bytes, and a delta is re-encoded against its predecessor's full bytes
///   when either of the two changed.
void reencode(std::vector<Record>& records, std::vector<WorldEntry>& worlds) {
    WorldEntry const* previous = nullptr;
    for (WorldEntry& entry : worlds) {
        if (entry.changed) {
            entry.full =
                serializeWorldState(entry.world,
                                    SnapshotSections::k_full | SnapshotSections::k_loadouts |
                                        SnapshotSections::k_presentation,
                                    &entry.presentation);
        }
        Record& record = records[entry.record_index];
        if (record.kind == RecordKind::k_world_key) {
            if (entry.changed) record.payload = entry.full;
        } else if (previous != nullptr && (entry.changed || previous->changed)) {
            record.payload = encodeByteDelta(previous->full, entry.full);
        }
        previous = &entry;
    }
}

}  // namespace

BackfillResult backfillRounds(DecodedReplay replay) {
    BackfillResult result;
    RecordedEvents const events = collectEvents(replay.records);
    std::vector<WorldEntry> worlds = decodeWorlds(replay.records);
    std::vector<Anchor> anchors;
    {
        std::map<std::uint64_t, Sighting> const first = firstSightings(worlds);
        for (auto const& [id, fire] : events.fires) {
            if (std::optional<Anchor> anchor = anchorOf(fire, events, first)) {
                anchors.push_back(std::move(*anchor));
            }
        }
    }
    for (Anchor const& anchor : anchors) {
        std::size_t const inserted = insertRound(anchor, worlds);
        if (inserted == 0) continue;
        result.stats.insertions += inserted;
        ++(anchor.seen ? result.stats.seen_rounds : result.stats.unseen_rounds);
    }
    reencode(replay.records, worlds);
    result.stats.records_rewritten = static_cast<std::size_t>(
        std::count_if(worlds.begin(), worlds.end(), [](WorldEntry const& e) { return e.changed; }));
    result.replay = std::move(replay);
    return result;
}

}  // namespace unbound::replay
