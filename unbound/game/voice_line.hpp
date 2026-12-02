/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>
#include <vector>

namespace unbound {
inline namespace game {

/// \brief One utterance of the voice-command system: a recorded sample and the text chat shows.
enum class VoiceLineId : std::uint8_t {
    k_shazbot,
    k_count,
};

/// \brief Who a voice line is delivered to. The client's intent only: the server decides the
///   recipients (GameServer::voiceReaches).
enum class VoiceAudience : std::uint8_t {
    k_team,    ///< the speaker's own team and every spectator, like team chat
    k_all,     ///< everyone in the session
    k_nearby,  ///< the speaker, every spectator, every body within k_voice_hearing_radius_mm
    k_count,
};

/// \brief How a voice line sounds.
enum class VoicePlacement : std::uint8_t {
    k_radio,       ///< centred and unattenuated
    k_positional,  ///< from the speaker's body: attenuated, panned, Doppler-shifted, following it
    k_count,
};

/// \brief One voice call: what is said, to whom, from where. The unit every caller (the voice
///   menu, a program) asks for and the server routes.
struct VoiceCall {
    VoiceLineId line = VoiceLineId::k_shazbot;
    VoiceAudience audience = VoiceAudience::k_all;
    VoicePlacement placement = VoicePlacement::k_radio;
    bool operator==(VoiceCall const&) const = default;
};

/// \brief A call the server accepted, as each recipient receives it.
struct VoiceDelivery {
    std::uint64_t speaker = 0;
    VoiceCall call;
    bool operator==(VoiceDelivery const&) const = default;
};

/// \brief A line's chat text and its sample file, relative to the `sounds/` data directory.
struct VoiceLineDescription {
    std::string_view text;
    std::string_view sample_file;
};

/// \brief Every line by VoiceLineId: k_shazbot = {"Shazbot", "voice/shazbot.wav"}.
inline constexpr std::array<VoiceLineDescription, static_cast<std::size_t>(VoiceLineId::k_count)>
    k_voice_lines{{
        {"Shazbot", "voice/shazbot.wav"},
    }};

/// \brief k_voice_lines[line].
/// \pre line < VoiceLineId::k_count.
[[nodiscard]] constexpr VoiceLineDescription const& voiceLineDescription(VoiceLineId line) {
    return k_voice_lines[static_cast<std::size_t>(line)];
}

/// \brief How far (mm, 3D, inclusive) a k_nearby line carries from the speaker's body; equal to
///   the distance at which spatialize's gain reaches 0 (audio/spatial.cpp static_asserts it).
inline constexpr std::int64_t k_voice_hearing_radius_mm = 150'000;

/// \brief The most voice lines one speaker gets admitted into any k_voice_rate_window_ns.
inline constexpr std::size_t k_voice_rate_max_lines = 5;
/// \brief The sliding window of the voice rate limit, ns of server world time.
inline constexpr std::int64_t k_voice_rate_window_ns = 30'000'000'000;

/// \brief One speaker's admitted voice lines: their server world times (ns), oldest first, at
///   most k_voice_rate_max_lines entries.
struct VoiceRateState {
    std::vector<std::int64_t> said_at_ns;
};

}  // namespace game
}  // namespace unbound
