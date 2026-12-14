/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>
#include <vector>

namespace unbound {
inline namespace game {

/// \brief One utterance of the voice-command system. The enumerator value is the wire byte;
///   values >= k_count are invalid. Order, texts, shapes and samples: k_voice_lines.
enum class VoiceLineId : std::uint8_t {
    k_shazbot,
    k_quiet,
    k_wait,
    k_move,
    k_oops,
    k_thanks,
    k_anytime,
    k_dont_know,
    k_woohoo,
    k_hi,
    k_yes,
    k_no,
    k_sorry,
    k_help,
    k_bye,
    k_defend_our_flag,
    k_have_flag,
    k_give_flag,
    k_retrieve_flag,
    k_flag_secure,
    k_take_flag,
    k_too_bad,
    k_best_you_can,
    k_greatest,
    k_graceful,
    k_when_learn,
    k_awesome,
    k_good_game,
    k_nice_move,
    k_great_shot,
    k_you_rock,
    k_grab_route,
    k_grab_exit,
    k_will_capture,
    k_clear_enemy_stand,
    k_cover_me,
    k_attack_via,
    k_will_attack,
    k_grab_time_query,
    k_enemy_stand_clear,
    k_roaming,
    k_capper_incoming,
    k_will_defend,
    k_spot_capper,
    k_our_stand_clear,
    k_incoming_from,
    k_will_stay_on_flag,
    k_grab_time,  ///< capper: "Grabbing in {s}s"; appended, wire byte 47
    k_count,
};

/// \brief A direction a role line names. k_none: no direction. The enumerator value is the
///   wire byte; values >= k_count are invalid.
enum class VoiceDirection : std::uint8_t {
    k_none,
    k_front,
    k_back,
    k_left,
    k_right,
    k_west,
    k_east,
    k_count,
};

/// \brief Seconds per time step of a timed role line: time_step n means n * k_voice_time_step_s.
inline constexpr std::uint8_t k_voice_time_step_s = 5;
/// \brief The largest time step; a timed line takes 0 (no time given) .. k_voice_time_steps.
inline constexpr std::uint8_t k_voice_time_steps = 9;

/// \brief Which arguments a line takes.
enum class VoiceArgShape : std::uint8_t {
    k_none,                 ///< no direction, no time
    k_direction,            ///< direction
    k_direction_time,       ///< direction, and time_step 0 .. k_voice_time_steps
    k_two_directions_time,  ///< direction, direction2 (different), time_step 0 ..
                            ///< k_voice_time_steps
    k_time,                 ///< time_step 0 .. k_voice_time_steps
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

/// \brief One voice call: what is said, with which arguments, to whom, from where. The unit
///   every caller (the voice menu, a program) asks for and the server routes.
/// \detail The arguments trail so every positional {line, audience, placement} initializer
///   keeps compiling; voiceCallWellFormed (voice_rules.hpp) says which must be set.
struct VoiceCall {
    VoiceLineId line = VoiceLineId::k_shazbot;
    VoiceAudience audience = VoiceAudience::k_all;
    VoicePlacement placement = VoicePlacement::k_radio;
    VoiceDirection direction =
        VoiceDirection::k_none;  ///< first key's direction ("to" of k_grab_route)
    VoiceDirection direction2 = VoiceDirection::k_none;  ///< second key's direction ("from")
    std::uint8_t time_step = 0;  ///< 0: no time given; 1 .. k_voice_time_steps
    bool operator==(VoiceCall const&) const = default;
};

/// \brief A call the server accepted, as each recipient receives it.
struct VoiceDelivery {
    std::uint64_t speaker = 0;
    VoiceCall call;
    bool operator==(VoiceDelivery const&) const = default;
};

/// \brief A line's texts, its argument shape and its sample file.
/// \detail `text` is the full chat text of a k_none line, else the template voiceCallText fills
///   (`{d1}`, `{d2}`) when no time is given. `timed_text` is the template for time_step >= 1
///   (`{d1}`, `{d2}`, `{s}`); it is non-empty exactly for the shapes with a time.
///   `sample_file` is the clip's file name inside a voice pack directory (`sounds/voice/<pack>/`):
///   the enumerator's name without `k_`, plus `.wav`, for every line (no directory part, unique
///   across lines). A line with arguments has one clip, its base phrase.
struct VoiceLineDescription {
    std::string_view text;
    std::string_view timed_text;
    VoiceArgShape shape = VoiceArgShape::k_none;
    std::string_view sample_file;
};

/// \brief Every line by VoiceLineId; each line's sample_file is "<enumerator without k_>.wav";
///   k_grab_route is k_two_directions_time, k_grab_exit k_direction_time, k_attack_via,
///   k_roaming and k_incoming_from k_direction, k_capper_incoming and k_grab_time k_time,
///   every other line k_none.
inline constexpr std::array<VoiceLineDescription, static_cast<std::size_t>(VoiceLineId::k_count)>
    k_voice_lines{{
        {"Shazbot", "", VoiceArgShape::k_none, "shazbot.wav"},
        {"Quiet", "", VoiceArgShape::k_none, "quiet.wav"},
        {"Wait", "", VoiceArgShape::k_none, "wait.wav"},
        {"Move", "", VoiceArgShape::k_none, "move.wav"},
        {"Oops", "", VoiceArgShape::k_none, "oops.wav"},
        {"Thanks", "", VoiceArgShape::k_none, "thanks.wav"},
        {"Anytime", "", VoiceArgShape::k_none, "anytime.wav"},
        {"I don't know", "", VoiceArgShape::k_none, "dont_know.wav"},
        {"Woohoo", "", VoiceArgShape::k_none, "woohoo.wav"},
        {"Hi", "", VoiceArgShape::k_none, "hi.wav"},
        {"Yes", "", VoiceArgShape::k_none, "yes.wav"},
        {"No", "", VoiceArgShape::k_none, "no.wav"},
        {"Sorry", "", VoiceArgShape::k_none, "sorry.wav"},
        {"Help", "", VoiceArgShape::k_none, "help.wav"},
        {"Bye", "", VoiceArgShape::k_none, "bye.wav"},
        {"Defend our flag!", "", VoiceArgShape::k_none, "defend_our_flag.wav"},
        {"I have the flag!", "", VoiceArgShape::k_none, "have_flag.wav"},
        {"Give me the flag!", "", VoiceArgShape::k_none, "give_flag.wav"},
        {"Retrieve our flag!", "", VoiceArgShape::k_none, "retrieve_flag.wav"},
        {"Our flag is secure!", "", VoiceArgShape::k_none, "flag_secure.wav"},
        {"Take the flag from me!", "", VoiceArgShape::k_none, "take_flag.wav"},
        {"Awww, that's too bad!", "", VoiceArgShape::k_none, "too_bad.wav"},
        {"Is that the best you can do?", "", VoiceArgShape::k_none, "best_you_can.wav"},
        {"I am the greatest!", "", VoiceArgShape::k_none, "greatest.wav"},
        {"THAT was graceful!", "", VoiceArgShape::k_none, "graceful.wav"},
        {"When will you learn?", "", VoiceArgShape::k_none, "when_learn.wav"},
        {"Awesome", "", VoiceArgShape::k_none, "awesome.wav"},
        {"Good game", "", VoiceArgShape::k_none, "good_game.wav"},
        {"Nice move", "", VoiceArgShape::k_none, "nice_move.wav"},
        {"Great shot", "", VoiceArgShape::k_none, "great_shot.wav"},
        {"You rock!", "", VoiceArgShape::k_none, "you_rock.wav"},
        {"Grabbing, {d2} to {d1}", "Grabbing, {d2} to {d1}, in {s}s",
         VoiceArgShape::k_two_directions_time, "grab_route.wav"},
        {"Grabbing, exit {d1}", "Grabbing, exit {d1}, in {s}s", VoiceArgShape::k_direction_time,
         "grab_exit.wav"},
        {"I will capture the enemy flag!", "", VoiceArgShape::k_none, "will_capture.wav"},
        {"Clear the enemy flag stand!", "", VoiceArgShape::k_none, "clear_enemy_stand.wav"},
        {"Cover me!", "", VoiceArgShape::k_none, "cover_me.wav"},
        {"Attacking via {d1}", "", VoiceArgShape::k_direction, "attack_via.wav"},
        {"I will attack!", "", VoiceArgShape::k_none, "will_attack.wav"},
        {"What is the flag-grab time?", "", VoiceArgShape::k_none, "grab_time_query.wav"},
        {"Enemy stand is clear.", "", VoiceArgShape::k_none, "enemy_stand_clear.wav"},
        {"Roaming {d1}", "", VoiceArgShape::k_direction, "roaming.wav"},
        {"Enemy capper incoming!", "Enemy capper incoming in {s} seconds!", VoiceArgShape::k_time,
         "capper_incoming.wav"},
        {"I will defend!", "", VoiceArgShape::k_none, "will_defend.wav"},
        {"Spot the enemy flag capper!", "", VoiceArgShape::k_none, "spot_capper.wav"},
        {"Our stand is clear.", "", VoiceArgShape::k_none, "our_stand_clear.wav"},
        {"Incoming from {d1}", "", VoiceArgShape::k_direction, "incoming_from.wav"},
        {"I will stay on flag!", "", VoiceArgShape::k_none, "will_stay_on_flag.wav"},
        {"Grabbing!", "Grabbing in {s}s", VoiceArgShape::k_time, "grab_time.wav"},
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
