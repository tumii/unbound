/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include "unbound/common/weapon/weapon_type.hpp"

namespace unbound::cue_board {

/// \brief The sample rate of every board file (Hz).
inline constexpr int k_board_sample_rate = 48'000;
/// \brief The silence after each entry of a listening sheet (ms).
inline constexpr int k_sheet_gap_ms = 400;

/// \brief One board file: its file name (with ".wav") and its interleaved stereo samples.
struct BoardFile {
    std::string name;
    std::vector<float> interleaved;
};

/// \brief Where an entry starts in a listening sheet.
struct SheetEntry {
    std::string sheet;              ///< the sheet's file name
    std::int64_t start_sample = 0;  ///< frame index of the entry's first sample in the sheet
    std::string entry;              ///< the entry's own file name
};

/// \brief Renders the whole board (fire, explosion, bounce, cue, spin and burst files, then the
///   sheets) and calls `sink` once per file, in that order; appends one SheetEntry per sheet
///   entry to `index`.
/// \detail Files, with `<w>` the weapon's name and `<o>` `local` or `remote`:
///   - `fire_<w>_<o>.wav` for every weapon from k_sword to k_flag_throw;
///   - `explosion_<w>_<o>.wav` for every weapon with an explosion row;
///   - `bounce_<w>_<o>.wav` (intensity 1) for k_grenade_impact_explosive, k_mine_explosive,
///   k_ball_launcher, k_flag_throw and k_disc_launcher_s;
///   - `cue_<kind>.wav` for k_melee_swing (local), k_mine_armed, k_mine_alert, k_hit_local,
///   k_hit_confirmed, k_hit_midair, k_flag_grab, k_flag_drop, k_flag_capture, k_death, k_kill,
///   k_buckler_block, k_hit_blocked, k_flag_alarm (weapon k_none, intensity 1), and
///   `cue_hurt_<i>.wav`, `cue_crash_<i>.wav` for intensity 0, 0.5, 1 with `<i>` 0, 50, 100;
///   - `spin_<w>.wav` and `burst_<w>.wav` for each chaingun (spinPass without and with fire);
///   - `burst_<w>.wav` for the other guns (k_pistol, k_revolver, k_shotgun, k_thumper,
///   k_impaler_xs, k_imploder_xs, the disc, shuriken, impaler, imploder and grenade-launcher
///   families, k_mortar, k_boom_blaster, k_railgun): four local fire cues, the k-th starting
///   k * max(cooldown, 100 ms) in frames (rounded down) after the first, summed;
///   - sheets `sheet_fire_<o>.wav` (the fire files of the origin, enum order),
///   `sheet_explosion_<o>.wav` (the explosion files of the origin, enum order) and
///   `sheet_cues.wav` (the local bounce files, then the cue files in the order above).
///   Every file name is unique and ends in ".wav". Every file holds an even, non-zero number of
///   values, left equal to right per frame. A fire, explosion, bounce or cue file is
///   renderRecipe(cueRecipe(event), k_board_sample_rate) of its event with every sample written to
///   both channels, nothing else. A sheet is its entries' samples in order, each followed by
///   k_sheet_gap_ms of zeros (k_sheet_gap_ms * k_board_sample_rate / 1000 frames); an entry's
///   start_sample is the sum of the frame counts and gaps before it. Deterministic: two calls give
///   equal files.
/// \pre index is non-null.
void buildCueBoard(std::function<void(BoardFile const&)> const& sink,
                   std::vector<SheetEntry>* index);

/// \brief The spin loop of chaingun `weapon` through one hold of the trigger, and with
///   `with_fire` its local fire cues on top.
/// \detail Interleaved stereo at k_board_sample_rate, left equal to right; a LoopVoice (k_spin) at
///   placement {1, 1} and pitch 1, rendered in 10 ms pieces whose rotor targets are both set to
///   the level at the piece's start time t: 0 for t < 0.5 s, then rising linearly to 1 over the
///   weapon's spin-up time T, 1 for 2 s, falling linearly to 0 over T, 0 for a 0.5 s tail. Length
///   3 s + 2T, rounded up to whole 10 ms pieces. The first 0.5 s is silent (all zeros) without
///   fire. While the level is 1 the file is not silent. With fire, the first local fire cue starts
///   at 0.5 s + T and the next ones every describe(weapon).cooldown while the level is 1 (start
///   time < 2.5 s + T); a cue running past the end is cut.
/// \pre spinRotorCount(weapon) > 0.
[[nodiscard]] std::vector<float> spinPass(weapon::WeaponType weapon, bool with_fire);

/// \brief INDEX.txt: one line per entry, "<sheet>\t<seconds>\t<entry>\n" with seconds =
///   start_sample / k_board_sample_rate printed with exactly three decimals; empty for no entries.
[[nodiscard]] std::string indexText(std::vector<SheetEntry> const& index);

}  // namespace unbound::cue_board
