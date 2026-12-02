/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/shell/camera_track.hpp"

#include <charconv>
#include <cmath>
#include <cstddef>
#include <numbers>
#include <system_error>
#include <utility>

#include "src/unbound/render/fov.hpp"
#include "src/unbound/render/look_at.hpp"
#include "unbound/common/angle.hpp"
#include "unbound/common/interp.hpp"
#include "unbound/common/playback_speed.hpp"
#include "unbound/common/units.hpp"
#include "unbound/kinematics/suit.hpp"
#include "unbound/kinematics/tuning.hpp"

namespace unbound::shell {

namespace {

constexpr std::int64_t k_ns_per_ms = 1'000'000;

/// \brief The tokens of one line: separated by spaces and tabs, comment and trailing '\r' gone.
std::vector<std::string_view> lineTokens(std::string_view line) {
    if (std::size_t const hash = line.find('#'); hash != std::string_view::npos) {
        line = line.substr(0, hash);
    }
    if (!line.empty() && line.back() == '\r') {
        line.remove_suffix(1);
    }
    std::vector<std::string_view> tokens;
    std::size_t pos = 0;
    while (pos < line.size()) {
        std::size_t const start = line.find_first_not_of(" \t\r", pos);
        if (start == std::string_view::npos) {
            break;
        }
        std::size_t end = line.find_first_of(" \t", start);
        if (end == std::string_view::npos) {
            end = line.size();
        }
        tokens.push_back(line.substr(start, end - start));
        pos = end;
    }
    return tokens;
}

/// \brief A whole-token unsigned decimal integer; nullopt for anything else (a sign included).
std::optional<std::uint64_t> parseUnsigned(std::string_view token) {
    std::uint64_t value = 0;
    if (token.empty() || token.front() == '+' || token.front() == '-') {
        return std::nullopt;
    }
    auto const [ptr, ec] = std::from_chars(token.data(), token.data() + token.size(), value);
    if (ec != std::errc{} || ptr != token.data() + token.size()) {
        return std::nullopt;
    }
    return value;
}

/// \brief A whole-token finite double; nullopt for anything else.
std::optional<double> parseFinite(std::string_view token) {
    double value = 0.0;
    if (token.empty()) {
        return std::nullopt;
    }
    auto const [ptr, ec] = std::from_chars(token.data(), token.data() + token.size(), value);
    if (ec != std::errc{} || ptr != token.data() + token.size() || !std::isfinite(value)) {
        return std::nullopt;
    }
    return value;
}

/// \brief A millisecond count that is a multiple of 10, in ns; nullopt otherwise.
std::optional<std::int64_t> parseMsGrid(std::string_view token) {
    std::optional<std::uint64_t> const ms = parseUnsigned(token);
    if (!ms || *ms % 10 != 0 || *ms > static_cast<std::uint64_t>(INT64_MAX / k_ns_per_ms)) {
        return std::nullopt;
    }
    return static_cast<std::int64_t>(*ms) * k_ns_per_ms;
}

/// \brief Three comma-separated finite doubles; nullopt otherwise.
std::optional<Vec3d> parsePoint(std::string_view token) {
    std::size_t const c1 = token.find(',');
    if (c1 == std::string_view::npos) {
        return std::nullopt;
    }
    std::size_t const c2 = token.find(',', c1 + 1);
    if (c2 == std::string_view::npos || token.find(',', c2 + 1) != std::string_view::npos) {
        return std::nullopt;
    }
    std::optional<double> const x = parseFinite(token.substr(0, c1));
    std::optional<double> const y = parseFinite(token.substr(c1 + 1, c2 - c1 - 1));
    std::optional<double> const z = parseFinite(token.substr(c2 + 1));
    if (!x || !y || !z) {
        return std::nullopt;
    }
    return Vec3d{*x, *y, *z};
}

/// \brief Reads one key line's tokens left to right, recording the first error.
class KeyLineReader {
   public:
    /// \brief A reader over `tokens`, whose first token is the key name `key`.
    KeyLineReader(std::vector<std::string_view> const& tokens, std::string_view key)
        : m_tokens(tokens), m_key(key) {}

    /// \brief The first error, empty while there is none.
    [[nodiscard]] std::string const& error() const { return m_error; }

    /// \brief Whether a token remains.
    [[nodiscard]] bool more() const { return m_pos < m_tokens.size(); }

    /// \brief The next token without consuming it.
    /// \pre more().
    [[nodiscard]] std::string_view peek() const { return m_tokens[m_pos]; }

    /// \brief Consumes the next token.
    /// \pre more().
    void skip() { ++m_pos; }

    /// \brief Records `message` as the error unless one is already set; returns false.
    bool fail(std::string message) {
        if (m_error.empty()) {
            m_error = std::move(message);
        }
        return false;
    }

    /// \brief Reads "@<ms>" into `at_ns`.
    bool readTime(std::int64_t* at_ns) {
        if (!more() || peek().front() != '@') {
            return fail(std::string(m_key) + " needs @<ms>");
        }
        std::string_view const token = m_tokens[m_pos++];
        std::optional<std::int64_t> const ns = parseMsGrid(token.substr(1));
        if (!ns) {
            return fail("invalid time '" + std::string(token) + "'");
        }
        *at_ns = *ns;
        return true;
    }

    /// \brief Reads an optional "cut | linear <ms> | smooth <ms>" into `key`.
    bool readBlend(CameraKey* key) {
        if (!more()) {
            return true;
        }
        std::string_view const word = peek();
        if (word == "cut") {
            ++m_pos;
            return true;
        }
        if (word != "linear" && word != "smooth") {
            return true;
        }
        ++m_pos;
        if (!more()) {
            return fail(std::string(word) + " needs a duration");
        }
        std::string_view const token = m_tokens[m_pos++];
        std::optional<std::int64_t> const ns = parseMsGrid(token);
        if (!ns || *ns == 0 || *ns > INT64_MAX - key->at_ns) {
            return fail("invalid " + std::string(word) + " duration '" + std::string(token) + "'");
        }
        key->blend = word == "linear" ? TrackBlend::k_linear : TrackBlend::k_smooth;
        key->blend_ns = *ns;
        return true;
    }

    /// \brief Reads an agent id into `id`.
    bool readAgent(std::uint64_t* id) {
        if (!more()) {
            return fail(std::string(m_key) + " needs an agent id");
        }
        std::string_view const token = m_tokens[m_pos++];
        std::optional<std::uint64_t> const value = parseUnsigned(token);
        if (!value) {
            return fail("invalid agent id '" + std::string(token) + "'");
        }
        *id = *value;
        return true;
    }

    /// \brief Reads the required keyword `word` followed by a point into `point`.
    bool readPoint(std::string_view word, Vec3d* point) {
        if (!more() || peek() != word || m_pos + 1 >= m_tokens.size()) {
            return fail(std::string(m_key) + " needs '" + std::string(word) + "'");
        }
        ++m_pos;
        std::string_view const token = m_tokens[m_pos++];
        std::optional<Vec3d> const value = parsePoint(token);
        if (!value) {
            return fail("invalid point '" + std::string(token) + "'");
        }
        *point = *value;
        return true;
    }

    /// \brief Reads the required keyword `word` followed by a finite number that `accept` admits
    ///   into `value`.
    bool readNumber(std::string_view word, double* value, bool (*accept)(double)) {
        if (!more() || peek() != word || m_pos + 1 >= m_tokens.size()) {
            return fail(std::string(m_key) + " needs '" + std::string(word) + "'");
        }
        ++m_pos;
        return readNumberValue(word, value, accept);
    }

    /// \brief Reads the value after an optional keyword `word` when it is the next token; the
    ///   value must be finite and admitted by `accept`.
    bool readOptionalNumber(std::string_view word, double* value, bool* present,
                            bool (*accept)(double)) {
        *present = false;
        if (!more() || peek() != word) {
            return true;
        }
        ++m_pos;
        if (!more()) {
            return fail(std::string(m_key) + " needs '" + std::string(word) + "'");
        }
        *present = true;
        return readNumberValue(word, value, accept);
    }

    /// \brief Fails on the first token left over.
    bool finish() {
        if (more()) {
            return fail("unexpected '" + std::string(peek()) + "'");
        }
        return true;
    }

   private:
    /// \brief Reads the finite number token after keyword `word`, which `accept` must admit.
    bool readNumberValue(std::string_view word, double* value, bool (*accept)(double)) {
        std::string_view const token = m_tokens[m_pos++];
        std::optional<double> const parsed = parseFinite(token);
        if (!parsed || !accept(*parsed)) {
            return fail("invalid " + std::string(word) + " '" + std::string(token) + "'");
        }
        *value = *parsed;
        return true;
    }

    std::vector<std::string_view> const& m_tokens;
    std::string_view m_key;
    std::size_t m_pos = 1;
    std::string m_error;
};

/// \brief Admits every finite value.
bool anyFinite(double /*value*/) { return true; }

/// \brief Admits a value above 0.
bool positive(double value) { return value > 0.0; }

/// \brief Admits a FOV within [render::k_fov_hard_min_deg, render::k_fov_hard_max_deg].
bool fovInRange(double value) {
    return value >= render::k_fov_hard_min_deg && value <= render::k_fov_hard_max_deg;
}

/// \brief Parses one key line's tokens into `key`; returns the error, empty on success.
std::string parseKeyLine(std::vector<std::string_view> const& tokens, CameraKey* key) {
    std::string_view const name = tokens[0];
    if (name == "pose") {
        key->rig = TrackRig::k_pose;
    } else if (name == "follow") {
        key->rig = TrackRig::k_follow;
    } else if (name == "orbit") {
        key->rig = TrackRig::k_orbit;
    } else if (name == "look_at") {
        key->rig = TrackRig::k_look_at;
    } else if (name == "pov") {
        key->rig = TrackRig::k_pov;
    } else {
        return "unknown key '" + std::string(name) + "'";
    }
    KeyLineReader reader(tokens, name);
    if (!reader.readTime(&key->at_ns)) {
        return reader.error();
    }
    if (key->rig == TrackRig::k_pov) {
        reader.finish();
        return reader.error();
    }
    if (!reader.readBlend(key)) {
        return reader.error();
    }
    if (key->rig != TrackRig::k_pose && !reader.readAgent(&key->agent_id)) {
        return reader.error();
    }
    bool ok = true;
    switch (key->rig) {
        case TrackRig::k_pose:
        case TrackRig::k_follow:
            ok = reader.readPoint("eye", &key->eye_mm) && reader.readPoint("at", &key->at_mm);
            break;
        case TrackRig::k_orbit:
            ok = reader.readNumber("radius", &key->radius_mm, positive);
            break;
        case TrackRig::k_look_at:
            ok = reader.readPoint("eye", &key->eye_mm);
            break;
        case TrackRig::k_pov:
            break;
    }
    if (!ok) {
        return reader.error();
    }
    if (key->rig == TrackRig::k_orbit) {
        bool present = false;
        if (!reader.readNumber("height", &key->height_mm, anyFinite) ||
            !reader.readNumber("rate", &key->rate_deg_s, anyFinite) ||
            !reader.readOptionalNumber("phase", &key->phase_deg, &present, anyFinite)) {
            return reader.error();
        }
    }
    double fov = 0.0;
    bool fov_present = false;
    if (!reader.readOptionalNumber("fov", &fov, &fov_present, fovInRange)) {
        return reader.error();
    }
    if (fov_present) {
        key->fov_deg = fov;
    }
    reader.finish();
    return reader.error();
}

/// \brief Parses a speed line's tokens into `key`; returns the error, empty on success.
/// \pre tokens[0] is "speed".
std::string parseSpeedLine(std::vector<std::string_view> const& tokens, replay::SpeedKey* key) {
    KeyLineReader reader(tokens, "speed");
    if (!reader.readTime(&key->at_ns)) {
        return reader.error();
    }
    if (!reader.more()) {
        return "speed needs a percent";
    }
    std::string_view const percent_token = reader.peek();
    reader.skip();
    std::optional<std::uint64_t> const percent = parseUnsigned(percent_token);
    if (!percent || *percent < static_cast<std::uint64_t>(k_playback_speed_step_percent) ||
        *percent > static_cast<std::uint64_t>(k_playback_speed_max_percent) ||
        *percent % static_cast<std::uint64_t>(k_playback_speed_step_percent) != 0) {
        return "invalid percent '" + std::string(percent_token) + "'";
    }
    key->percent = static_cast<int>(*percent);
    if (reader.more() && reader.peek() == "ramp") {
        reader.skip();
        if (!reader.more()) {
            return "ramp needs a duration";
        }
        std::string_view const token = reader.peek();
        reader.skip();
        std::optional<std::int64_t> const ns = parseMsGrid(token);
        if (!ns || *ns == 0 || *ns > k_max_speed_ramp_ns || *ns > INT64_MAX - key->at_ns) {
            return "invalid ramp duration '" + std::string(token) + "'";
        }
        key->ramp_ns = *ns;
    }
    reader.finish();
    return reader.error();
}

/// \brief Decimal milliseconds of `ns`.
std::string msText(std::int64_t ns) { return std::to_string(ns / k_ns_per_ms); }

/// \brief One rig's evaluation: eye, target and FOV.
struct RigShot {
    Vec3d eye;
    Vec3d target;
    double fov_deg = 0.0;
};

/// \brief The agent of `agents` whose spawn.agent_id is `id`; null when none.
PlayerState const* findAgent(std::vector<PlayerState> const& agents, std::uint64_t id) {
    for (PlayerState const& agent : agents) {
        if (agent.spawn.agent_id == id) {
            return &agent;
        }
    }
    return nullptr;
}

/// \brief `key`'s rig at `recording_ns`; nullopt for k_pov or an absent agent.
std::optional<RigShot> rigShot(CameraKey const& key, std::int64_t recording_ns,
                               std::vector<PlayerState> const& agents, double agent_frac,
                               double default_fov_deg) {
    double const fov = key.fov_deg.value_or(default_fov_deg);
    if (key.rig == TrackRig::k_pov) {
        return std::nullopt;
    }
    if (key.rig == TrackRig::k_pose) {
        return RigShot{key.eye_mm, key.at_mm, fov};
    }
    PlayerState const* agent = findAgent(agents, key.agent_id);
    if (agent == nullptr) {
        return std::nullopt;
    }
    Vec3Point<ExactLength> const feet =
        lerpPoint(agent->live.body.prev_position, agent->live.body.position, agent_frac);
    Vec3d const anchor{static_cast<double>(toMillimeters(feet.x)),
                       static_cast<double>(toMillimeters(feet.y)),
                       static_cast<double>(toMillimeters(feet.z))};
    double const yaw = yawFromQuantum(agent->live.look.view_yaw);
    double const half_height_mm =
        suitCapsule(agent->spawn.suit_type).heightMm().numerical_value_in(mm) / 2.0;
    Vec3d const centre = anchor + Vec3d{0.0, 0.0, half_height_mm};
    switch (key.rig) {
        case TrackRig::k_follow:
            return RigShot{render::bodyFramePoint(anchor, yaw, key.eye_mm),
                           render::bodyFramePoint(anchor, yaw, key.at_mm), fov};
        case TrackRig::k_orbit: {
            double const theta_deg =
                key.phase_deg +
                key.rate_deg_s * static_cast<double>(recording_ns - key.at_ns) / 1e9;
            double const theta = theta_deg * std::numbers::pi / 180.0;
            Vec3d const offset{key.radius_mm * std::cos(theta), key.radius_mm * std::sin(theta),
                               key.height_mm};
            return RigShot{centre + offset, centre, fov};
        }
        case TrackRig::k_look_at:
            return RigShot{key.eye_mm, centre, fov};
        case TrackRig::k_pose:
        case TrackRig::k_pov:
            break;
    }
    return std::nullopt;
}

}  // namespace

CameraTrackParse parseCameraTrack(std::string_view text) {
    CameraTrackParse result;
    CameraTrack track;
    int line_number = 0;
    int speed_line = 0;
    std::size_t pos = 0;
    while (pos <= text.size()) {
        std::size_t end = text.find('\n', pos);
        if (end == std::string_view::npos) {
            end = text.size();
        }
        std::string_view const line = text.substr(pos, end - pos);
        ++line_number;
        pos = end + 1;
        std::vector<std::string_view> const tokens = lineTokens(line);
        if (tokens.empty()) {
            continue;
        }
        if (tokens[0] == "speed") {
            replay::SpeedKey speed;
            std::string error = parseSpeedLine(tokens, &speed);
            if (error.empty() && !track.speed_keys.empty()) {
                replay::SpeedKey const& prev = track.speed_keys.back();
                if (speed.at_ns <= prev.at_ns) {
                    error = "speed time " + msText(speed.at_ns) +
                            " is not after the previous speed key's " + msText(prev.at_ns);
                } else if (prev.at_ns + prev.ramp_ns > speed.at_ns) {
                    error = "speed key at " + msText(speed.at_ns) +
                            " starts before the ramp of line " + std::to_string(speed_line) +
                            " ends at " + msText(prev.at_ns + prev.ramp_ns);
                }
            }
            if (!error.empty()) {
                result.line = line_number;
                result.error = std::move(error);
                return result;
            }
            track.speed_keys.push_back(speed);
            speed_line = line_number;
            continue;
        }
        CameraKey key;
        key.line = line_number;
        std::string error = parseKeyLine(tokens, &key);
        if (error.empty() && !track.keys.empty()) {
            CameraKey const& prev = track.keys.back();
            if (key.at_ns <= prev.at_ns) {
                error = "time " + msText(key.at_ns) + " is not after the previous key's " +
                        msText(prev.at_ns);
            } else if (prev.at_ns + prev.blend_ns > key.at_ns) {
                error = "key at " + msText(key.at_ns) + " starts before the blend of line " +
                        std::to_string(prev.line) + " ends at " +
                        msText(prev.at_ns + prev.blend_ns);
            } else if (prev.rig == TrackRig::k_pov && key.blend != TrackBlend::k_cut) {
                error = "a blend cannot start from pov";
            }
        }
        if (!error.empty()) {
            result.line = line_number;
            result.error = std::move(error);
            return result;
        }
        track.keys.push_back(key);
    }
    if (track.keys.empty()) {
        result.error = "the track has no camera key";
        return result;
    }
    result.track = std::move(track);
    return result;
}

std::optional<CameraTrackShot> cameraTrackShot(CameraTrack const& track, std::int64_t recording_ns,
                                               std::vector<PlayerState> const& agents,
                                               double agent_frac, double default_fov_deg) {
    std::size_t k = track.keys.size();
    for (std::size_t i = 0; i < track.keys.size(); ++i) {
        if (track.keys[i].at_ns <= recording_ns) {
            k = i;
        }
    }
    if (k == track.keys.size()) {
        return std::nullopt;
    }
    CameraKey const& key = track.keys[k];
    if (key.rig == TrackRig::k_pov) {
        return std::nullopt;
    }
    std::optional<RigShot> shot = rigShot(key, recording_ns, agents, agent_frac, default_fov_deg);
    if (key.blend != TrackBlend::k_cut && k > 0 && recording_ns < key.at_ns + key.blend_ns) {
        std::optional<RigShot> const prev =
            rigShot(track.keys[k - 1], recording_ns, agents, agent_frac, default_fov_deg);
        if (prev && shot) {
            double const u =
                static_cast<double>(recording_ns - key.at_ns) / static_cast<double>(key.blend_ns);
            double const w = key.blend == TrackBlend::k_linear ? u : u * u * (3.0 - 2.0 * u);
            shot = RigShot{prev->eye + (shot->eye - prev->eye) * w,
                           prev->target + (shot->target - prev->target) * w,
                           prev->fov_deg + (shot->fov_deg - prev->fov_deg) * w};
        } else if (prev) {
            shot = prev;
        }
    }
    if (!shot) {
        return std::nullopt;
    }
    std::optional<CameraPose> const pose = render::lookAtCameraPose(shot->eye, shot->target);
    if (!pose) {
        return std::nullopt;
    }
    return CameraTrackShot{*pose, shot->fov_deg};
}

std::int64_t displayedRecordingNs(PlaybackView const& playback, double sub_tick_frac) {
    return playback.position_ns - k_physics_tick_ns +
           std::llround(sub_tick_frac * static_cast<double>(k_physics_tick_ns));
}

std::optional<int> trackSpeedPercent(CameraTrack const& track, std::int64_t recording_ns) {
    if (track.speed_keys.empty()) {
        return std::nullopt;
    }
    return snappedPlaybackPercent(
        static_cast<int>(std::lround(replay::speedPercentAt(track.speed_keys, 100, recording_ns))));
}

}  // namespace unbound::shell
