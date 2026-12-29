/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/audio/sound_mixer.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <set>
#include <span>
#include <stop_token>
#include <utility>
#include <vector>

#include "src/unbound/audio/sample_bank.hpp"
#include "src/unbound/audio/sound_cues.hpp"
#include "src/unbound/audio/spatial.hpp"
#include "src/unbound/audio/synth.hpp"
#include "src/unbound/audio/voice_budget.hpp"
#include "unbound/game/voice_line.hpp"
#include "unbound/game/voice_words.hpp"

namespace unbound {

namespace {

constexpr double k_epoch_fade_ms = 10.0;
constexpr double k_steal_fade_ms = 5.0;
constexpr std::int64_t k_flyby_lookahead_ns = 10'000'000;
constexpr std::size_t k_max_cached_cues = 512;
constexpr double k_intensity_steps = 16.0;
constexpr std::int64_t k_ns_per_s = 1'000'000'000;

/// \brief Whether `source` may compete for a loop voice heard by `listener` (the fly-by filter).
bool flybyAllowed(LoopSource const& source, ListenerPose const& listener) {
    if (source.kind != LoopKind::k_flyby) return true;
    if (listener.agent_id && *listener.agent_id == source.owner) return false;
    return hasFlyby(source.weapon);
}

/// \brief Whether `source` is the listener's own loop: `listener.agent_id` is set and equals
///   `source.owner`, and the kind is neither k_flyby nor k_beam_hum.
bool isOwnLoop(LoopSource const& source, ListenerPose const& listener) {
    return source.kind != LoopKind::k_flyby && source.kind != LoopKind::k_beam_hum &&
           listener.agent_id && *listener.agent_id == source.owner;
}

/// \brief The audible gain of the k_beam_hum `source` heard by `listener`: beamHumGain of the
///   listener's distance to the beam segment times the source's level clamped to [0, 1].
double beamHumAudibleGain(LoopSource const& source, ListenerPose const& listener) {
    return beamHumGain(closestApproachMm(listener.position, source.position, source.path_end)) *
           std::clamp(source.level, 0.0, 1.0);
}

}  // namespace

SoundMixer::SoundMixer(int sample_rate, VoiceBanks const& banks, std::stop_token const& stop)
    : m_sample_rate(sample_rate) {
    for (std::size_t bank = 0; bank < banks.size(); ++bank) {
        for (std::size_t i = 0; i < banks[bank].size(); ++i) {
            if (stop.stop_requested()) return;
            if (!banks[bank][i].has_value()) continue;
            std::vector<float> clip = resampleBandLimited(banks[bank][i]->samples,
                                                          banks[bank][i]->sample_rate, sample_rate);
            for (float& sample : clip) sample *= k_voice_line_gain;
            m_voice_clips[bank][i] = std::make_shared<std::vector<float> const>(std::move(clip));
        }
    }
}

void SoundMixer::setListener(ListenerPose const& listener) { m_listener = listener; }

void SoundMixer::adoptEpoch(std::int64_t epoch_ns) {
    m_epoch_ns = epoch_ns;
    for (OneShot& one_shot : m_one_shots) {
        one_shot.voice->stop(one_shot.begun ? k_epoch_fade_ms : 0.0);
    }
    for (auto& [key, loop] : m_loops) releaseLoop(&loop);
}

void SoundMixer::releaseLoop(Loop* loop) {
    loop->voice->release();
    if (loop->source.kind == LoopKind::k_spin) loop->voice->setSpinLevels({0.0, 0.0});
}

void SoundMixer::setScene(SoundScene const& scene) {
    if (scene.tape.epoch_ns > m_epoch_ns) adoptEpoch(scene.tape.epoch_ns);
    m_tape = scene.tape;
    m_scene_stamp_ns = scene.stamp_ns;
    m_scene_agents = scene.agents;

    std::vector<std::size_t> source_of;
    std::vector<LoopCandidate> candidates;
    for (std::size_t i = 0; i < scene.loops.size(); ++i) {
        LoopSource const& source = scene.loops[i];
        if (!flybyAllowed(source, m_listener)) continue;
        if (source.kind == LoopKind::k_spin && source.spin_levels[0] <= 0.0 &&
            source.spin_levels[1] <= 0.0) {
            continue;
        }
        double gain = 0.0;
        if (source.kind == LoopKind::k_flyby) {
            SoundVec3 const ahead = extrapolatePosition(source.position, source.velocity,
                                                        scene.tape.rate, k_flyby_lookahead_ns);
            gain = flybyGain(closestApproachMm(m_listener.position, source.position, ahead));
        } else if (source.kind == LoopKind::k_beam_hum) {
            gain = beamHumAudibleGain(source, m_listener);
        } else if (isOwnLoop(source, m_listener)) {
            gain = 1.0;
        } else {
            gain = spatialize(m_listener, source.position).gain;
        }
        source_of.push_back(i);
        candidates.push_back(LoopCandidate{source.kind, source.source_id, gain});
    }

    std::set<LoopKey> picked_keys;
    std::vector<LoopSource const*> newcomers;
    for (std::size_t const picked : selectLoops(candidates)) {
        LoopSource const& source = scene.loops[source_of[picked]];
        LoopKey const key{source.source_id, source.kind, source.weapon};
        picked_keys.insert(key);
        auto const found = m_loops.find(key);
        if (found == m_loops.end()) {
            newcomers.push_back(&source);
            continue;
        }
        Loop& loop = found->second;
        loop.source = source;
        loop.absent_since_ns.reset();
        loop.voice->attack();
        loop.voice->setCarveWork(source.carve_work);
        loop.voice->setSpinLevels(source.spin_levels);
    }
    for (auto& [key, loop] : m_loops) {
        if (picked_keys.contains(key)) continue;
        if (scene.tape.rate == 0.0) {
            releaseLoop(&loop);
            continue;
        }
        if (!loop.absent_since_ns) loop.absent_since_ns = scene.stamp_ns;
        if (scene.stamp_ns - *loop.absent_since_ns >= k_loop_grace_ns) releaseLoop(&loop);
    }
    std::map<LoopKind, std::size_t> waiting;
    std::set<LoopKey> released_now;
    for (LoopSource const* source : newcomers) {
        std::size_t voices_of_kind = 0;
        std::size_t releasing_of_kind = 0;
        Loop* quietest = nullptr;
        double quietest_gain = 0.0;
        for (auto& [key, loop] : m_loops) {
            bool const released_in_pass = released_now.contains(key);
            if (loop.source.kind != source->kind) continue;
            if (loop.voice->finished() && !released_in_pass) continue;
            ++voices_of_kind;
            if (loop.voice->releasing() || released_in_pass) ++releasing_of_kind;
            if (picked_keys.contains(key) || loop.voice->releasing()) continue;
            // ISSUE 26-12-18-01 a waiting loop releases the flyby grace voice by the wrong gain
            double gain = spatialize(m_listener, loop.source.position).gain;
            if (isOwnLoop(loop.source, m_listener)) gain = 1.0;
            if (loop.source.kind == LoopKind::k_beam_hum) {
                gain = beamHumAudibleGain(loop.source, m_listener);
            }
            if (quietest == nullptr || gain < quietest_gain) {
                quietest = &loop;
                quietest_gain = gain;
            }
        }
        if (voices_of_kind >= loopCap(source->kind)) {
            std::size_t const waiting_of_kind = ++waiting[source->kind];
            if (quietest != nullptr && releasing_of_kind < waiting_of_kind) {
                for (auto const& [key, loop] : m_loops) {
                    if (&loop == quietest) released_now.insert(key);
                }
                releaseLoop(quietest);
            }
            continue;
        }
        Loop loop{*source, std::nullopt,
                  std::make_unique<LoopVoice>(source->kind, m_sample_rate, source->weapon)};
        loop.voice->attack();
        loop.voice->setCarveWork(source->carve_work);
        loop.voice->setSpinLevels(source->spin_levels);
        m_loops.emplace(LoopKey{source->source_id, source->kind, source->weapon}, std::move(loop));
    }
    m_newcomer_waiting = !waiting.empty();
}

std::shared_ptr<std::vector<float> const> SoundMixer::cuePcm(SoundEvent const& event) {
    int const step =
        static_cast<int>(std::lround(std::clamp(event.intensity, 0.0, 1.0) * k_intensity_steps));
    CueKey const key{event.kind, event.origin, event.weapon, step};
    if (auto const found = m_cache.find(key); found != m_cache.end()) return found->second;
    if (m_cache.size() >= k_max_cached_cues) m_cache.clear();
    SoundEvent quantized = event;
    quantized.intensity = static_cast<double>(step) / k_intensity_steps;
    auto pcm = std::make_shared<std::vector<float> const>(
        renderRecipe(cueRecipe(quantized), m_sample_rate));
    m_cache.emplace(key, pcm);
    return pcm;
}

void SoundMixer::setKindVolumes(SoundKindVolumes volumes) { m_kind_volumes = volumes; }

namespace {

float kindVolume(SoundKindVolumes const& volumes, SoundKind kind) {
    switch (kind) {
        case SoundKind::k_hit_local:
            return volumes.hit_local;
        case SoundKind::k_hit_confirmed:
        case SoundKind::k_hit_midair:
        case SoundKind::k_hit_blocked:
        case SoundKind::k_kill:
            return volumes.hit_confirmed;
        case SoundKind::k_hurt:
            return volumes.hurt;
        case SoundKind::k_voice_line:
            return volumes.voice_line;
        default:
            return 1.0F;
    }
}

}  // namespace

void SoundMixer::push(SoundEvent const& event) {
    if (event.tape_epoch_ns < m_epoch_ns) return;
    if (event.tape_epoch_ns > m_epoch_ns) adoptEpoch(event.tape_epoch_ns);
    std::shared_ptr<std::vector<float> const> pcm;
    if (event.kind == SoundKind::k_voice_line) {
        if (event.voice_bank >= k_voice_bank_count) return;
        auto const& bank = m_voice_clips[event.voice_bank];
        pcm = bank[voiceLineClip(event.voice_line)];
        if (pcm == nullptr) return;
        VoiceClipSequence const sequence =
            voiceCallClips(VoiceCall{.line = event.voice_line,
                                     .direction = event.voice_direction,
                                     .direction2 = event.voice_direction2,
                                     .time_step = event.voice_time_step});
        auto const clips = std::span(sequence.clips).first(sequence.size);
        bool const composed =
            sequence.size > 1 &&
            std::ranges::all_of(clips, [&bank](std::size_t clip) { return bank[clip] != nullptr; });
        if (composed) {
            std::vector<float> joined;
            for (std::size_t const clip : clips) {
                joined.insert(joined.end(), bank[clip]->begin(), bank[clip]->end());
            }
            pcm = std::make_shared<std::vector<float> const>(std::move(joined));
        }
    }
    bool const positional = isPositional(event, m_listener.agent_id);
    double const audible_gain =
        positional ? spatialize(m_listener, event.source_position, nearRadiusMm(event.kind)).gain
                   : 1.0;
    std::int64_t const started_ns = std::max(event.play_at_ns, m_cursor_ns);
    OneShotCandidate const incoming{voiceClass(event.kind), audible_gain, event.source_id,
                                    event.kind, started_ns};
    std::vector<OneShotCandidate> active;
    std::vector<std::size_t> index_of;
    for (std::size_t i = 0; i < m_one_shots.size(); ++i) {
        OneShot const& one_shot = m_one_shots[i];
        if (one_shot.voice->finished() || one_shot.voice->stopping()) continue;
        active.push_back(OneShotCandidate{voiceClass(one_shot.event.kind), one_shot.audible_gain,
                                          one_shot.event.source_id, one_shot.event.kind,
                                          one_shot.started_ns});
        index_of.push_back(i);
    }
    Admission const admission = admitOneShot(active, incoming);
    if (admission.kind == AdmissionKind::k_drop) return;
    // ISSUE 26-12-22-23 The fourth blast of one owner silences the oldest, even the nearest
    if (admission.kind == AdmissionKind::k_steal) {
        OneShot& victim = m_one_shots[index_of[admission.victim]];
        victim.voice->stop(victim.begun ? k_steal_fade_ms : 0.0);
    }
    OneShot one_shot;
    one_shot.event = event;
    one_shot.positional = positional;
    one_shot.audible_gain = audible_gain;
    one_shot.play_at_ns = event.play_at_ns;
    one_shot.started_ns = started_ns;
    one_shot.voice = std::make_unique<OneShotVoice>(pcm != nullptr ? pcm : cuePcm(event),
                                                    m_sample_rate, event.reversed);
    m_one_shots.push_back(std::move(one_shot));
}

std::vector<float> SoundMixer::renderChunk(std::int64_t now_ns, int samples) {
    samples = std::max(samples, 0);
    if (!m_started || m_cursor_ns < now_ns) {
        m_cursor_ns = now_ns;
        m_started = true;
    }
    std::vector<float> out(static_cast<std::size_t>(samples) * 2, 0.0F);
    double const speed = tapeSpeed(m_tape.rate);
    std::vector<float> scratch;
    for (OneShot& one_shot : m_one_shots) {
        if (one_shot.voice->finished()) continue;
        if (!one_shot.anchored) {
            one_shot.play_at_ns = std::max(one_shot.play_at_ns, m_cursor_ns);
            one_shot.anchored = true;
        }
        std::int64_t const offset =
            (one_shot.play_at_ns - m_cursor_ns) * m_sample_rate / k_ns_per_s;
        if (offset >= samples) continue;
        one_shot.begun = true;
        int const start = static_cast<int>(std::max<std::int64_t>(0, offset));
        if (one_shot.positional && one_shot.event.kind == SoundKind::k_voice_line) {
            followSource(&one_shot.event);
        }
        if (one_shot.positional) {
            one_shot.voice->setPlacement(stereoGainFrom(spatialize(
                m_listener, one_shot.event.source_position, nearRadiusMm(one_shot.event.kind))));
            one_shot.voice->setPitch(dopplerFactor(m_listener, one_shot.event.source_position,
                                                   one_shot.event.source_velocity));
        } else {
            one_shot.voice->setPlacement(StereoGain{});
            one_shot.voice->setPitch(1.0);
        }
        int const count = samples - start;
        scratch.assign(static_cast<std::size_t>(count) * 2, 0.0F);
        one_shot.voice->render(&scratch, count, speed);
        float const own_fire_gain = !one_shot.positional && one_shot.event.kind == SoundKind::k_fire
                                        ? k_own_fire_gain
                                        : 1.0F;
        float const kind_volume = kindVolume(m_kind_volumes, one_shot.event.kind) * own_fire_gain;
        for (std::size_t i = 0; i < scratch.size(); ++i) {
            scratch[i] *= kind_volume;
            out[static_cast<std::size_t>(start) * 2 + i] += scratch[i];
        }
    }
    std::erase_if(m_one_shots, [](OneShot const& one_shot) { return one_shot.voice->finished(); });

    std::int64_t const chunk_ns = static_cast<std::int64_t>(samples) * k_ns_per_s / m_sample_rate;
    std::int64_t const elapsed_ns = m_cursor_ns - m_scene_stamp_ns;
    for (auto& [key, loop] : m_loops) {
        LoopSource const& source = loop.source;
        if (isOwnLoop(source, m_listener)) {
            double const pan =
                source.kind == LoopKind::k_jet ? ownJetPan(m_listener, source.thrust_dir) : 0.0;
            loop.voice->setPlacement(stereoGainFrom(Spatialization{1.0, pan}));
            loop.voice->setPitchFactor(std::abs(speed));
            loop.voice->render(&out, samples);
            continue;
        }
        if (source.kind == LoopKind::k_beam_hum) {
            Spatialization placement = spatialize(
                m_listener,
                closestPointOnSegment(m_listener.position, source.position, source.path_end));
            placement.gain = beamHumAudibleGain(source, m_listener);
            loop.voice->setPlacement(stereoGainFrom(placement));
            loop.voice->setPitchFactor(std::abs(speed));
            loop.voice->render(&out, samples);
            continue;
        }
        SoundVec3 const position =
            extrapolatePosition(source.position, source.velocity, m_tape.rate, elapsed_ns);
        Spatialization placement = spatialize(m_listener, position);
        if (source.kind == LoopKind::k_flyby) {
            SoundVec3 const ahead = extrapolatePosition(source.position, source.velocity,
                                                        m_tape.rate, elapsed_ns + chunk_ns);
            placement.gain = flybyGain(closestApproachMm(m_listener.position, position, ahead));
        }
        loop.voice->setPlacement(stereoGainFrom(placement));
        loop.voice->setPitchFactor(std::abs(speed) *
                                   dopplerFactor(m_listener, position, source.velocity));
        loop.voice->render(&out, samples);
    }
    std::erase_if(m_loops, [](auto const& entry) { return entry.second.voice->finished(); });

    for (float& v : out) v = std::clamp(v, -1.0F, 1.0F);
    m_cursor_ns += chunk_ns;
    return out;
}

void SoundMixer::followSource(SoundEvent* event) const {
    auto const pose = std::ranges::find_if(m_scene_agents, [event](SourcePose const& candidate) {
        return event->source_id && candidate.source_id == *event->source_id;
    });
    if (pose == m_scene_agents.end()) return;
    event->source_position = extrapolatePosition(pose->position, pose->velocity, m_tape.rate,
                                                 m_cursor_ns - m_scene_stamp_ns);
    event->source_velocity = pose->velocity;
}

std::int64_t SoundMixer::cursorNs() const { return m_cursor_ns; }

std::int64_t SoundMixer::epochNs() const { return m_epoch_ns; }

std::vector<OneShotVoiceInfo> SoundMixer::oneShotVoices() const {
    std::vector<OneShotVoiceInfo> out;
    for (OneShot const& one_shot : m_one_shots) {
        if (one_shot.voice->finished() || one_shot.voice->stopping()) continue;
        out.push_back(
            OneShotVoiceInfo{one_shot.event.kind, one_shot.event.source_id, one_shot.audible_gain});
    }
    return out;
}

std::vector<LoopVoiceInfo> SoundMixer::loopVoices() const {
    std::vector<LoopVoiceInfo> out;
    for (auto const& [key, loop] : m_loops) {
        if (loop.voice->finished()) continue;
        out.push_back(LoopVoiceInfo{loop.source.source_id,
                                    loop.source.kind,
                                    loop.voice->releasing(),
                                    {loop.voice->spinLevel(0), loop.voice->spinLevel(1)}});
    }
    return out;
}

void applySoundPoll(SoundMixer* mixer, std::vector<SoundEvent> const& events,
                    ListenerPose const& listener, SoundScene const* scene,
                    SoundKindVolumes volumes) {
    mixer->setListener(listener);
    if (scene != nullptr) mixer->setScene(*scene);
    mixer->setKindVolumes(volumes);
    for (SoundEvent const& event : events) mixer->push(event);
}

}  // namespace unbound
