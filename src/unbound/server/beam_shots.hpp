/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <utility>

// How often a joiner's beam shot hit an agent on its own screen and on the server, per ping range.
namespace unbound {

/// \brief Upper limits, in ms, of the ping ranges but the last. A range includes its lower limit
///   and excludes its upper one.
/// \detail Whole numbers: beamTallyLine names the ranges from them in whole ms.
inline constexpr std::array<double, 4> k_beam_ping_edges_ms{50.0, 100.0, 150.0, 200.0};

/// \brief How long after its fire tick a shot is judged, in host ticks.
/// \detail Longer than the time after which the host releases a silent joiner
///   (k_client_timeout_ticks, server/game_host.hpp), so the reliable report of a joiner that is
///   still there has arrived by then.
inline constexpr std::int64_t k_beam_settle_ticks = 600;

/// \brief The most reports without a fired shot kept per owner.
/// \detail Bounds what a client that sends made-up reports can store.
inline constexpr std::size_t k_beam_unfired_reports_per_owner = 8;

/// \brief Judged beam shots of one ping range, by who saw a hit on an agent.
struct BeamBin {
    std::uint64_t both = 0;
    std::uint64_t client_only = 0;
    std::uint64_t server_only = 0;
    std::uint64_t neither = 0;
    bool operator==(BeamBin const&) const = default;
};

/// \brief All judged beam shots: one bin per ping range in ascending order, and the client hits
///   whose shot the server never fired.
struct BeamTally {
    std::array<BeamBin, k_beam_ping_edges_ms.size() + 1> bins{};
    std::uint64_t refused = 0;
    bool operator==(BeamTally const&) const = default;
};

/// \brief One line: "beam shots by ping, both/client only/server only/neither: <50ms a/b/c/d,
///   50-99ms a/b/c/d, 100-149ms a/b/c/d, 150-199ms a/b/c/d, >=200ms a/b/c/d; refused r", without a
///   line break at its end. The range names follow k_beam_ping_edges_ms. Pure.
[[nodiscard]] std::string beamTallyLine(BeamTally const& tally);

/// \brief Pairs each joiner's beam shot on the server with what its client's prediction said.
/// \detail A shot is named by its owner's agent id and its projectile id. It is open from the first
///   fired() or clientHit() until settle() judges it; only settle() ends it with time, so the owner
///   of the ledger calls settle() every host tick. clientHit() and fired() may come in either
///   order. Not thread-safe.
class BeamShotLedger {
   public:
    /// \brief The server fired this shot at host tick `now`. A repeat for an open shot changes
    ///   nothing.
    /// \param ping_ms The owner's round trip now; empty when unknown: the shot is then dropped at
    ///   settle() without being counted, a report for it included.
    void fired(std::uint64_t owner, std::uint64_t projectile_id, std::optional<double> ping_ms,
               std::int64_t now);

    /// \brief The server's shot ended on an agent. Ignored for a shot fired() did not name.
    void serverHit(std::uint64_t owner, std::uint64_t projectile_id);

    /// \brief The owner's client reported a hit; `now` is the host tick. A repeat changes nothing.
    /// \detail A report for a shot not fired yet is kept, at most
    ///   k_beam_unfired_reports_per_owner per owner; a further one is dropped. A report for a shot
    ///   settle() has already judged is one for a shot not fired.
    void clientHit(std::uint64_t owner, std::uint64_t projectile_id, std::int64_t now);

    /// \brief Judges every shot that was fired k_beam_settle_ticks or more before `now`, and drops
    ///   it: one count in the bin of its ping. A report made k_beam_settle_ticks or more before
    ///   `now` whose shot fired() has not named by this call is dropped too and adds one to
    ///   `refused`.
    /// \detail Feed the fired() and serverHit() calls of a tick before its settle(): a shot fired
    ///   exactly k_beam_settle_ticks after its report then still pairs with it. clientHit() may
    ///   come before or after the settle() of its tick, except in the tick that judges the shot: a
    ///   report after that settle() is one for a shot not fired.
    /// \pre `now` never decreases over the calls of one ledger.
    void settle(std::int64_t now);

    /// \brief Drops the open shots and reports of `owner` without counting them.
    void forget(std::uint64_t owner);

    /// \brief Drops every open shot and report without counting them. tally() stays.
    void clearOpen();

    /// \brief The counts since construction.
    [[nodiscard]] BeamTally const& tally() const;

   private:
    /// \brief One shot not judged yet.
    struct OpenShot {
        /// Whether fired() named it; until then it is a report alone.
        bool fired = false;
        bool client_hit = false;
        bool server_hit = false;
        /// The host tick of the fire, or of the report while the shot is not fired.
        std::int64_t since = 0;
        std::optional<double> ping_ms;
    };

    /// \brief Adds the ended `shot` to the tally.
    void count(OpenShot const& shot);

    // By owner, then projectile id.
    std::map<std::pair<std::uint64_t, std::uint64_t>, OpenShot> m_open;
    BeamTally m_tally;
};

}  // namespace unbound
