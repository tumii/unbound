/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <array>
#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <stop_token>
#include <tuple>
#include <vector>

#include "src/unbound/audio/sound_types.hpp"
#include "src/unbound/audio/voice.hpp"
#include "unbound/common/weapon/weapon_type.hpp"

namespace unbound {

/// \brief The mix gain every voice-line sample is scaled by (engineering; playtest-tuned).
inline constexpr float k_voice_line_gain = 0.5F;

/// \brief One admitted one-shot as SoundMixer::oneShotVoices reports it.
struct OneShotVoiceInfo {
    SoundKind kind = SoundKind::k_fire;
    std::optional<std::uint64_t> source_id;
    double audible_gain = 0.0;
};

/// \brief One loop voice as SoundMixer::loopVoices reports it (spin_levels: LoopVoice::spinLevel).
struct LoopVoiceInfo {
    std::uint64_t source_id = 0;
    LoopKind kind = LoopKind::k_jet;
    bool releasing = false;
    std::array<double, 2> spin_levels{0.0, 0.0};
};

/// \brief The factor a non-positional k_fire one-shot (the listener's own shot) is rendered
///   with, on top of its kind volume; every other one-shot renders at 1.
inline constexpr float k_own_fire_gain = 0.9F;

/// \brief The sound thread's whole state: one-shot and loop voices, the tape, the listener.
///   Pure (no SDL, no clock of its own; the caller passes now_ns); not thread-safe.
class SoundMixer {
   public:
    /// \pre sample_rate > 0.
    /// \detail Each present clip of every bank of `banks` is resampleBandLimited'd from its rate
    ///   to `sample_rate` and scaled by k_voice_line_gain once, here: lines and words alike.
    ///   `stop` is checked before each clip: once a stop is requested the constructor returns and
    ///   the remaining clips stay absent, as if `banks` did not hold them. The default token never
    ///   stops.
    explicit SoundMixer(int sample_rate, VoiceBanks const& banks = {},
                        std::stop_token const& stop = {});

    /// \brief The listener every following placement, Doppler and fly-by filter uses.
    void setListener(ListenerPose const& listener);

    /// \brief The per-kind one-shot volumes every following renderChunk applies (default all 1).
    void setKindVolumes(SoundKindVolumes volumes);

    /// \brief Adopts `scene`.
    /// \detail Epoch: if scene.tape.epoch_ns > epochNs() it becomes the epoch and every playing
    ///   one-shot stops with a 10 ms fade and every loop releases. The tape (rate) becomes
    ///   scene.tape. Loops: candidates are the scene's sources minus k_flyby sources whose owner
    ///   equals the listener's agent_id or whose weapon has no fly-by (hasFlyby), and minus k_spin
    ///   sources whose spin levels are all 0 (whether or not they have a voice: such a voice is not
    ///   picked and sustains its grace, then releases); audible gain = spatialize
    ///   gain (1 for an own loop: owner equals the listener's agent_id, set, and kind neither
    ///   k_flyby nor k_beam_hum; for k_flyby: flybyGain of closestApproachMm from the listener to
    ///   the source's path from its position to extrapolatePosition(position, velocity, rate,
    ///   10 ms); for k_beam_hum: beamHumGain(closestApproachMm(listener position, position,
    ///   path_end)) x clamp(level, 0, 1); a k_beam_hum loop is never the listener's own);
    ///   selectLoops picks; a picked source gets or keeps its voice (attack(), carve work, spin
    ///   levels). A voice whose source is absent or not picked keeps sustaining for k_loop_grace_ns
    ///   of continuous absence, measured on scene stamp_ns, and then releases (immediately while
    ///   scene.tape.rate
    ///   == 0); one that returns within the grace keeps its voice (no restart). Voices sustaining
    ///   through their grace and releasing voices count against loopCap(kind): at most
    ///   loopCap(kind) unfinished voices of a kind ever exist. A newly picked source of a kind at
    ///   its cap gets no voice in this scene; instead, while fewer voices of that kind are
    ///   releasing than newcomers of that kind wait in this scene, the quietest (audible gain of
    ///   its last source) grace voice of that kind that is neither picked nor releasing is
    ///   released; re-applying the same scene therefore releases no further voice while one release
    ///   per waiting newcomer is under way. The newcomer gets a voice on a later scene once a slot
    ///   has finished. Within one setScene a voice released by the newcomer pass
    ///   itself counts as a releasing voice of its kind for every later newcomer of that pass even
    ///   when it finished at once (released before it was ever rendered), so a slot freed that way
    ///   is taken on a later scene only; a voice released earlier in the same call (grace expiry,
    ///   a rate-0 release, a newer epoch) that has already finished frees its slot in this
    ///   scene. A releasing k_spin voice gets spin targets
    ///   {0, 0}. A voice is keyed by (source_id, kind, weapon). Keeps scene.agents as the poses
    ///   positional voice lines follow (until the next setScene).
    void setScene(SoundScene const& scene);
    /// \brief Whether the last setScene left a picked newcomer without a voice (its kind was at
    ///   its cap), so applying the same scene again may admit it once a slot has finished.
    [[nodiscard]] bool newcomerWaiting() const { return m_newcomer_waiting; }

    /// \brief Offers one one-shot.
    /// \detail Dropped when event.tape_epoch_ns < epochNs(); a newer epoch is adopted first (as in
    ///   setScene). Placement: isPositional(event, listener.agent_id) ? stereoGainFrom(
    ///   spatialize(listener, event.source_position, nearRadiusMm(event.kind))) : StereoGain{1, 1};
    ///   audible gain = the spatialize gain with that near radius (1 when not positional).
    ///   admitOneShot with voiceClass(event.kind), started_ns = max(play_at_ns, cursorNs()),
    ///   against the admitted voices that are not stopping, decides; a stolen voice stops with a 5
    ///   ms fade. An admitted voice plays renderRecipe(cueRecipe(event with intensity clamped to
    ///   [0, 1] and rounded to 1/16)) from play_at_ns, reversed when event.reversed. Rendered cues
    ///   are cached by (kind, origin, weapon, rounded intensity); the cache is cleared when it
    ///   exceeds 512 entries. A k_voice_line plays, in bank event.voice_bank (never a recipe, never
    ///   the cue cache), the clips of voiceCallClips({voice_line, -, -, voice_direction,
    ///   voice_direction2, voice_time_step}). When the line's own clip is present and the sequence
    ///   has more than one entry and every one of them is present, the prepared clips are joined
    ///   end to end into one pcm, with no gap. When only the line's clip is present (or a word
    ///   clip of the sequence is missing), the line's clip plays alone. The pcm plays backwards
    ///   when event.reversed. It is dropped when voice_bank >= k_voice_bank_count or that bank
    ///   has no clip for the line, even if another bank has one. Admission, epoch and positional
    ///   rules are those of every one-shot.
    void push(SoundEvent const& event);

    /// \brief The next `samples` frames, interleaved L/R (2 x samples floats), clipped to [-1, 1].
    /// \detail The cursor is initialised from now_ns on the first call and resynced forward to
    ///   now_ns after an underrun (now_ns past the cursor); a play_at behind the cursor starts at
    ///   the cursor from its first sample, a play_at inside the chunk starts at its sample. Per
    ///   chunk: positional one-shots are re-placed against the listener at their push position and
    ///   pitched by dopplerFactor with their push velocity (non-positional: {1, 1}, pitch 1); loops
    ///   are placed at extrapolatePosition(source position, velocity, tape rate, cursor - scene
    ///   stamp) (k_flyby gain flybyGain of that position's distance), pitched by |tapeSpeed(rate)|
    ///   x dopplerFactor; a k_beam_hum voice is placed by spatialize at
    ///   closestPointOnSegment(listener position, position, path_end) with that gain, pitched by
    ///   |tapeSpeed(rate)| alone (no Doppler); a loop whose source.owner equals listener.agent_id
    ///   (set) and whose kind is neither k_flyby nor k_beam_hum is the listener's own: it is placed
    ///   with gain 1 and pan
    ///   ownJetPan(listener, source.thrust_dir) for k_jet, 0 for the other kinds, whatever its
    ///   extrapolated position, and pitched by |tapeSpeed(rate)| alone (no Doppler); one-shots
    ///   read at tapeSpeed(rate);
    ///   positional one-shots are placed with nearRadiusMm(kind). Every one-shot sample is
    ///   multiplied by its kind volume, and a non-positional k_fire one-shot also by
    ///   k_own_fire_gain. Finished voices are removed. A
    ///   positional k_voice_line whose source_id names a pose of the last adopted scene is placed
    ///   at extrapolatePosition(pose.position, pose.velocity, tape rate, cursor - scene stamp) and
    ///   pitched by dopplerFactor with pose.velocity, and that becomes its last pose; without such
    ///   a pose it keeps its last pose (initially its push position and velocity). Every other
    ///   one-shot is placed as before.
    /// \pre samples >= 0.
    [[nodiscard]] std::vector<float> renderChunk(std::int64_t now_ns, int samples);

    /// \brief The steady_clock ns of the next frame renderChunk produces.
    [[nodiscard]] std::int64_t cursorNs() const;
    /// \brief The newest tape epoch seen (0 before any).
    [[nodiscard]] std::int64_t epochNs() const;
    /// \brief Admitted one-shots that are neither finished nor stopping (also those still waiting
    ///   for play_at), in admission order.
    [[nodiscard]] std::vector<OneShotVoiceInfo> oneShotVoices() const;
    /// \brief Every loop voice not yet finished, ordered by (source_id, kind, weapon).
    [[nodiscard]] std::vector<LoopVoiceInfo> loopVoices() const;

   private:
    struct OneShot {
        SoundEvent event;
        bool positional = true;
        double audible_gain = 1.0;
        std::int64_t play_at_ns = 0;
        bool anchored = false;
        bool begun = false;
        std::int64_t started_ns = 0;
        std::unique_ptr<OneShotVoice> voice;
    };
    using LoopKey = std::tuple<std::uint64_t, LoopKind, weapon::WeaponType>;
    struct Loop {
        LoopSource source;
        std::optional<std::int64_t> absent_since_ns;
        std::unique_ptr<LoopVoice> voice;
    };
    using CueKey = std::tuple<SoundKind, SoundOrigin, weapon::WeaponType, int>;

    void adoptEpoch(std::int64_t epoch_ns);
    void releaseLoop(Loop* loop);
    void followSource(SoundEvent* event) const;
    std::shared_ptr<std::vector<float> const> cuePcm(SoundEvent const& event);

    int m_sample_rate;
    ListenerPose m_listener;
    TapeState m_tape;
    SoundKindVolumes m_kind_volumes;
    std::int64_t m_epoch_ns = 0;
    std::int64_t m_scene_stamp_ns = 0;
    std::vector<SourcePose> m_scene_agents;
    bool m_newcomer_waiting = false;
    std::array<std::array<std::shared_ptr<std::vector<float> const>, k_voice_clip_count>,
               k_voice_bank_count>
        m_voice_clips;
    std::int64_t m_cursor_ns = 0;
    bool m_started = false;
    std::vector<OneShot> m_one_shots;
    std::map<LoopKey, Loop> m_loops;
    std::map<CueKey, std::shared_ptr<std::vector<float> const>> m_cache;
};

/// \brief One sound-thread poll on `mixer`, in this order: setListener(listener),
///   setScene(*scene) unless `scene` is null (the scene applied before is kept),
///   setKindVolumes(volumes), then push(e) for every element of `events` in order. So an event
///   produced under a scene's new epoch is never dropped as older than the mixer's epoch, and
///   every event is placed against `listener`.
/// \pre mixer is non-null.
void applySoundPoll(SoundMixer* mixer, std::vector<SoundEvent> const& events,
                    ListenerPose const& listener, SoundScene const* scene,
                    SoundKindVolumes volumes);

}  // namespace unbound
