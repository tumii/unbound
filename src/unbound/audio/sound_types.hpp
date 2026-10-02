#pragma once

#include <cstdint>
#include <optional>
#include <vector>

#include "unbound/common/weapon/weapon_type.hpp"

namespace unbound {

/// \brief The sound subsystem's event vocabulary, rendered on the sound thread.
enum class SoundKind : std::uint8_t {
    k_fire,
    k_explosion,
    k_melee_swing,
    k_mine_armed,
    k_mine_alert,
};

/// \brief An event's local-vs-remote origin: the same action plays a crisp local variant and a
///   duller remote confirmation. Selects the timbre only.
enum class SoundOrigin : std::uint8_t {
    k_local,
    k_remote,
};

/// \brief A world point (mm) or velocity (mm/s) as raw doubles.
/// \detail The audio layer is untyped (like render): the typed sim vectors cross into it as plain
///   doubles at the producer bridge, so nothing here pulls in mp-units.
struct SoundVec3 {
    double x = 0.0;
    double y = 0.0;
    double z = 0.0;
};

/// \brief The smallest replay playback rate magnitude a sound honours (tape-like playback): a
///   slower rate plays as if it were this one.
inline constexpr double k_playback_rate_min = 0.25;
/// \brief The largest replay playback rate magnitude a sound honours (tape-like playback): a
///   faster rate plays as if it were this one.
inline constexpr double k_playback_rate_max = 4.0;

/// \brief The tape the current sounds play from.
/// \detail `rate` is the signed playback speed (percent / 100); 1.0 in live play; 0.0 while
///   paused. `epoch_ns` is the steady_clock ns at which the current uninterrupted stretch of tape
///   began (session start, a jump, a sign change of the speed, entering spooling, returning live);
///   a producer's epochs never decrease.
struct TapeState {
    double rate = 1.0;
    std::int64_t epoch_ns = 0;
};

/// \brief One sound to play: what/why (kind/origin/weapon), where, and when.
/// \detail `weapon` selects the fire timbre and scales the explosion; producers pass k_none where
///   the kind names no weapon. `source_position` world mm. `play_at_ns` steady_clock ns (0 or
///   past = as soon as possible). `playback_rate` replay speed (percent / 100), 1.0 live, never 0.
struct SoundEvent {
    SoundKind kind = SoundKind::k_fire;
    SoundOrigin origin = SoundOrigin::k_local;
    weapon::WeaponType weapon = weapon::WeaponType::k_none;
    SoundVec3 source_position;
    std::int64_t play_at_ns = 0;
    double playback_rate = 1.0;
};

/// \brief Where the sound is heard from: world mm, velocity mm/s, horizontal facing (radians,
///   +x is 0), and the agent being listened through (ego or followed agent; nullopt for a free
///   camera).
struct ListenerPose {
    SoundVec3 position;
    SoundVec3 velocity;
    double facing_yaw = 0.0;
    std::optional<std::uint64_t> agent_id;
};

/// \brief A continuous, looping voice driven by agent state, not one-shot events.
enum class LoopKind : std::uint8_t {
    k_jet,
    k_attach,
};

/// \brief One loop that should currently sound: which agent, which kind, and where.
/// \detail `carve_work` [0,1] lifts the attach hum's pitch (loopPitchScale); 0 for jet loops.
struct LoopSource {
    std::uint64_t agent_id = 0;
    LoopKind kind = LoopKind::k_jet;
    SoundVec3 position;
    double carve_work = 0.0;
};

/// \brief One producer iteration's continuous state: the tape, the steady_clock ns the positions
///   were sampled at, and every loop source.
struct SoundScene {
    TapeState tape;
    std::int64_t stamp_ns = 0;
    std::vector<LoopSource> loops;
};

}  // namespace unbound
