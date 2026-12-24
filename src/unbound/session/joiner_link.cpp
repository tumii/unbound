/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/session/joiner_link.hpp"

#include "src/unbound/net/reliable_bundle.hpp"
#include "src/unbound/net/unordered_delivery.hpp"
#include "unbound/common/enum.hpp"
#include "unbound/kinematics/tuning.hpp"

namespace unbound {

std::optional<WelcomeAdoption> adoptWelcome(JoinerLink& link, WelcomeFacts const& welcome) {
    std::uint32_t const expected_epoch =
        awaitsHelloAnswer(link) ? link.hello_nonce : link.stream_epoch;
    if (welcome.stream_epoch != expected_epoch) return std::nullopt;
    bool const new_generation = welcome.map_generation != link.map_generation;
    if (!link.connection_lost && !link.awaiting_map_welcome && !new_generation &&
        welcome.world_tick_ns <= link.last_welcome_ns) {
        return std::nullopt;
    }
    WelcomeAdoption const adoption{
        .was_reconnect = link.connection_lost,
        .was_map_change = link.awaiting_map_welcome || new_generation,
        .first_real_id =
            link.local_id == k_unspawned_agent_id && welcome.agent_id != k_unspawned_agent_id,
    };
    link = JoinerLink{
        .map_generation = welcome.map_generation,
        .last_welcome_ns = welcome.world_tick_ns,
        .local_id = welcome.agent_id,
        .connection_lost = false,
        .awaiting_map_welcome = false,
        .map_wait_hello_sent = false,
        .hello_nonce = link.hello_nonce,
        .stream_epoch = welcome.stream_epoch,
    };
    return adoption;
}

std::uint32_t beginHelloEpisode(JoinerLink& link) {
    ++link.hello_nonce;
    if (link.hello_nonce == link.stream_epoch) ++link.hello_nonce;
    return link.hello_nonce;
}

bool awaitsHelloAnswer(JoinerLink const& link) { return link.hello_nonce != link.stream_epoch; }

bool welcomeRestartsStream(JoinerLink const& link, std::uint32_t welcome_epoch) {
    return awaitsHelloAnswer(link) && welcome_epoch == link.hello_nonce;
}

std::uint32_t declareConnectionLost(JoinerLink& link) {
    if (!link.connection_lost) {
        link.connection_lost = true;
        static_cast<void>(beginHelloEpisode(link));
    }
    return link.hello_nonce;
}

std::uint32_t noteMapWaitHello(JoinerLink& link) {
    if (!link.map_wait_hello_sent) {
        link.map_wait_hello_sent = true;
        static_cast<void>(beginHelloEpisode(link));
    }
    return link.hello_nonce;
}

std::vector<std::uint32_t> leaveEpochs(JoinerLink const& link) {
    if (!awaitsHelloAnswer(link)) return {link.stream_epoch};
    if (link.last_welcome_ns >= 0) return {link.hello_nonce, link.stream_epoch};
    return {link.hello_nonce};
}

bool acceptsGameEvents(JoinerLink const& link, std::uint32_t map_generation) {
    return map_generation == link.map_generation;
}

ReliableStreamConfig joinedClientReliableConfig() {
    return ReliableStreamConfig{
        .initial_rto_ticks = k_joined_client_initial_rto_ticks,
        .min_rto_ticks = k_joined_client_min_rto_ticks,
        .max_rto_ticks = k_joined_client_max_rto_ticks,
        .early_resend_offsets = {k_joined_client_early_resend_offsets.begin(),
                                 k_joined_client_early_resend_offsets.end()},
        .max_resends_per_drain = k_joined_client_max_resends_per_drain,
        .ride_along_expired = true,
        .unordered = &deliversOnArrival,
    };
}

std::int64_t pingRttTicks(std::int64_t sample_ns) {
    return (sample_ns + k_physics_tick_ns - 1) / k_physics_tick_ns;
}

bool awaitsReliableRestart(JoinerLink const& link) {
    return link.connection_lost || link.map_wait_hello_sent;
}

bool acceptsUnauthenticatedControl(JoinerLink const& link) { return awaitsReliableRestart(link); }

bool provesHostAlive(JoinerLink const& link, std::vector<std::byte> const& raw) {
    constexpr std::size_t k_type_and_epoch_bytes = 1 + sizeof(std::uint32_t);
    if (raw.empty()) return false;
    auto const first_byte = std::to_integer<std::uint8_t>(raw.front());
    if (first_byte == toUnderlying(MessageType::k_join_refused)) return false;
    if (first_byte != toUnderlying(MessageType::k_reliable)) return true;
    return raw.size() >= k_type_and_epoch_bytes &&
           decodeReliableBundleEpoch(raw) == link.stream_epoch;
}

}  // namespace unbound
