/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "tools/cue_board/board.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdio>
#include <string_view>
#include <utility>

#include "src/unbound/audio/sound_cues.hpp"
#include "src/unbound/audio/sound_types.hpp"
#include "src/unbound/audio/spatial.hpp"
#include "src/unbound/audio/synth.hpp"
#include "src/unbound/audio/voice.hpp"
#include "unbound/common/extension.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/explosion.hpp"
#include "unbound/common/weapon/spinup.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/common/weapon/weapons.hpp"

namespace unbound::cue_board {
namespace {

using weapon::WeaponType;

constexpr int k_piece_frames = k_board_sample_rate / 100;
constexpr int k_burst_shots = 4;
constexpr std::int64_t k_min_burst_spacing_ns = 100'000'000;

int frameCount(std::vector<float> const& interleaved) {
    return static_cast<int>(interleaved.size() / 2);
}

std::vector<float> toStereo(std::vector<float> const& mono) {
    std::vector<float> stereo;
    stereo.reserve(mono.size() * 2);
    for (float const v : mono) {
        stereo.push_back(v);
        stereo.push_back(v);
    }
    return stereo;
}

std::vector<float> renderEvent(SoundEvent const& event) {
    return renderRecipe(cueRecipe(event), k_board_sample_rate);
}

std::string originName(SoundOrigin origin) {
    return origin == SoundOrigin::k_local ? "local" : "remote";
}

SoundEvent weaponEvent(SoundKind kind, SoundOrigin origin, WeaponType w) {
    SoundEvent event;
    event.kind = kind;
    event.origin = origin;
    event.weapon = w;
    event.intensity = 1.0;
    return event;
}

std::int64_t framesOfNs(std::int64_t ns) { return ns * k_board_sample_rate / 1'000'000'000; }

std::int64_t cooldownNs(WeaponType w) { return toNanos(weapon::describe(w).cooldown); }

std::int64_t spinupNs(WeaponType w) { return toNanos(extension<weapon::Spinup>(w)->time); }

void addInto(std::vector<float>* out, std::vector<float> const& mono, std::int64_t start_frame) {
    for (std::size_t i = 0; i < mono.size(); ++i) {
        auto const at = static_cast<std::size_t>(start_frame) + i;
        if (at >= out->size()) break;
        (*out)[at] += mono[i];
    }
}

std::vector<float> burstOfFire(WeaponType w) {
    std::vector<float> const cue =
        renderEvent(weaponEvent(SoundKind::k_fire, SoundOrigin::k_local, w));
    std::int64_t const spacing = framesOfNs(std::max(cooldownNs(w), k_min_burst_spacing_ns));
    std::int64_t const last_start = (k_burst_shots - 1) * spacing;
    std::vector<float> mono(static_cast<std::size_t>(last_start) + cue.size(), 0.0F);
    for (int k = 0; k < k_burst_shots; ++k) addInto(&mono, cue, k * spacing);
    return toStereo(mono);
}

double spinLevelAt(std::int64_t t_ms, std::int64_t spinup_ms) {
    constexpr std::int64_t k_lead_ms = 500;
    constexpr std::int64_t k_hold_ms = 2000;
    if (t_ms < k_lead_ms) return 0.0;
    if (t_ms < k_lead_ms + spinup_ms) {
        return static_cast<double>(t_ms - k_lead_ms) / static_cast<double>(spinup_ms);
    }
    if (t_ms < k_lead_ms + spinup_ms + k_hold_ms) return 1.0;
    if (t_ms < k_lead_ms + 2 * spinup_ms + k_hold_ms) {
        return 1.0 - static_cast<double>(t_ms - k_lead_ms - spinup_ms - k_hold_ms) /
                         static_cast<double>(spinup_ms);
    }
    return 0.0;
}

void addSheet(std::string const& sheet_name, std::vector<BoardFile const*> const& entries,
              std::vector<BoardFile>* files, std::vector<SheetEntry>* index) {
    std::int64_t const gap = static_cast<std::int64_t>(k_sheet_gap_ms) * k_board_sample_rate / 1000;
    BoardFile sheet{.name = sheet_name, .interleaved = {}};
    std::int64_t frame = 0;
    for (BoardFile const* entry : entries) {
        index->push_back({.sheet = sheet_name, .start_sample = frame, .entry = entry->name});
        sheet.interleaved.insert(sheet.interleaved.end(), entry->interleaved.begin(),
                                 entry->interleaved.end());
        sheet.interleaved.insert(sheet.interleaved.end(), static_cast<std::size_t>(gap) * 2, 0.0F);
        frame += frameCount(entry->interleaved) + gap;
    }
    files->push_back(std::move(sheet));
}

struct CueKind {
    SoundKind kind;
    std::string_view name;
};

constexpr std::array k_cue_kinds = std::to_array<CueKind>({
    {SoundKind::k_melee_swing, "melee_swing"},
    {SoundKind::k_mine_armed, "mine_armed"},
    {SoundKind::k_mine_alert, "mine_alert"},
    {SoundKind::k_hit_local, "hit_local"},
    {SoundKind::k_hit_confirmed, "hit_confirmed"},
    {SoundKind::k_hit_midair, "hit_midair"},
    {SoundKind::k_flag_grab, "flag_grab"},
    {SoundKind::k_flag_drop, "flag_drop"},
    {SoundKind::k_flag_capture, "flag_capture"},
    {SoundKind::k_death, "death"},
    {SoundKind::k_kill, "kill"},
    {SoundKind::k_buckler_block, "buckler_block"},
    {SoundKind::k_hit_blocked, "hit_blocked"},
    {SoundKind::k_flag_alarm, "flag_alarm"},
});

constexpr std::array k_bounce_weapons = std::to_array<WeaponType>({
    WeaponType::k_grenade_impact_explosive,
    WeaponType::k_mine_explosive,
    WeaponType::k_ball_launcher,
    WeaponType::k_flag_throw,
    WeaponType::k_disc_launcher_s,
});

constexpr std::array k_burst_weapons = std::to_array<WeaponType>({
    WeaponType::k_pistol,
    WeaponType::k_revolver,
    WeaponType::k_shotgun,
    WeaponType::k_thumper,
    WeaponType::k_impaler_xs,
    WeaponType::k_imploder_xs,
    WeaponType::k_disc_launcher_s,
    WeaponType::k_disc_launcher_m,
    WeaponType::k_disc_launcher_l,
    WeaponType::k_shuriken_launcher_s,
    WeaponType::k_shuriken_launcher_m,
    WeaponType::k_shuriken_launcher_l,
    WeaponType::k_impaler_s,
    WeaponType::k_impaler_m,
    WeaponType::k_impaler_l,
    WeaponType::k_imploder_s,
    WeaponType::k_imploder_m,
    WeaponType::k_imploder_l,
    WeaponType::k_grenade_launcher_s,
    WeaponType::k_grenade_launcher_m,
    WeaponType::k_grenade_launcher_l,
    WeaponType::k_mortar,
    WeaponType::k_boom_blaster,
    WeaponType::k_railgun,
});

constexpr std::array k_chainguns = std::to_array<WeaponType>({
    WeaponType::k_chaingun_s,
    WeaponType::k_chaingun_m,
    WeaponType::k_chaingun_l,
});

constexpr std::array k_origins = std::to_array<SoundOrigin>({
    SoundOrigin::k_local,
    SoundOrigin::k_remote,
});

}  // namespace

std::vector<float> spinPass(WeaponType weapon, bool with_fire) {
    std::int64_t const spinup_ms = spinupNs(weapon) / 1'000'000;
    std::int64_t const total_ms = 3000 + 2 * spinup_ms;
    std::int64_t const pieces = (total_ms + 9) / 10;
    std::vector<float> out(static_cast<std::size_t>(pieces) * k_piece_frames * 2, 0.0F);

    LoopVoice voice(LoopKind::k_spin, k_board_sample_rate, weapon);
    voice.setPlacement({1.0F, 1.0F});
    voice.setPitchFactor(1.0);
    std::vector<float> piece(static_cast<std::size_t>(k_piece_frames) * 2);
    for (std::int64_t p = 0; p < pieces; ++p) {
        double const level = spinLevelAt(p * 10, spinup_ms);
        voice.setSpinLevels({level, level});
        std::fill(piece.begin(), piece.end(), 0.0F);
        voice.render(&piece, k_piece_frames);
        std::copy(piece.begin(), piece.end(), out.begin() + p * k_piece_frames * 2);
    }

    if (with_fire) {
        std::vector<float> const cue =
            renderEvent(weaponEvent(SoundKind::k_fire, SoundOrigin::k_local, weapon));
        std::int64_t const cooldown = cooldownNs(weapon);
        std::int64_t const end_ns = 2'500'000'000 + spinupNs(weapon);
        for (std::int64_t t = 500'000'000 + spinupNs(weapon); t < end_ns; t += cooldown) {
            std::int64_t const start = framesOfNs(t);
            for (std::size_t i = 0; i < cue.size(); ++i) {
                auto const at = (static_cast<std::size_t>(start) + i) * 2;
                if (at + 1 >= out.size()) break;
                out[at] += cue[i];
                out[at + 1] += cue[i];
            }
        }
    }
    return out;
}

std::string indexText(std::vector<SheetEntry> const& index) {
    std::string text;
    for (SheetEntry const& e : index) {
        std::array<char, 32> seconds{};
        std::snprintf(seconds.data(), seconds.size(), "%.3f",
                      static_cast<double>(e.start_sample) / k_board_sample_rate);
        text += e.sheet + '\t' + seconds.data() + '\t' + e.entry + '\n';
    }
    return text;
}

void buildCueBoard(std::function<void(BoardFile const&)> const& sink,
                   std::vector<SheetEntry>* index) {
    std::vector<BoardFile> files;
    auto const add = [&files](std::string name, SoundEvent const& event) {
        files.push_back({.name = std::move(name), .interleaved = toStereo(renderEvent(event))});
    };

    auto const first_weapon = static_cast<int>(WeaponType::k_sword);
    auto const last_weapon = static_cast<int>(WeaponType::k_flag_throw);

    for (int i = first_weapon; i <= last_weapon; ++i) {
        auto const w = static_cast<WeaponType>(i);
        for (SoundOrigin const origin : k_origins) {
            add("fire_" + std::string(weapon::name(w)) + "_" + originName(origin) + ".wav",
                weaponEvent(SoundKind::k_fire, origin, w));
        }
    }
    for (int i = first_weapon; i <= last_weapon; ++i) {
        auto const w = static_cast<WeaponType>(i);
        if (!hasExtension<weapon::Explosion>(w)) continue;
        for (SoundOrigin const origin : k_origins) {
            add("explosion_" + std::string(weapon::name(w)) + "_" + originName(origin) + ".wav",
                weaponEvent(SoundKind::k_explosion, origin, w));
        }
    }
    std::size_t const bounce_begin = files.size();
    for (WeaponType const w : k_bounce_weapons) {
        for (SoundOrigin const origin : k_origins) {
            add("bounce_" + std::string(weapon::name(w)) + "_" + originName(origin) + ".wav",
                weaponEvent(SoundKind::k_bounce, origin, w));
        }
    }
    std::size_t const cue_begin = files.size();
    for (CueKind const& cue : k_cue_kinds) {
        add("cue_" + std::string(cue.name) + ".wav",
            weaponEvent(cue.kind, SoundOrigin::k_local, WeaponType::k_none));
    }
    constexpr std::array k_levels =
        std::to_array<std::pair<double, std::string_view>>({{0.0, "0"}, {0.5, "50"}, {1.0, "100"}});
    for (auto const& [intensity, label] : k_levels) {
        SoundEvent event = weaponEvent(SoundKind::k_hurt, SoundOrigin::k_local, WeaponType::k_none);
        event.intensity = intensity;
        add("cue_hurt_" + std::string(label) + ".wav", event);
    }
    for (auto const& [intensity, label] : k_levels) {
        SoundEvent event =
            weaponEvent(SoundKind::k_crash, SoundOrigin::k_local, WeaponType::k_none);
        event.intensity = intensity;
        add("cue_crash_" + std::string(label) + ".wav", event);
    }
    std::size_t const cue_end = files.size();

    for (WeaponType const w : k_chainguns) {
        std::string const slug(weapon::name(w));
        files.push_back({.name = "spin_" + slug + ".wav", .interleaved = spinPass(w, false)});
        files.push_back({.name = "burst_" + slug + ".wav", .interleaved = spinPass(w, true)});
    }
    for (WeaponType const w : k_burst_weapons) {
        files.push_back({.name = "burst_" + std::string(weapon::name(w)) + ".wav",
                         .interleaved = burstOfFire(w)});
    }

    std::vector<BoardFile> sheets;
    for (std::string_view const prefix : {"fire_", "explosion_"}) {
        for (SoundOrigin const origin : k_origins) {
            std::string const suffix = "_" + originName(origin) + ".wav";
            std::vector<BoardFile const*> entries;
            for (std::size_t i = 0; i < bounce_begin; ++i) {
                std::string const& name = files[i].name;
                if (name.starts_with(prefix) && name.ends_with(suffix))
                    entries.push_back(&files[i]);
            }
            addSheet("sheet_" + std::string(prefix.substr(0, prefix.size() - 1)) + suffix, entries,
                     &sheets, index);
        }
    }
    std::vector<BoardFile const*> cues;
    for (std::size_t i = bounce_begin; i < cue_begin; i += 2) cues.push_back(&files[i]);
    for (std::size_t i = cue_begin; i < cue_end; ++i) cues.push_back(&files[i]);
    addSheet("sheet_cues.wav", cues, &sheets, index);

    for (BoardFile const& f : files) sink(f);
    for (BoardFile const& f : sheets) sink(f);
}

}  // namespace unbound::cue_board
