/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/audio/sound_cues.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/audio/synth.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/damage.hpp"

namespace unbound {
namespace {

using weapon::WeaponType;

constexpr std::array k_all_kinds{
    SoundKind::k_fire,         SoundKind::k_explosion,     SoundKind::k_melee_swing,
    SoundKind::k_mine_armed,   SoundKind::k_mine_alert,    SoundKind::k_bounce,
    SoundKind::k_hit_local,    SoundKind::k_hit_confirmed, SoundKind::k_hurt,
    SoundKind::k_crash,        SoundKind::k_flag_grab,     SoundKind::k_flag_drop,
    SoundKind::k_flag_capture, SoundKind::k_hit_midair,    SoundKind::k_death,
    SoundKind::k_kill,         SoundKind::k_buckler_block, SoundKind::k_hit_blocked,
    SoundKind::k_flag_alarm,
};

std::vector<WeaponType> allWeapons() {
    std::vector<WeaponType> out;
    for (int i = 0; i < static_cast<int>(WeaponType::k_count); ++i) {
        out.push_back(static_cast<WeaponType>(i));
    }
    return out;
}

SoundEvent cue(SoundKind kind, WeaponType w = WeaponType::k_none,
               SoundOrigin origin = SoundOrigin::k_local, double intensity = 1.0) {
    return SoundEvent{.kind = kind, .origin = origin, .weapon = w, .intensity = intensity};
}

// The k_fire family of `w`, as cueRecipe's Doxygen partitions the weapons.
int fireFamily(WeaponType w) {
    switch (w) {
        case WeaponType::k_pistol:
            return 1;
        case WeaponType::k_revolver:
            return 18;
        case WeaponType::k_shotgun:
            return 2;
        case WeaponType::k_thumper:
            return 3;
        case WeaponType::k_ball_launcher:
            return 4;
        case WeaponType::k_chaingun_s:
        case WeaponType::k_chaingun_m:
        case WeaponType::k_chaingun_l:
            return 5;
        case WeaponType::k_disc_launcher_s:
        case WeaponType::k_disc_launcher_m:
        case WeaponType::k_disc_launcher_l:
            return 6;
        case WeaponType::k_shuriken_launcher_s:
        case WeaponType::k_shuriken_launcher_m:
        case WeaponType::k_shuriken_launcher_l:
            return 7;
        case WeaponType::k_impaler_xs:
        case WeaponType::k_impaler_s:
        case WeaponType::k_impaler_m:
        case WeaponType::k_impaler_l:
            return 8;
        case WeaponType::k_imploder_xs:
        case WeaponType::k_imploder_s:
        case WeaponType::k_imploder_m:
        case WeaponType::k_imploder_l:
            return 9;
        case WeaponType::k_grenade_launcher_s:
        case WeaponType::k_grenade_launcher_m:
        case WeaponType::k_grenade_launcher_l:
            return 10;
        case WeaponType::k_mortar:
            return 11;
        case WeaponType::k_boom_blaster:
            return 17;
        case WeaponType::k_railgun:
            return 12;
        case WeaponType::k_grapple:
            return 13;
        case WeaponType::k_marker:
            return 14;
        case WeaponType::k_protector:
            return 15;
        case WeaponType::k_none:
        case WeaponType::k_sword:
        case WeaponType::k_shock_baton:
        case WeaponType::k_speed_lance:
        case WeaponType::k_buckler:
            return 0;
        default:
            return 16;
    }
}

TEST(CueRecipeTest, EveryCueIsWellFormed) {
    for (SoundKind const kind : k_all_kinds) {
        for (WeaponType const w : allWeapons()) {
            for (SoundOrigin const origin : {SoundOrigin::k_local, SoundOrigin::k_remote}) {
                for (double const intensity : {-1.0, 0.0, 0.5, 1.0, 2.0}) {
                    SoundEvent const e = cue(kind, w, origin, intensity);
                    SynthRecipe const r = cueRecipe(e);
                    EXPECT_GE(r.layers.size(), 1u);
                    EXPECT_LE(r.layers.size(), k_max_synth_layers);
                    std::int64_t const d = cueDurationNs(e);
                    EXPECT_GT(d, 0);
                    EXPECT_LE(d, k_max_cue_duration_ns);
                    EXPECT_EQ(d, recipeDurationNs(r));
                }
            }
        }
    }
}

TEST(CueRecipeTest, FireRecipesDifferAcrossFamilies) {
    for (WeaponType const a : allWeapons()) {
        for (WeaponType const b : allWeapons()) {
            if (fireFamily(a) == fireFamily(b)) continue;
            EXPECT_NE(cueRecipe(cue(SoundKind::k_fire, a)), cueRecipe(cue(SoundKind::k_fire, b)))
                << static_cast<int>(a) << " vs " << static_cast<int>(b);
        }
    }
}

// The heavy pistol's fire recipe differs from every other weapon's, the protector's included.
TEST(CueRecipeTest, RevolverFireDiffersFromEveryOtherWeapon) {
    for (SoundOrigin const origin : {SoundOrigin::k_local, SoundOrigin::k_remote}) {
        SynthRecipe const revolver =
            cueRecipe(cue(SoundKind::k_fire, WeaponType::k_revolver, origin));
        for (WeaponType const w : allWeapons()) {
            if (w == WeaponType::k_revolver) continue;
            EXPECT_NE(revolver, cueRecipe(cue(SoundKind::k_fire, w, origin)))
                << static_cast<int>(w) << " origin " << static_cast<int>(origin);
        }
    }
}

// The heavy pistol's recipe holds every pistol layer with its frequencies times
// k_heavy_bullet_pitch, plus at least one further layer; nominal_hz scales the same way. It
// sits strictly below the pistol for either origin.
TEST(CueRecipeTest, RevolverFireIsThePistolLoweredByTheHeavyFactorPlusALayer) {
    static_assert(k_heavy_bullet_pitch > 0.0 && k_heavy_bullet_pitch < 1.0);
    for (SoundOrigin const origin : {SoundOrigin::k_local, SoundOrigin::k_remote}) {
        EXPECT_LT(cueRecipe(cue(SoundKind::k_fire, WeaponType::k_revolver, origin)).nominal_hz,
                  cueRecipe(cue(SoundKind::k_fire, WeaponType::k_pistol, origin)).nominal_hz)
            << static_cast<int>(origin);
    }
    SynthRecipe const pistol = cueRecipe(cue(SoundKind::k_fire, WeaponType::k_pistol));
    SynthRecipe const revolver = cueRecipe(cue(SoundKind::k_fire, WeaponType::k_revolver));
    EXPECT_GT(revolver.layers.size(), pistol.layers.size());
    EXPECT_NEAR(revolver.nominal_hz, k_heavy_bullet_pitch * pistol.nominal_hz,
                1e-9 * pistol.nominal_hz);
    auto near = [](double a, double b) { return std::abs(a - b) <= 1e-9 * std::abs(b) + 1e-12; };
    for (SynthLayer const& layer : pistol.layers) {
        bool const found = std::ranges::any_of(revolver.layers, [&](SynthLayer const& r) {
            bool const freqs = near(r.start_hz, k_heavy_bullet_pitch * layer.start_hz) &&
                               near(r.end_hz, k_heavy_bullet_pitch * layer.end_hz) &&
                               near(r.filter_hz, k_heavy_bullet_pitch * layer.filter_hz);
            SynthLayer a = r;
            SynthLayer b = layer;
            a.start_hz = b.start_hz = a.end_hz = b.end_hz = a.filter_hz = b.filter_hz = 0.0;
            return freqs && a == b;
        });
        EXPECT_TRUE(found) << "pistol layer at " << layer.start_hz << " Hz";
    }
}

TEST(CueRecipeTest, SizedFamiliesFallInPitchFromSmallToLarge) {
    constexpr std::array<std::array<WeaponType, 3>, 6> k_sized{{
        {WeaponType::k_chaingun_s, WeaponType::k_chaingun_m, WeaponType::k_chaingun_l},
        {WeaponType::k_disc_launcher_s, WeaponType::k_disc_launcher_m,
         WeaponType::k_disc_launcher_l},
        {WeaponType::k_shuriken_launcher_s, WeaponType::k_shuriken_launcher_m,
         WeaponType::k_shuriken_launcher_l},
        {WeaponType::k_impaler_s, WeaponType::k_impaler_m, WeaponType::k_impaler_l},
        {WeaponType::k_imploder_s, WeaponType::k_imploder_m, WeaponType::k_imploder_l},
        {WeaponType::k_grenade_launcher_s, WeaponType::k_grenade_launcher_m,
         WeaponType::k_grenade_launcher_l},
    }};
    for (auto const& family : k_sized) {
        double const s = cueRecipe(cue(SoundKind::k_fire, family[0])).nominal_hz;
        double const m = cueRecipe(cue(SoundKind::k_fire, family[1])).nominal_hz;
        double const l = cueRecipe(cue(SoundKind::k_fire, family[2])).nominal_hz;
        EXPECT_GT(s, m) << static_cast<int>(family[0]);
        EXPECT_GT(m, l) << static_cast<int>(family[0]);
    }
}

TEST(CueRecipeTest, ChaingunFireFitsInsideItsCooldown) {
    for (WeaponType const w :
         {WeaponType::k_chaingun_s, WeaponType::k_chaingun_m, WeaponType::k_chaingun_l}) {
        double const cooldown_ns =
            static_cast<double>(weapon::describe(w).cooldown.numerical_value_in(ns));
        EXPECT_LE(static_cast<double>(cueDurationNs(cue(SoundKind::k_fire, w))), 0.6 * cooldown_ns)
            << static_cast<int>(w);
    }
}

TEST(CueRecipeTest, ChaingunFireOpensWithAFallingSineThump) {
    for (WeaponType const w :
         {WeaponType::k_chaingun_s, WeaponType::k_chaingun_m, WeaponType::k_chaingun_l}) {
        SynthRecipe const r = cueRecipe(cue(SoundKind::k_fire, w));
        ASSERT_GE(r.layers.size(), 1u) << static_cast<int>(w);
        EXPECT_EQ(r.layers[0].wave, Waveform::k_sine) << static_cast<int>(w);
        EXPECT_LT(r.layers[0].end_hz, r.layers[0].start_hz) << static_cast<int>(w);
    }
}

TEST(CueRecipeTest, ChaingunFireIsBelowThePistol) {
    double const pistol = cueRecipe(cue(SoundKind::k_fire, WeaponType::k_pistol)).nominal_hz;
    for (WeaponType const w :
         {WeaponType::k_chaingun_s, WeaponType::k_chaingun_m, WeaponType::k_chaingun_l}) {
        EXPECT_LT(cueRecipe(cue(SoundKind::k_fire, w)).nominal_hz, pistol) << static_cast<int>(w);
    }
}

TEST(CueRecipeTest, ExplosionPayloadsDiffer) {
    SynthRecipe const explosive =
        cueRecipe(cue(SoundKind::k_explosion, WeaponType::k_grenade_impact_explosive));
    SynthRecipe const impulse =
        cueRecipe(cue(SoundKind::k_explosion, WeaponType::k_grenade_impact_impulse));
    SynthRecipe const shock =
        cueRecipe(cue(SoundKind::k_explosion, WeaponType::k_grenade_impact_shock));
    ASSERT_EQ(weapon::payload(WeaponType::k_grenade_impact_explosive),
              weapon::PayloadType::k_explosive);
    ASSERT_EQ(weapon::payload(WeaponType::k_grenade_impact_impulse),
              weapon::PayloadType::k_impulse);
    ASSERT_EQ(weapon::payload(WeaponType::k_grenade_impact_shock), weapon::PayloadType::k_shock);
    EXPECT_NE(explosive, impulse);
    EXPECT_NE(explosive, shock);
    EXPECT_NE(impulse, shock);
}

TEST(CueRecipeTest, LargerBlastLoadIsLowerLongerLouderWithinAPayload) {
    using W = WeaponType;
    std::vector<WeaponType> const musical = {W::k_disc_launcher_s,
                                             W::k_disc_launcher_m,
                                             W::k_disc_launcher_l,
                                             W::k_grenade_launcher_s,
                                             W::k_grenade_launcher_m,
                                             W::k_grenade_launcher_l,
                                             W::k_thumper,
                                             W::k_imploder_xs,
                                             W::k_imploder_s,
                                             W::k_imploder_m,
                                             W::k_imploder_l,
                                             W::k_mortar,
                                             W::k_grenade_impact_explosive,
                                             W::k_grenade_bouncy_explosive,
                                             W::k_grenade_sticky_explosive,
                                             W::k_mine_explosive,
                                             W::k_ground_mine_explosive,
                                             W::k_grenade_impact_impulse,
                                             W::k_grenade_bouncy_impulse,
                                             W::k_grenade_sticky_impulse,
                                             W::k_mine_impulse,
                                             W::k_ground_mine_impulse,
                                             W::k_grenade_impact_shock,
                                             W::k_grenade_bouncy_shock,
                                             W::k_grenade_sticky_shock,
                                             W::k_mine_shock,
                                             W::k_ground_mine_shock};
    for (weapon::PayloadType const payload :
         {weapon::PayloadType::k_explosive, weapon::PayloadType::k_impulse,
          weapon::PayloadType::k_shock}) {
        std::vector<WeaponType> weapons;
        for (WeaponType const w : allWeapons()) {
            if (weapon::payload(w) != payload) continue;
            if (std::find(musical.begin(), musical.end(), w) != musical.end()) continue;
            weapons.push_back(w);
        }
        for (WeaponType const small : weapons) {
            for (WeaponType const large : weapons) {
                if (!(blastCentreHitpoints(small) < blastCentreHitpoints(large))) continue;
                SoundEvent const es = cue(SoundKind::k_explosion, small);
                SoundEvent const el = cue(SoundKind::k_explosion, large);
                EXPECT_LE(cueRecipe(el).nominal_hz, cueRecipe(es).nominal_hz);
                EXPECT_GE(cueDurationNs(el), cueDurationNs(es));
                EXPECT_GE(cueRecipe(el).gain, cueRecipe(es).gain);
            }
        }
    }
}

TEST(CueRecipeTest, MineAlertIsAFifthAboveArmed) {
    EXPECT_DOUBLE_EQ(cueRecipe(cue(SoundKind::k_mine_alert)).nominal_hz,
                     1.5 * cueRecipe(cue(SoundKind::k_mine_armed)).nominal_hz);
}

TEST(CueRecipeTest, BounceBodiesDiffer) {
    std::vector<std::pair<WeaponType, weapon::ProjectileType>> const bodies{
        {WeaponType::k_grenade_bouncy_explosive, weapon::ProjectileType::k_grenade},
        {WeaponType::k_mine_explosive, weapon::ProjectileType::k_mine},
        {WeaponType::k_ball_launcher, weapon::ProjectileType::k_ball},
        {WeaponType::k_flag_throw, weapon::ProjectileType::k_flag},
        {WeaponType::k_disc_launcher_m, weapon::ProjectileType::k_disc},
    };
    for (auto const& [w, projectile] : bodies) ASSERT_EQ(weapon::projectile(w), projectile);
    for (std::size_t i = 0; i < bodies.size(); ++i) {
        for (std::size_t j = i + 1; j < bodies.size(); ++j) {
            EXPECT_NE(cueRecipe(cue(SoundKind::k_bounce, bodies[i].first)),
                      cueRecipe(cue(SoundKind::k_bounce, bodies[j].first)))
                << i << " vs " << j;
        }
    }
}

TEST(CueRecipeTest, BounceGainRisesWithIntensity) {
    double previous = -1.0;
    for (double i = 0.0; i <= 1.0; i += 0.125) {
        double const g = cueRecipe(cue(SoundKind::k_bounce, WeaponType::k_grenade_bouncy_explosive,
                                       SoundOrigin::k_local, i))
                             .gain;
        EXPECT_GE(g, previous) << i;
        previous = g;
    }
}

TEST(CueRecipeTest, HitDuoIsFiveOctavesApartAndDiffers) {
    SynthRecipe const local = cueRecipe(cue(SoundKind::k_hit_local));
    SynthRecipe const confirmed = cueRecipe(cue(SoundKind::k_hit_confirmed));
    EXPECT_NE(local, confirmed);
    EXPECT_DOUBLE_EQ(confirmed.nominal_hz, 32.0 * local.nominal_hz);
}

TEST(CueRecipeTest, HitDuoLayersStayInTheirRegisters) {
    SynthRecipe const local = cueRecipe(cue(SoundKind::k_hit_local));
    for (SynthLayer const& layer : local.layers) {
        EXPECT_LE(layer.start_hz, 8.0 * local.nominal_hz);
        EXPECT_LE(layer.end_hz, 8.0 * local.nominal_hz);
    }
    SynthRecipe const confirmed = cueRecipe(cue(SoundKind::k_hit_confirmed));
    for (SynthLayer const& layer : confirmed.layers) {
        EXPECT_GE(layer.start_hz, confirmed.nominal_hz);
        EXPECT_GE(layer.end_hz, confirmed.nominal_hz);
    }
}

// The ka-tching's relations to the hit duo.
TEST(CueRecipeTest, HitMidairIsAFifthAboveTheConfirmationWithAKaAndALaterTching) {
    SynthRecipe const local = cueRecipe(cue(SoundKind::k_hit_local));
    SynthRecipe const confirmed = cueRecipe(cue(SoundKind::k_hit_confirmed));
    SynthRecipe const midair = cueRecipe(cue(SoundKind::k_hit_midair));
    EXPECT_NE(midair, local);
    EXPECT_NE(midair, confirmed);
    EXPECT_DOUBLE_EQ(midair.nominal_hz, 1.5 * confirmed.nominal_hz);
    bool ka = false;
    bool tching = false;
    for (SynthLayer const& layer : midair.layers) {
        ka = ka || layer.delay_ms == 0;
        tching = tching || layer.delay_ms > 0;
    }
    EXPECT_TRUE(ka);
    EXPECT_TRUE(tching);
    EXPECT_GT(recipeDurationNs(midair), recipeDurationNs(confirmed));
}

TEST(CueRecipeTest, HurtAndCrashDifferAndGrowWithSeverity) {
    for (double const i : {0.0, 0.25, 0.5, 0.75, 1.0}) {
        EXPECT_NE(cueRecipe(cue(SoundKind::k_hurt, WeaponType::k_none, SoundOrigin::k_local, i)),
                  cueRecipe(cue(SoundKind::k_crash, WeaponType::k_none, SoundOrigin::k_local, i)))
            << i;
    }
    for (SoundKind const kind : {SoundKind::k_hurt, SoundKind::k_crash}) {
        double previous_gain = -1.0;
        std::int64_t previous_duration = 0;
        for (double i = 0.0; i <= 1.0; i += 0.0625) {
            SoundEvent const e = cue(kind, WeaponType::k_none, SoundOrigin::k_local, i);
            EXPECT_GE(cueRecipe(e).gain, previous_gain) << i;
            EXPECT_GE(cueDurationNs(e), previous_duration) << i;
            previous_gain = cueRecipe(e).gain;
            previous_duration = cueDurationNs(e);
        }
    }
}

TEST(CueRecipeTest, IntensityIsClamped) {
    for (SoundKind const kind : {SoundKind::k_hurt, SoundKind::k_crash, SoundKind::k_bounce}) {
        WeaponType const w = WeaponType::k_grenade_bouncy_explosive;
        EXPECT_EQ(cueRecipe(cue(kind, w, SoundOrigin::k_local, -1.0)),
                  cueRecipe(cue(kind, w, SoundOrigin::k_local, 0.0)));
        EXPECT_EQ(cueRecipe(cue(kind, w, SoundOrigin::k_local, 2.0)),
                  cueRecipe(cue(kind, w, SoundOrigin::k_local, 1.0)));
    }
}

TEST(CueRecipeTest, FlagDropIsGrabWithItsSweepsReversed) {
    SynthRecipe swapped = cueRecipe(cue(SoundKind::k_flag_grab));
    for (SynthLayer& layer : swapped.layers) std::swap(layer.start_hz, layer.end_hz);
    EXPECT_EQ(cueRecipe(cue(SoundKind::k_flag_drop)), swapped);
}

TEST(CueRecipeTest, RemoteIsTheLocalRecipeDarkerAndQuieterForTheFourWorldKinds) {
    std::vector<SoundEvent> local_cues;
    for (WeaponType const w : allWeapons()) {
        local_cues.push_back(cue(SoundKind::k_fire, w));
        local_cues.push_back(cue(SoundKind::k_explosion, w));
        local_cues.push_back(cue(SoundKind::k_bounce, w));
    }
    local_cues.push_back(cue(SoundKind::k_melee_swing));
    std::array<bool, 4> classes{};  // filtered noise, unfiltered noise, filtered, unfiltered tonal
    for (SoundEvent const& local : local_cues) {
        for (SynthLayer const& layer : cueRecipe(local).layers) {
            bool const noise = layer.wave == Waveform::k_noise;
            bool const filtered = layer.filter != FilterKind::k_none;
            classes[(noise ? 0 : 2) + (filtered ? 0 : 1)] = true;
        }
        SoundEvent remote = local;
        remote.origin = SoundOrigin::k_remote;
        SynthRecipe const l = cueRecipe(local);
        SynthRecipe const r = cueRecipe(remote);
        std::string const where = std::to_string(static_cast<int>(local.kind)) + "/" +
                                  std::to_string(static_cast<int>(local.weapon));
        EXPECT_EQ(r.nominal_hz, l.nominal_hz) << where;
        EXPECT_NEAR(r.gain, 0.7 * l.gain, 1e-12) << where;
        ASSERT_EQ(r.layers.size(), l.layers.size()) << where;
        for (std::size_t i = 0; i < l.layers.size(); ++i) {
            SynthLayer expected = l.layers[i];
            bool const filtered = expected.filter != FilterKind::k_none;
            if (expected.wave == Waveform::k_noise) {
                if (filtered) {
                    expected.start_hz *= 0.5;
                    expected.end_hz *= 0.5;
                } else {
                    expected.filter = FilterKind::k_lowpass;
                    expected.start_hz = 4000.0;
                    expected.end_hz = 4000.0;
                }
            } else if (filtered) {
                expected.filter_hz *= 0.5;
                expected.filter_end_hz *= 0.5;
            } else {
                expected.filter = FilterKind::k_lowpass;
                expected.filter_hz = 2.0 * std::max(expected.start_hz, expected.end_hz);
                expected.filter_q = 0.707;
            }
            EXPECT_EQ(r.layers[i], expected) << where << " layer " << i;
        }
    }
    for (std::size_t c = 0; c < classes.size(); ++c) EXPECT_TRUE(classes[c]) << "class " << c;
}

// The remote clause names a carrier for each layer class.
TEST(CueRecipeTest, RemoteLayerClassesOccurInTheirNamedCues) {
    auto has = [](SynthRecipe const& r, auto pred) { return std::ranges::any_of(r.layers, pred); };
    EXPECT_TRUE(has(cueRecipe(cue(SoundKind::k_melee_swing)), [](SynthLayer const& l) {
        return l.wave == Waveform::k_noise && l.filter == FilterKind::k_none;
    }));
    for (WeaponType const w :
         {WeaponType::k_chaingun_s, WeaponType::k_chaingun_m, WeaponType::k_chaingun_l}) {
        SynthRecipe const r = cueRecipe(cue(SoundKind::k_fire, w));
        ASSERT_GE(r.layers.size(), 1u);
        EXPECT_EQ(r.layers[0].wave, Waveform::k_sine) << static_cast<int>(w);
        EXPECT_EQ(r.layers[0].filter, FilterKind::k_none) << static_cast<int>(w);
        EXPECT_TRUE(has(r,
                        [](SynthLayer const& l) {
                            return l.wave == Waveform::k_noise && l.filter != FilterKind::k_none;
                        }))
            << "click of " << static_cast<int>(w);
    }
    for (WeaponType const w : {WeaponType::k_disc_launcher_s, WeaponType::k_disc_launcher_m,
                               WeaponType::k_disc_launcher_l}) {
        SynthRecipe const r = cueRecipe(cue(SoundKind::k_fire, w));
        int plucks = 0;
        for (SynthLayer const& l : r.layers) {
            if (l.wave == Waveform::k_pluck) {
                ++plucks;
                EXPECT_NE(l.filter, FilterKind::k_none) << static_cast<int>(w);
            }
        }
        EXPECT_GE(plucks, 2) << "chord of " << static_cast<int>(w);
    }
    int blasting = 0;
    for (WeaponType const w : allWeapons()) {
        if (!(blastCentreHitpoints(w) > 0)) continue;
        ++blasting;
        EXPECT_TRUE(has(cueRecipe(cue(SoundKind::k_explosion, w)),
                        [](SynthLayer const& l) {
                            return l.wave == Waveform::k_noise && l.filter != FilterKind::k_none;
                        }))
            << "explosion of " << static_cast<int>(w);
    }
    EXPECT_GT(blasting, 0);
}

TEST(CueRecipeTest, OriginIsIgnoredForEveryNonWorldKindAndWeapon) {
    for (SoundKind const kind : k_all_kinds) {
        if (kind == SoundKind::k_fire || kind == SoundKind::k_explosion ||
            kind == SoundKind::k_melee_swing || kind == SoundKind::k_bounce) {
            continue;
        }
        for (WeaponType const w : allWeapons()) {
            EXPECT_EQ(cueRecipe(cue(kind, w, SoundOrigin::k_local, 0.5)),
                      cueRecipe(cue(kind, w, SoundOrigin::k_remote, 0.5)))
                << static_cast<int>(kind) << "/" << static_cast<int>(w);
        }
    }
}

TEST(CueRecipeTest, OriginIsIgnoredForTheOtherKinds) {
    for (SoundKind const kind :
         {SoundKind::k_mine_armed, SoundKind::k_mine_alert, SoundKind::k_hit_local,
          SoundKind::k_hit_confirmed, SoundKind::k_hurt, SoundKind::k_crash, SoundKind::k_flag_grab,
          SoundKind::k_flag_drop, SoundKind::k_flag_capture, SoundKind::k_hit_midair,
          SoundKind::k_death, SoundKind::k_kill}) {
        EXPECT_EQ(cueRecipe(cue(kind, WeaponType::k_none, SoundOrigin::k_local, 0.5)),
                  cueRecipe(cue(kind, WeaponType::k_none, SoundOrigin::k_remote, 0.5)))
            << static_cast<int>(kind);
    }
}

// The kill note: a rising two-note below the confirmation, short, distinct from the hit trio.
TEST(CueRecipeTest, KillIsAShortRisingTwoNoteAFourthBelowTheConfirmation) {
    SynthRecipe const kill = cueRecipe(cue(SoundKind::k_kill));
    SynthRecipe const confirmed = cueRecipe(cue(SoundKind::k_hit_confirmed));
    EXPECT_NE(kill, cueRecipe(cue(SoundKind::k_hit_local)));
    EXPECT_NE(kill, confirmed);
    EXPECT_NE(kill, cueRecipe(cue(SoundKind::k_hit_midair)));
    EXPECT_DOUBLE_EQ(kill.nominal_hz, 0.75 * confirmed.nominal_hz);
    double first_top = -1.0;
    bool any_first = false;
    for (SynthLayer const& layer : kill.layers) {
        if (layer.delay_ms == 0) {
            any_first = true;
            first_top = std::max(first_top, static_cast<double>(layer.start_hz));
        }
    }
    ASSERT_TRUE(any_first);
    bool rising_second = false;
    for (SynthLayer const& layer : kill.layers) {
        rising_second = rising_second || (layer.delay_ms > 0 && layer.start_hz > first_top);
    }
    EXPECT_TRUE(rising_second);
    EXPECT_LE(recipeDurationNs(kill), 500'000'000);
}

TEST(CueRecipeTest, DeathFallsAndDiffersFromEveryOtherKind) {
    SynthRecipe const death = cueRecipe(cue(SoundKind::k_death));
    bool strictly = false;
    for (SynthLayer const& layer : death.layers) {
        EXPECT_LE(layer.end_hz, layer.start_hz);
        strictly = strictly || layer.end_hz < layer.start_hz;
    }
    EXPECT_TRUE(strictly);
    for (SoundKind const kind : k_all_kinds) {
        if (kind == SoundKind::k_death) continue;
        for (WeaponType const w : allWeapons()) {
            for (SoundOrigin const origin : {SoundOrigin::k_local, SoundOrigin::k_remote}) {
                for (double const intensity : {0.0, 0.5, 1.0}) {
                    EXPECT_NE(cueRecipe(cue(kind, w, origin, intensity)), death)
                        << static_cast<int>(kind) << "/" << static_cast<int>(w);
                }
            }
        }
    }
}

TEST(CueRecipeTest, MineTonesMissEveryFireRecipe) {
    double const armed = cueRecipe(cue(SoundKind::k_mine_armed)).nominal_hz;
    double const alert = cueRecipe(cue(SoundKind::k_mine_alert)).nominal_hz;
    for (WeaponType const w : allWeapons()) {
        for (SoundOrigin const origin : {SoundOrigin::k_local, SoundOrigin::k_remote}) {
            double const fire = cueRecipe(cue(SoundKind::k_fire, w, origin)).nominal_hz;
            EXPECT_NE(fire, armed) << static_cast<int>(w) << "/" << static_cast<int>(origin);
            EXPECT_NE(fire, alert) << static_cast<int>(w) << "/" << static_cast<int>(origin);
        }
    }
}

TEST(CueRecipeTest, BucklerBlockIsOneRecipeForEveryWeaponIntensityAndOrigin) {
    SynthRecipe const block = cueRecipe(cue(SoundKind::k_buckler_block));
    for (WeaponType const w : allWeapons()) {
        for (SoundOrigin const origin : {SoundOrigin::k_local, SoundOrigin::k_remote}) {
            for (double const intensity : {0.0, 1.0}) {
                EXPECT_EQ(cueRecipe(cue(SoundKind::k_buckler_block, w, origin, intensity)), block)
                    << static_cast<int>(w) << "/" << static_cast<int>(origin) << "/" << intensity;
            }
        }
    }
}

TEST(CueRecipeTest, BucklerBlockDiffersFromEveryOtherKind) {
    SynthRecipe const block = cueRecipe(cue(SoundKind::k_buckler_block));
    for (SoundKind const kind : k_all_kinds) {
        if (kind == SoundKind::k_buckler_block) continue;
        for (WeaponType const w : allWeapons()) {
            for (SoundOrigin const origin : {SoundOrigin::k_local, SoundOrigin::k_remote}) {
                for (double const intensity : {0.0, 1.0}) {
                    EXPECT_NE(cueRecipe(cue(kind, w, origin, intensity)), block)
                        << static_cast<int>(kind) << "/" << static_cast<int>(w) << "/"
                        << static_cast<int>(origin) << "/" << intensity;
                }
            }
        }
    }
}

TEST(CueRecipeTest, BucklerBlockFallsAndIsShort) {
    SoundEvent const e = cue(SoundKind::k_buckler_block);
    SynthRecipe const block = cueRecipe(e);
    ASSERT_GE(block.layers.size(), 1u);
    ASSERT_LE(block.layers.size(), k_max_synth_layers);
    bool falling = false;
    for (SynthLayer const& layer : block.layers) falling = falling || layer.end_hz < layer.start_hz;
    EXPECT_TRUE(falling);
    EXPECT_LE(cueDurationNs(e), 400'000'000);
}

TEST(CueRecipeTest, HitBlockedIsAnOctaveBelowTheConfirmationAndShorter) {
    SoundEvent const e = cue(SoundKind::k_hit_blocked);
    SynthRecipe const blocked = cueRecipe(e);
    ASSERT_GE(blocked.layers.size(), 1u);
    ASSERT_LE(blocked.layers.size(), k_max_synth_layers);
    for (SoundKind const other : {SoundKind::k_hit_local, SoundKind::k_hit_confirmed,
                                  SoundKind::k_hit_midair, SoundKind::k_kill}) {
        EXPECT_NE(cueRecipe(cue(other)), blocked) << static_cast<int>(other);
    }
    SoundEvent const confirmed = cue(SoundKind::k_hit_confirmed);
    EXPECT_DOUBLE_EQ(blocked.nominal_hz, 0.5 * cueRecipe(confirmed).nominal_hz);
    EXPECT_LT(cueDurationNs(e), cueDurationNs(confirmed));
}

TEST(CueRecipeTest, FlagAlarmIsOneRecipeForEveryWeaponIntensityAndOrigin) {
    SynthRecipe const alarm = cueRecipe(cue(SoundKind::k_flag_alarm));
    for (WeaponType const w : allWeapons()) {
        for (SoundOrigin const origin : {SoundOrigin::k_local, SoundOrigin::k_remote}) {
            for (double const intensity : {-1.0, 0.0, 0.5, 1.0, 2.0}) {
                EXPECT_EQ(cueRecipe(cue(SoundKind::k_flag_alarm, w, origin, intensity)), alarm)
                    << static_cast<int>(w) << "/" << static_cast<int>(origin) << "/" << intensity;
            }
        }
    }
}

TEST(CueRecipeTest, FlagAlarmDiffersFromEveryOtherKind) {
    SynthRecipe const alarm = cueRecipe(cue(SoundKind::k_flag_alarm));
    for (SoundKind const kind : k_all_kinds) {
        if (kind == SoundKind::k_flag_alarm) continue;
        for (WeaponType const w : allWeapons()) {
            for (SoundOrigin const origin : {SoundOrigin::k_local, SoundOrigin::k_remote}) {
                for (double const intensity : {0.0, 1.0}) {
                    EXPECT_NE(cueRecipe(cue(kind, w, origin, intensity)), alarm)
                        << static_cast<int>(kind) << "/" << static_cast<int>(w) << "/"
                        << static_cast<int>(origin) << "/" << intensity;
                }
            }
        }
    }
}

TEST(CueRecipeTest, FlagAlarmIsTwoRisingAndTwoFallingCallsAQuarterSecondApart) {
    SoundEvent const e = cue(SoundKind::k_flag_alarm);
    SynthRecipe const alarm = cueRecipe(e);
    ASSERT_GE(alarm.layers.size(), 4u);
    ASSERT_LE(alarm.layers.size(), k_max_synth_layers);
    std::vector<double> rising_delays;
    int falling = 0;
    for (SynthLayer const& layer : alarm.layers) {
        if (layer.end_hz > layer.start_hz) rising_delays.push_back(layer.delay_ms);
        if (layer.end_hz < layer.start_hz) ++falling;
    }
    EXPECT_GE(rising_delays.size(), 2u);
    EXPECT_GE(falling, 2);
    ASSERT_FALSE(rising_delays.empty());
    auto const [lo, hi] = std::minmax_element(rising_delays.begin(), rising_delays.end());
    EXPECT_GE(*hi - *lo, 250) << "a second call at least 250 ms after the first";
    EXPECT_GT(cueDurationNs(e), 500'000'000);
    EXPECT_LE(cueDurationNs(e), 1'000'000'000);
}

// ---- isPositional ---------------------------------------------------------------

TEST(IsPositionalTest, FeedbackAndAnnouncerAreNeverPlaced) {
    for (SoundKind const kind :
         {SoundKind::k_hit_local, SoundKind::k_hit_confirmed, SoundKind::k_hurt, SoundKind::k_crash,
          SoundKind::k_flag_grab, SoundKind::k_flag_drop, SoundKind::k_flag_capture,
          SoundKind::k_hit_midair}) {
        SoundEvent e = cue(kind);
        e.source_id = 9;
        EXPECT_FALSE(isPositional(e, 7)) << static_cast<int>(kind);
        EXPECT_FALSE(isPositional(cue(kind), std::nullopt)) << static_cast<int>(kind);
    }
}

TEST(IsPositionalTest, OwnFireAndSwingAreCentredAnothersArePlaced) {
    for (SoundKind const kind : {SoundKind::k_fire, SoundKind::k_melee_swing}) {
        SoundEvent e = cue(kind, WeaponType::k_pistol);
        e.source_id = 7;
        EXPECT_FALSE(isPositional(e, 7));
        EXPECT_TRUE(isPositional(e, 8));
        EXPECT_TRUE(isPositional(e, std::nullopt));
    }
}

TEST(IsPositionalTest, ABlockIsCentredForTheWielderAndPlacedForEveryoneElse) {
    SoundEvent e = cue(SoundKind::k_buckler_block);
    e.source_id = 7;
    EXPECT_FALSE(isPositional(e, 7));
    EXPECT_TRUE(isPositional(e, 8));
    EXPECT_TRUE(isPositional(e, std::nullopt));
}

TEST(IsPositionalTest, HitBlockedIsNeverPlaced) {
    SoundEvent e = cue(SoundKind::k_hit_blocked);
    EXPECT_FALSE(isPositional(e, 7));
    EXPECT_FALSE(isPositional(e, std::nullopt));
    e.source_id = 9;
    EXPECT_FALSE(isPositional(e, 7));
    EXPECT_FALSE(isPositional(e, 9));
    EXPECT_FALSE(isPositional(e, std::nullopt));
}

TEST(IsPositionalTest, OwnExplosionAndBounceArePlaced) {
    for (SoundKind const kind : {SoundKind::k_explosion, SoundKind::k_bounce}) {
        SoundEvent e = cue(kind, WeaponType::k_grenade_bouncy_explosive);
        e.source_id = 7;
        EXPECT_TRUE(isPositional(e, 7));
    }
}

TEST(IsPositionalTest, WithoutSourceDecidedByKind) {
    EXPECT_TRUE(isPositional(cue(SoundKind::k_fire), 7));
    EXPECT_TRUE(isPositional(cue(SoundKind::k_mine_armed), 7));
    EXPECT_TRUE(isPositional(cue(SoundKind::k_mine_alert), 7));
    EXPECT_FALSE(isPositional(cue(SoundKind::k_hurt), 7));
}

TEST(IsPositionalTest, FlagAlarmIsNeverPlaced) {
    SoundEvent e = cue(SoundKind::k_flag_alarm);
    EXPECT_FALSE(isPositional(e, 7));
    EXPECT_FALSE(isPositional(e, std::nullopt));
    e.source_id = 9;
    EXPECT_FALSE(isPositional(e, 7));
    EXPECT_FALSE(isPositional(e, 9));
    EXPECT_FALSE(isPositional(e, std::nullopt));
}

TEST(IsPositionalTest, KillIsNeverPlaced) {
    SoundEvent e = cue(SoundKind::k_kill);
    EXPECT_FALSE(isPositional(e, 7));
    EXPECT_FALSE(isPositional(e, std::nullopt));
    e.source_id = 9;
    EXPECT_FALSE(isPositional(e, 7));
}

TEST(IsPositionalTest, DeathIsPlacedAtAnotherVictimCentredForTheListenerOrWithoutSource) {
    SoundEvent e = cue(SoundKind::k_death);
    EXPECT_FALSE(isPositional(e, 7));
    EXPECT_FALSE(isPositional(e, std::nullopt));
    e.source_id = 7;
    EXPECT_FALSE(isPositional(e, 7));
    EXPECT_TRUE(isPositional(e, 8));
    EXPECT_TRUE(isPositional(e, std::nullopt));
    e.origin = SoundOrigin::k_remote;
    EXPECT_FALSE(isPositional(e, 7));
}

TEST(IsPositionalTest, OriginPlaysNoPart) {
    SoundEvent e = cue(SoundKind::k_fire, WeaponType::k_pistol, SoundOrigin::k_remote);
    e.source_id = 7;
    EXPECT_FALSE(isPositional(e, 7));
}

// ---- voiceClass, hasFlyby, spinRotorCount ------------------------------------------

TEST(VoiceClassTest, EachKindHasItsClass) {
    EXPECT_EQ(voiceClass(SoundKind::k_bounce), VoiceClass::k_impact);
    EXPECT_EQ(voiceClass(SoundKind::k_melee_swing), VoiceClass::k_impact);
    EXPECT_EQ(voiceClass(SoundKind::k_fire), VoiceClass::k_fire);
    EXPECT_EQ(voiceClass(SoundKind::k_explosion), VoiceClass::k_explosion);
    EXPECT_EQ(voiceClass(SoundKind::k_mine_armed), VoiceClass::k_alert);
    EXPECT_EQ(voiceClass(SoundKind::k_mine_alert), VoiceClass::k_alert);
    EXPECT_EQ(voiceClass(SoundKind::k_hit_local), VoiceClass::k_feedback);
    EXPECT_EQ(voiceClass(SoundKind::k_hit_confirmed), VoiceClass::k_feedback);
    EXPECT_EQ(voiceClass(SoundKind::k_hit_midair), VoiceClass::k_feedback);
    EXPECT_EQ(voiceClass(SoundKind::k_hurt), VoiceClass::k_feedback);
    EXPECT_EQ(voiceClass(SoundKind::k_crash), VoiceClass::k_feedback);
    EXPECT_EQ(voiceClass(SoundKind::k_flag_grab), VoiceClass::k_announcer);
    EXPECT_EQ(voiceClass(SoundKind::k_flag_drop), VoiceClass::k_announcer);
    EXPECT_EQ(voiceClass(SoundKind::k_flag_capture), VoiceClass::k_announcer);
    EXPECT_EQ(voiceClass(SoundKind::k_death), VoiceClass::k_alert);
    EXPECT_EQ(voiceClass(SoundKind::k_kill), VoiceClass::k_feedback);
    EXPECT_EQ(voiceClass(SoundKind::k_buckler_block), VoiceClass::k_impact);
    EXPECT_EQ(voiceClass(SoundKind::k_hit_blocked), VoiceClass::k_feedback);
    EXPECT_EQ(voiceClass(SoundKind::k_flag_alarm), VoiceClass::k_announcer);
}

TEST(HasFlybyTest, FollowsTheProjectileType) {
    for (WeaponType const w : allWeapons()) {
        weapon::ProjectileType const p = weapon::projectile(w);
        bool const expected =
            weapon::isBullet(p) || p == weapon::ProjectileType::k_disc ||
            p == weapon::ProjectileType::k_bolt || p == weapon::ProjectileType::k_grenade ||
            p == weapon::ProjectileType::k_launcher_grenade ||
            p == weapon::ProjectileType::k_mortar_shell || p == weapon::ProjectileType::k_ball;
        EXPECT_EQ(hasFlyby(w), expected) << static_cast<int>(w);
    }
    EXPECT_TRUE(hasFlyby(WeaponType::k_chaingun_l));
    EXPECT_TRUE(hasFlyby(WeaponType::k_revolver));
    EXPECT_FALSE(hasFlyby(WeaponType::k_railgun));
    EXPECT_FALSE(hasFlyby(WeaponType::k_none));
}

// The launchers' shell is a grenade to the bounce cue and the fly-by: every weapon firing
// k_launcher_grenade gets what every weapon firing k_grenade gets.
TEST(LauncherGrenadeAudioTest, BounceAndFlybyMatchTheThrownGrenade) {
    std::vector<WeaponType> grenades;
    std::vector<WeaponType> shells;
    for (WeaponType const w : allWeapons()) {
        if (weapon::projectile(w) == weapon::ProjectileType::k_grenade) grenades.push_back(w);
        if (weapon::projectile(w) == weapon::ProjectileType::k_launcher_grenade) {
            shells.push_back(w);
        }
    }
    ASSERT_FALSE(grenades.empty());
    ASSERT_FALSE(shells.empty());
    for (WeaponType const shell : shells) {
        for (WeaponType const grenade : grenades) {
            EXPECT_EQ(hasFlyby(shell), hasFlyby(grenade))
                << static_cast<int>(shell) << " vs " << static_cast<int>(grenade);
            for (SoundOrigin const origin : {SoundOrigin::k_local, SoundOrigin::k_remote}) {
                for (double const intensity : {0.0, 0.5, 1.0}) {
                    EXPECT_EQ(cueRecipe(cue(SoundKind::k_bounce, shell, origin, intensity)),
                              cueRecipe(cue(SoundKind::k_bounce, grenade, origin, intensity)))
                        << static_cast<int>(shell) << " vs " << static_cast<int>(grenade) << " at "
                        << intensity;
                }
            }
        }
    }
}

TEST(SpinRotorCountTest, OnlyChaingunsSpinAndTheLargeHasTwo) {
    for (WeaponType const w : allWeapons()) {
        int expected = 0;
        if (w == WeaponType::k_chaingun_s || w == WeaponType::k_chaingun_m) expected = 1;
        if (w == WeaponType::k_chaingun_l) expected = 2;
        EXPECT_EQ(spinRotorCount(w), expected) << static_cast<int>(w);
    }
}

// ---- k_voice_line -----------------------------------------------------------------

SoundEvent voiceLine(VoicePlacement placement, std::optional<std::uint64_t> speaker) {
    return SoundEvent{.kind = SoundKind::k_voice_line,
                      .source_id = speaker,
                      .source_position = {1'000.0, 0.0, 0.0},
                      .voice_placement = placement};
}

TEST(SoundCuesVoiceLineTest, OnlyAPositionalLineFromAnotherSpeakerIsPlaced) {
    EXPECT_TRUE(isPositional(voiceLine(VoicePlacement::k_positional, 8), 7));
    EXPECT_TRUE(isPositional(voiceLine(VoicePlacement::k_positional, 8), std::nullopt));
    EXPECT_FALSE(isPositional(voiceLine(VoicePlacement::k_positional, 7), 7));
    EXPECT_FALSE(isPositional(voiceLine(VoicePlacement::k_positional, std::nullopt), 7));
    EXPECT_FALSE(isPositional(voiceLine(VoicePlacement::k_radio, 8), 7));
    EXPECT_FALSE(isPositional(voiceLine(VoicePlacement::k_radio, std::nullopt), std::nullopt));
}

TEST(SoundCuesVoiceLineTest, AVoiceLineIsAnAnnouncer) {
    EXPECT_EQ(voiceClass(SoundKind::k_voice_line), VoiceClass::k_announcer);
}

TEST(CueRecipeTest, SizedFireFamiliesPlayTheFourthScale) {
    double const fourth = std::pow(2.0, 5.0 / 12.0);
    struct Family {
        WeaponType s, m, l;
        std::optional<WeaponType> extra;
        double small_hz;
    };
    std::vector<Family> const families = {
        {WeaponType::k_chaingun_s, WeaponType::k_chaingun_m, WeaponType::k_chaingun_l, std::nullopt,
         110.0},
        {WeaponType::k_disc_launcher_s, WeaponType::k_disc_launcher_m,
         WeaponType::k_disc_launcher_l, std::nullopt, 220.0},
        {WeaponType::k_shuriken_launcher_s, WeaponType::k_shuriken_launcher_m,
         WeaponType::k_shuriken_launcher_l, std::nullopt, 220.0},
        {WeaponType::k_impaler_s, WeaponType::k_impaler_m, WeaponType::k_impaler_l,
         WeaponType::k_impaler_xs, 440.0},
        {WeaponType::k_imploder_s, WeaponType::k_imploder_m, WeaponType::k_imploder_l,
         WeaponType::k_imploder_xs, 440.0},
        {WeaponType::k_grenade_launcher_s, WeaponType::k_grenade_launcher_m,
         WeaponType::k_grenade_launcher_l, WeaponType::k_thumper, 110.0},
    };
    for (Family const& f : families) {
        SynthRecipe const s = cueRecipe(cue(SoundKind::k_fire, f.s));
        SynthRecipe const m = cueRecipe(cue(SoundKind::k_fire, f.m));
        SynthRecipe const l = cueRecipe(cue(SoundKind::k_fire, f.l));
        EXPECT_NEAR(s.nominal_hz, f.small_hz, f.small_hz * 1e-9);
        EXPECT_NEAR(m.nominal_hz / s.nominal_hz, std::pow(2.0, -5.0 / 12.0), 1e-9);
        EXPECT_NEAR(l.nominal_hz / s.nominal_hz, std::pow(2.0, -10.0 / 12.0), 1e-9);
        std::vector<SynthRecipe> members = {m, l};
        if (f.extra) {
            SynthRecipe const x = cueRecipe(cue(SoundKind::k_fire, *f.extra));
            EXPECT_NEAR(x.nominal_hz / s.nominal_hz, fourth, 1e-9);
            members.push_back(x);
        }
        bool const chaingun = f.s == WeaponType::k_chaingun_s;
        EXPECT_EQ(m.gain, s.gain) << static_cast<int>(f.s);
        EXPECT_EQ(l.gain, s.gain) << static_cast<int>(f.s);
        if (f.extra && *f.extra != WeaponType::k_thumper) {
            EXPECT_EQ(members.back().gain, s.gain) << static_cast<int>(*f.extra);
        }
        for (SynthRecipe const& o : members) {
            ASSERT_EQ(o.layers.size(), s.layers.size());
            for (std::size_t i = 0; i < s.layers.size(); ++i) {
                SynthLayer const& a = s.layers[i];
                SynthLayer const& b = o.layers[i];
                EXPECT_EQ(a.wave, b.wave) << i;
                EXPECT_EQ(a.filter, b.filter) << i;
                EXPECT_EQ(a.filter_q, b.filter_q) << i;
                EXPECT_EQ(a.filter_hz, b.filter_hz) << i;
                EXPECT_EQ(a.filter_end_hz, b.filter_end_hz) << i;
                EXPECT_EQ(a.drive, b.drive) << i;
                EXPECT_EQ(a.pluck_damping, b.pluck_damping) << i;
                if (a.wave == Waveform::k_noise) {
                    EXPECT_EQ(a.start_hz, b.start_hz) << i;
                    EXPECT_EQ(a.end_hz, b.end_hz) << i;
                } else {
                    EXPECT_NEAR(a.start_hz / s.nominal_hz, b.start_hz / o.nominal_hz, 1e-9) << i;
                    EXPECT_NEAR(a.end_hz / s.nominal_hz, b.end_hz / o.nominal_hz, 1e-9) << i;
                }
                if (!chaingun) {
                    EXPECT_EQ(a.attack_ms, b.attack_ms) << i;
                    EXPECT_EQ(a.hold_ms, b.hold_ms) << i;
                    EXPECT_EQ(a.decay_ms, b.decay_ms) << i;
                    EXPECT_EQ(a.delay_ms, b.delay_ms) << i;
                    EXPECT_EQ(a.sweep_ms, b.sweep_ms) << i;
                    EXPECT_EQ(a.filter_sweep_ms, b.filter_sweep_ms) << i;
                }
            }
        }
    }
    double const mortar = cueRecipe(cue(SoundKind::k_fire, WeaponType::k_mortar)).nominal_hz;
    EXPECT_NEAR(mortar, 110.0 / fourth, 1e-9);
    EXPECT_NEAR(cueRecipe(cue(SoundKind::k_fire, WeaponType::k_boom_blaster)).nominal_hz,
                mortar / 2.0, 1e-9);
}

// ---- Explosion loudness over every shot ---------------------------------------

constexpr int k_loudness_rate = 48'000;

// 2nd-order RBJ high-pass at 100 Hz, Q 0.707 (direct form I).
std::vector<double> highPass100(std::vector<float> const& in) {
    double const pi = std::acos(-1.0);
    double const w0 = 2.0 * pi * 100.0 / k_loudness_rate;
    double const alpha = std::sin(w0) / (2.0 * 0.707);
    double const cw = std::cos(w0);
    double const a0 = 1.0 + alpha;
    double const b0 = (1.0 + cw) / 2.0 / a0;
    double const b1 = -(1.0 + cw) / a0;
    double const b2 = b0;
    double const a1 = -2.0 * cw / a0;
    double const a2 = (1.0 - alpha) / a0;
    std::vector<double> out(in.size());
    double x1 = 0.0, x2 = 0.0, y1 = 0.0, y2 = 0.0;
    for (std::size_t i = 0; i < in.size(); ++i) {
        double const x = in[i];
        double const y = b0 * x + b1 * x1 + b2 * x2 - a1 * y1 - a2 * y2;
        x2 = x1;
        x1 = x;
        y2 = y1;
        y1 = y;
        out[i] = y;
    }
    return out;
}

// The loudest 50 ms RMS of the 100 Hz high-passed render of `event`'s cue, in dB, on a 1 ms hop.
double loudestWindowDb(SoundEvent const& event) {
    std::vector<float> pcm = renderRecipe(cueRecipe(event), k_loudness_rate);
    std::size_t const window = k_loudness_rate / 20;
    if (pcm.size() < window) pcm.resize(window, 0.0F);
    std::vector<double> const hp = highPass100(pcm);
    std::vector<double> prefix(hp.size() + 1, 0.0);
    for (std::size_t i = 0; i < hp.size(); ++i) prefix[i + 1] = prefix[i] + hp[i] * hp[i];
    double best = 0.0;
    for (std::size_t start = 0; start + window <= hp.size(); start += k_loudness_rate / 1000) {
        best = std::max(best, prefix[start + window] - prefix[start]);
    }
    return 10.0 * std::log10(std::max(best / static_cast<double>(window), 1e-30));
}

TEST(CueRecipeTest, EveryBlastingExplosionIsAtLeast2DbLouderThanEveryShot) {
    double loudest_shot = -1e9;
    WeaponType loudest_gun = WeaponType::k_none;
    for (WeaponType const w : allWeapons()) {
        double const db = loudestWindowDb(cue(SoundKind::k_fire, w));
        if (db > loudest_shot) {
            loudest_shot = db;
            loudest_gun = w;
        }
    }
    int blasting = 0;
    for (WeaponType const w : allWeapons()) {
        if (!(blastCentreHitpoints(w) > 0)) continue;
        ++blasting;
        EXPECT_GE(loudestWindowDb(cue(SoundKind::k_explosion, w)), loudest_shot + 2.0)
            << "explosion of " << static_cast<int>(w) << " vs fire of "
            << static_cast<int>(loudest_gun);
    }
    EXPECT_GT(blasting, 0);
}

TEST(CueRecipeTest, EveryBlastingExplosionPeaksBelowPoint95) {
    for (WeaponType const w : allWeapons()) {
        if (!(blastCentreHitpoints(w) > 0)) continue;
        std::vector<float> const pcm =
            renderRecipe(cueRecipe(cue(SoundKind::k_explosion, w)), k_loudness_rate);
        float peak = 0.0F;
        for (float const x : pcm) peak = std::max(peak, std::abs(x));
        EXPECT_LT(peak, 0.95F) << static_cast<int>(w);
    }
}

// ---- Blast families ------------------------------------------------------------

using BlastFamily = std::vector<WeaponType>;

std::vector<BlastFamily> blastFamilies() {
    using W = WeaponType;
    return {
        {W::k_disc_launcher_s, W::k_disc_launcher_m, W::k_disc_launcher_l},
        {W::k_grenade_launcher_s, W::k_grenade_launcher_m, W::k_grenade_launcher_l, W::k_thumper},
        {W::k_imploder_xs, W::k_imploder_s, W::k_imploder_m, W::k_imploder_l},
        {W::k_mortar}};
}

SynthRecipe blast(WeaponType w) { return cueRecipe(cue(SoundKind::k_explosion, w)); }

constexpr std::array k_thrown_explosive{
    WeaponType::k_grenade_impact_explosive, WeaponType::k_grenade_bouncy_explosive,
    WeaponType::k_grenade_sticky_explosive, WeaponType::k_mine_explosive,
    WeaponType::k_ground_mine_explosive};
constexpr std::array k_thrown_impulse{
    WeaponType::k_grenade_impact_impulse, WeaponType::k_grenade_bouncy_impulse,
    WeaponType::k_grenade_sticky_impulse, WeaponType::k_mine_impulse,
    WeaponType::k_ground_mine_impulse};
constexpr std::array k_thrown_shock{
    WeaponType::k_grenade_impact_shock, WeaponType::k_grenade_bouncy_shock,
    WeaponType::k_grenade_sticky_shock, WeaponType::k_mine_shock, WeaponType::k_ground_mine_shock};

TEST(CueRecipeTest, EveryFamilyBlastIsAnOctaveBelowItsGun) {
    for (BlastFamily const& family : blastFamilies()) {
        for (WeaponType const w : family) {
            double const fire = cueRecipe(cue(SoundKind::k_fire, w)).nominal_hz;
            EXPECT_NEAR(blast(w).nominal_hz, 0.5 * fire, 1e-9 * fire) << static_cast<int>(w);
        }
    }
}

TEST(CueRecipeTest, ThrownExplosivesAndImpulsesPlayTheirGunsBlastAtTheirOwnGain) {
    auto expect_same_but_gain = [](WeaponType thrown, WeaponType gun) {
        SynthRecipe r = blast(thrown);
        SynthRecipe const g = blast(gun);
        r.gain = g.gain;
        EXPECT_EQ(r, g) << static_cast<int>(thrown);
    };
    for (WeaponType const w : k_thrown_explosive) {
        expect_same_but_gain(w, WeaponType::k_disc_launcher_m);
    }
    for (WeaponType const w : k_thrown_impulse) {
        expect_same_but_gain(w, WeaponType::k_grenade_launcher_m);
    }
}

TEST(CueRecipeTest, ThrownShocksShareOneBlastUnlikeEveryGunsBlast) {
    SynthRecipe const shock = blast(k_thrown_shock[0]);
    for (WeaponType const w : k_thrown_shock) EXPECT_EQ(blast(w), shock) << static_cast<int>(w);
    for (BlastFamily const& family : blastFamilies()) {
        for (WeaponType const w : family) EXPECT_NE(blast(w), shock) << static_cast<int>(w);
    }
}

TEST(CueRecipeTest, BlastFamilyMembersShareTheirStructure) {
    for (BlastFamily const& family : blastFamilies()) {
        SynthRecipe const first = blast(family[0]);
        for (WeaponType const w : family) {
            SynthRecipe const r = blast(w);
            EXPECT_EQ(recipeDurationNs(r), recipeDurationNs(first)) << static_cast<int>(w);
            ASSERT_EQ(r.layers.size(), first.layers.size()) << static_cast<int>(w);
            for (std::size_t i = 0; i < r.layers.size(); ++i) {
                SynthLayer const& a = r.layers[i];
                SynthLayer const& b = first.layers[i];
                SCOPED_TRACE(testing::Message()
                             << "weapon " << static_cast<int>(w) << " layer " << i);
                EXPECT_EQ(a.wave, b.wave);
                EXPECT_EQ(a.filter, b.filter);
                EXPECT_EQ(a.filter_q, b.filter_q);
                EXPECT_EQ(a.filter_hz, b.filter_hz);
                EXPECT_EQ(a.filter_end_hz, b.filter_end_hz);
                EXPECT_EQ(a.drive, b.drive);
                EXPECT_EQ(a.pluck_damping, b.pluck_damping);
                EXPECT_EQ(a.attack_ms, b.attack_ms);
                EXPECT_EQ(a.hold_ms, b.hold_ms);
                EXPECT_EQ(a.decay_ms, b.decay_ms);
                if (a.wave == Waveform::k_noise) {
                    EXPECT_EQ(a.start_hz, b.start_hz);
                    EXPECT_EQ(a.end_hz, b.end_hz);
                } else {
                    EXPECT_NEAR(a.start_hz / r.nominal_hz, b.start_hz / first.nominal_hz, 1e-9);
                    EXPECT_NEAR(a.end_hz / r.nominal_hz, b.end_hz / first.nominal_hz, 1e-9);
                }
            }
        }
    }
}

// Recipe gain is non-decreasing in blast load across `weapons`; equal loads give equal gain.
void expectGainFollowsBlastLoad(std::vector<WeaponType> const& weapons) {
    for (WeaponType const a : weapons) {
        for (WeaponType const b : weapons) {
            if (blastCentreHitpoints(a) < blastCentreHitpoints(b)) {
                EXPECT_LE(blast(a).gain, blast(b).gain)
                    << static_cast<int>(a) << " vs " << static_cast<int>(b);
            } else if (blastCentreHitpoints(a) == blastCentreHitpoints(b)) {
                EXPECT_EQ(blast(a).gain, blast(b).gain)
                    << static_cast<int>(a) << " vs " << static_cast<int>(b);
            }
        }
    }
}

TEST(CueRecipeTest, BlastGainFollowsTheLoadWithinAFamilyExceptTheThumper) {
    for (BlastFamily family : blastFamilies()) {
        std::erase(family, WeaponType::k_thumper);
        expectGainFollowsBlastLoad(family);
    }
}

TEST(CueRecipeTest, ThrownBlastGainFollowsTheLoadWithinAPayload) {
    expectGainFollowsBlastLoad({k_thrown_explosive.begin(), k_thrown_explosive.end()});
    expectGainFollowsBlastLoad({k_thrown_impulse.begin(), k_thrown_impulse.end()});
}

bool hasCrack(SynthRecipe const& r) {
    return std::ranges::any_of(r.layers, [](SynthLayer const& l) {
        return l.wave == Waveform::k_noise && l.filter == FilterKind::k_bandpass &&
               l.start_hz == 1500.0 && l.end_hz == 1500.0 && l.filter_q == 0.9;
    });
}

TEST(CueRecipeTest, EveryFamilyBlastHasTheCrackLayer) {
    for (BlastFamily const& family : blastFamilies()) {
        for (WeaponType const w : family) EXPECT_TRUE(hasCrack(blast(w))) << static_cast<int>(w);
    }
}

TEST(CueRecipeTest, TheShockBlastHasTheCrackLayer) {
    for (WeaponType const w : k_thrown_shock)
        EXPECT_TRUE(hasCrack(blast(w))) << static_cast<int>(w);
}

TEST(CueRecipeTest, MortarBlastIsAtLeast3DbLouderThanEveryOtherBlast) {
    double const mortar = loudestWindowDb(cue(SoundKind::k_explosion, WeaponType::k_mortar));
    ASSERT_GT(blastCentreHitpoints(WeaponType::k_mortar), 0);
    double runner_up = -1e9;
    WeaponType runner = WeaponType::k_none;
    for (WeaponType const w : allWeapons()) {
        if (w == WeaponType::k_mortar || !(blastCentreHitpoints(w) > 0)) continue;
        double const db = loudestWindowDb(cue(SoundKind::k_explosion, w));
        if (db > runner_up) {
            runner_up = db;
            runner = w;
        }
    }
    EXPECT_GE(mortar, runner_up + 3.0)
        << "runner-up " << static_cast<int>(runner) << " margin " << mortar - runner_up << " dB";
}

TEST(CueRecipeTest, RailgunFireIsPitchedOnE5) {
    SynthRecipe const r = cueRecipe(cue(SoundKind::k_fire, WeaponType::k_railgun));
    double const e5 = 440.0 * std::pow(2.0, 7.0 / 12.0);
    EXPECT_NEAR(r.nominal_hz, e5, e5 * 1e-9);
}

TEST(CueRecipeTest, RailgunFireIsTwoVibratoSawsThenANoiseLayer) {
    SynthRecipe const r = cueRecipe(cue(SoundKind::k_fire, WeaponType::k_railgun));
    ASSERT_GE(r.layers.size(), 3u);
    for (std::size_t i = 0; i < 2; ++i) {
        SynthLayer const& l = r.layers[i];
        EXPECT_EQ(l.wave, Waveform::k_saw) << i;
        EXPECT_NE(l.vibrato_hz, 0.0) << i;
        EXPECT_NE(l.vibrato_cents, 0.0) << i;
        EXPECT_EQ(l.start_hz, l.end_hz) << i;
    }
    EXPECT_EQ(r.layers[2].wave, Waveform::k_noise);
}

TEST(CueRecipeTest, RailgunFireIsShorterThanTheBeamHold) {
    // 1.3 s is k_beam_hold_ns (render/visuals.hpp); audio tests do not depend on render.
    constexpr std::int64_t k_beam_hold_ns = 1'300'000'000;
    EXPECT_LT(cueDurationNs(cue(SoundKind::k_fire, WeaponType::k_railgun)), k_beam_hold_ns);
}

}  // namespace
}  // namespace unbound
