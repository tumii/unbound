/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/shell/hot_reload.hpp"

#include <gtest/gtest.h>

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <map>
#include <string>

#include "src/unbound/config/config_section.hpp"
#include "src/unbound/config/game_config.hpp"
#include "src/unbound/render/hud_layout.hpp"
#include "src/unbound/render/spectator_hud_geometry.hpp"
#include "src/unbound/shell/hud_state.hpp"

namespace unbound::shell {
namespace {

namespace fs = std::filesystem;

constexpr std::int64_t k_t0 = 5'000'000'000;
constexpr char const* k_extra_text = "type=text name=extra anchor=center offset=0,0 text=hi";

// A fresh, empty config directory under TEST_TMPDIR, unique per test.
std::string freshDir() {
    char const* tmp = std::getenv("TEST_TMPDIR");
    fs::path base = tmp != nullptr ? fs::path(tmp) : fs::temp_directory_path();
    auto const* info = ::testing::UnitTest::GetInstance()->current_test_info();
    fs::path dir = base / "hot_reload" / info->name();
    fs::remove_all(dir);
    fs::create_directories(dir);
    return dir.string();
}

// Writes `text` to `path` and moves its stamp `bump_s` seconds into the future, so successive
// writes always carry distinct stamps regardless of the filesystem's timestamp resolution.
void writeFile(std::string const& path, std::string const& text, int bump_s) {
    {
        std::ofstream out(path, std::ios::binary | std::ios::trunc);
        out << text;
    }
    fs::last_write_time(path, fs::file_time_type::clock::now() + std::chrono::seconds(bump_s));
}

void writeHudDomain(std::string const& path, GameConfig const& cfg, int bump_s) {
    writeFile(path, serializeGameConfigDomain(ConfigSection::k_hud, cfg), bump_s);
}

std::string defaultHudPath(std::string const& dir) {
    return (fs::path(dir) / domainFileName("default", ConfigSection::k_hud)).string();
}

// --- activeHudFilePath ---

TEST(ActiveHudFilePath, NoActiveSelectionResolvesToDefault) {
    std::string const dir = freshDir();
    EXPECT_EQ(fs::path(activeHudFilePath(dir)), fs::path(defaultHudPath(dir)));
}

TEST(ActiveHudFilePath, FollowsTheActiveHudEntry) {
    std::string const dir = freshDir();
    std::map<ConfigSection, std::string> sel;
    for (ConfigSection s : allConfigSections()) sel[s] = "default";
    sel[ConfigSection::k_hud] = "alt";
    writeActiveSelection(dir, sel);
    EXPECT_EQ(fs::path(activeHudFilePath(dir)),
              fs::path(dir) / domainFileName("alt", ConfigSection::k_hud));
}

// --- copyHudDomainFields ---

TEST(CopyHudDomainFields, CopiesHudFieldsAndLeavesOthers) {
    GameConfig src;
    src.hud_element_64 = k_extra_text;
    src.window_width = 1234;
    GameConfig dst;
    dst.window_width = 999;
    copyHudDomainFields(src, &dst);
    EXPECT_EQ(dst.hud_element_64, k_extra_text);
    EXPECT_EQ(dst.window_width, 999);
}

// --- makeHotReloadState ---

TEST(MakeHotReloadState, ParsesBothLayoutsFromConfig) {
    std::string const dir = freshDir();
    GameConfig cfg;
    HotReloadState s = makeHotReloadState(cfg, dir, k_t0);
    render::HudLayout const want = render::parseHudLayout(app::hudLinesFromConfig(cfg));
    render::HudLayout const want_spec =
        render::parseHudLayout(app::spectatorHudLinesFromConfig(cfg));
    EXPECT_EQ(s.hud_layout.elements.size(), want.elements.size());
    EXPECT_EQ(s.spectator_hud_layout.elements.size(), want_spec.elements.size());
    EXPECT_EQ(s.last_hud_poll_ns, k_t0);
    EXPECT_EQ(fs::path(s.hud_file_path), fs::path(activeHudFilePath(dir)));
}

TEST(MakeHotReloadState, MissingCrosshairFileLeavesTheSetEmpty) {
    std::string const dir = freshDir();
    HotReloadState s = makeHotReloadState(GameConfig{}, dir, k_t0);
    EXPECT_TRUE(s.crosshair_set.elements.empty());
}

// --- updateHotReload: poll interval and hud file stamps ---

TEST(UpdateHotReload, TouchedHudFileBeforeTheIntervalGivesNoDomain) {
    std::string const dir = freshDir();
    GameConfig cfg;
    writeHudDomain(defaultHudPath(dir), cfg, 0);
    HotReloadState s = makeHotReloadState(cfg, dir, k_t0);
    GameConfig edited;
    edited.hud_element_64 = k_extra_text;
    writeHudDomain(defaultHudPath(dir), edited, 10);

    HotReloadOutput out = updateHotReload(s, k_t0 + k_hud_poll_interval_ns - 1, cfg, dir);
    EXPECT_FALSE(out.hud_domain.has_value());
    EXPECT_EQ(s.last_hud_poll_ns, k_t0);
}

TEST(UpdateHotReload, TouchedHudFileAfterTheIntervalGivesTheDomain) {
    std::string const dir = freshDir();
    GameConfig cfg;
    writeHudDomain(defaultHudPath(dir), cfg, 0);
    HotReloadState s = makeHotReloadState(cfg, dir, k_t0);
    GameConfig edited;
    edited.hud_element_64 = k_extra_text;
    writeHudDomain(defaultHudPath(dir), edited, 10);

    std::int64_t const t1 = k_t0 + k_hud_poll_interval_ns;
    HotReloadOutput out = updateHotReload(s, t1, cfg, dir);
    ASSERT_TRUE(out.hud_domain.has_value());
    EXPECT_EQ(out.hud_domain->hud_element_64, k_extra_text);
    EXPECT_EQ(s.last_hud_poll_ns, t1);
}

TEST(UpdateHotReload, UntouchedHudFileAfterTheIntervalGivesNoDomain) {
    std::string const dir = freshDir();
    GameConfig cfg;
    writeHudDomain(defaultHudPath(dir), cfg, 0);
    HotReloadState s = makeHotReloadState(cfg, dir, k_t0);

    HotReloadOutput out = updateHotReload(s, k_t0 + k_hud_poll_interval_ns, cfg, dir);
    EXPECT_FALSE(out.hud_domain.has_value());
}

TEST(UpdateHotReload, ReadStampIsRecordedSoTheNextPollGivesNoDomain) {
    std::string const dir = freshDir();
    GameConfig cfg;
    writeHudDomain(defaultHudPath(dir), cfg, 0);
    HotReloadState s = makeHotReloadState(cfg, dir, k_t0);
    GameConfig edited;
    edited.hud_element_64 = k_extra_text;
    writeHudDomain(defaultHudPath(dir), edited, 10);

    ASSERT_TRUE(updateHotReload(s, k_t0 + k_hud_poll_interval_ns, cfg, dir).hud_domain);
    EXPECT_FALSE(updateHotReload(s, k_t0 + 2 * k_hud_poll_interval_ns, cfg, dir).hud_domain);
}

TEST(UpdateHotReload, MissingHudFileGivesNoDomain) {
    std::string const dir = freshDir();
    HotReloadState s = makeHotReloadState(GameConfig{}, dir, k_t0);
    HotReloadOutput out = updateHotReload(s, k_t0 + k_hud_poll_interval_ns, GameConfig{}, dir);
    EXPECT_FALSE(out.hud_domain.has_value());
}

TEST(UpdateHotReload, DiskEditShowsInTheLayoutInTheSameCall) {
    std::string const dir = freshDir();
    GameConfig cfg;
    writeHudDomain(defaultHudPath(dir), cfg, 0);
    HotReloadState s = makeHotReloadState(cfg, dir, k_t0);
    std::size_t const before = s.hud_layout.elements.size();
    GameConfig edited;
    edited.hud_element_64 = k_extra_text;
    writeHudDomain(defaultHudPath(dir), edited, 10);

    // The app's config has not been updated yet; the layout reflects the disk regardless.
    (void)updateHotReload(s, k_t0 + k_hud_poll_interval_ns, cfg, dir);
    EXPECT_EQ(s.hud_layout.elements.size(), before + 1);
}

TEST(UpdateHotReload, ChangedActiveFileReTargetsTheWatch) {
    std::string const dir = freshDir();
    GameConfig cfg;
    writeHudDomain(defaultHudPath(dir), cfg, 0);
    HotReloadState s = makeHotReloadState(cfg, dir, k_t0);

    std::string const alt_path =
        (fs::path(dir) / domainFileName("alt", ConfigSection::k_hud)).string();
    GameConfig alt;
    alt.hud_element_64 = k_extra_text;
    // An older stamp than the default file's: re-targeting re-reads it anyway.
    writeHudDomain(alt_path, alt, -100);
    std::map<ConfigSection, std::string> sel;
    for (ConfigSection sec : allConfigSections()) sel[sec] = "default";
    sel[ConfigSection::k_hud] = "alt";
    writeActiveSelection(dir, sel);

    HotReloadOutput out = updateHotReload(s, k_t0 + k_hud_poll_interval_ns, cfg, dir);
    EXPECT_EQ(fs::path(s.hud_file_path), fs::path(alt_path));
    ASSERT_TRUE(out.hud_domain.has_value());
    EXPECT_EQ(out.hud_domain->hud_element_64, k_extra_text);
}

// --- updateHotReload: config lines ---

TEST(UpdateHotReload, ChangedConfigLinesReParseWithoutWaitingForThePoll) {
    std::string const dir = freshDir();
    GameConfig cfg;
    HotReloadState s = makeHotReloadState(cfg, dir, k_t0);
    std::size_t const before = s.hud_layout.elements.size();
    cfg.hud_element_64 = k_extra_text;
    (void)updateHotReload(s, k_t0, cfg, dir);
    EXPECT_EQ(s.hud_layout.elements.size(), before + 1);
    cfg.hud_element_64.clear();
    (void)updateHotReload(s, k_t0 + 1, cfg, dir);
    EXPECT_EQ(s.hud_layout.elements.size(), before);
}

TEST(UpdateHotReload, BrokenLineKeepsItsErrorInTheLayout) {
    std::string const dir = freshDir();
    GameConfig cfg;
    HotReloadState s = makeHotReloadState(cfg, dir, k_t0);
    cfg.hud_element_64 = "type=nonsense anchor=center offset=0,0";
    (void)updateHotReload(s, k_t0, cfg, dir);
    ASSERT_FALSE(s.hud_layout.errors.empty());
    bool found = false;
    for (auto const& e : s.hud_layout.errors) found = found || e.line_index == 63;
    EXPECT_TRUE(found);
    // Unchanged lines on the next call leave the error in place.
    (void)updateHotReload(s, k_t0 + 1, cfg, dir);
    EXPECT_FALSE(s.hud_layout.errors.empty());
}

TEST(UpdateHotReload, ChangedSpectatorLinesSetTheFlagOnce) {
    std::string const dir = freshDir();
    GameConfig cfg;
    cfg.spectator_element_1 = k_extra_text;
    HotReloadState s = makeHotReloadState(cfg, dir, k_t0);
    EXPECT_FALSE(updateHotReload(s, k_t0, cfg, dir).spectator_layout_changed);

    std::size_t const before = s.spectator_hud_layout.elements.size();
    cfg.spectator_element_1.clear();
    EXPECT_TRUE(updateHotReload(s, k_t0 + 1, cfg, dir).spectator_layout_changed);
    EXPECT_EQ(s.spectator_hud_layout.elements.size() + 1, before);
    EXPECT_FALSE(updateHotReload(s, k_t0 + 2, cfg, dir).spectator_layout_changed);
}

TEST(UpdateHotReload, PlayerLineChangeDoesNotSetTheSpectatorFlag) {
    std::string const dir = freshDir();
    GameConfig cfg;
    HotReloadState s = makeHotReloadState(cfg, dir, k_t0);
    cfg.hud_element_64 = k_extra_text;
    EXPECT_FALSE(updateHotReload(s, k_t0, cfg, dir).spectator_layout_changed);
}

TEST(UpdateHotReload, BrokenSpectatorLineKeepsItsError) {
    std::string const dir = freshDir();
    GameConfig cfg;
    HotReloadState s = makeHotReloadState(cfg, dir, k_t0);
    cfg.spectator_element_1 = "type=nonsense anchor=center offset=0,0";
    (void)updateHotReload(s, k_t0, cfg, dir);
    EXPECT_FALSE(s.spectator_hud_layout.errors.empty());
}

// --- teamless_spectator_hud_layout ---

// HudLayout has no operator==: elements compare by their serialized line (serializeHudElement
// round-trips a parsed element) and their enabled flag, errors by index and message.
void expectSameLayout(render::HudLayout const& got, render::HudLayout const& want) {
    ASSERT_EQ(got.elements.size(), want.elements.size());
    for (std::size_t i = 0; i < want.elements.size(); ++i) {
        EXPECT_EQ(render::serializeHudElement(got.elements[i]),
                  render::serializeHudElement(want.elements[i]))
            << i;
        EXPECT_EQ(got.elements[i].enabled, want.elements[i].enabled) << i;
    }
    ASSERT_EQ(got.errors.size(), want.errors.size());
    for (std::size_t i = 0; i < want.errors.size(); ++i) {
        EXPECT_EQ(got.errors[i].line_index, want.errors[i].line_index) << i;
        EXPECT_EQ(got.errors[i].message, want.errors[i].message) << i;
    }
}

void expectTeamlessInStep(HotReloadState const& s) {
    expectSameLayout(s.teamless_spectator_hud_layout,
                     render::teamlessSpectatorLayout(s.spectator_hud_layout));
}

TEST(MakeHotReloadState, TeamlessLayoutIsDerivedFromTheSpectatorLayout) {
    std::string const dir = freshDir();
    HotReloadState const s = makeHotReloadState(GameConfig{}, dir, k_t0);
    ASSERT_FALSE(s.spectator_hud_layout.elements.empty());
    expectTeamlessInStep(s);
}

TEST(UpdateHotReload, ChangedSpectatorLinesReDeriveTheTeamlessLayout) {
    std::string const dir = freshDir();
    GameConfig cfg;
    HotReloadState s = makeHotReloadState(cfg, dir, k_t0);
    cfg.spectator_element_2 =
        "type=player_list name=moved anchor=center offset=0,0 size=300,200 team=1 team_bg=1";
    cfg.spectator_element_3.clear();
    ASSERT_TRUE(updateHotReload(s, k_t0 + 1, cfg, dir).spectator_layout_changed);
    expectTeamlessInStep(s);
    bool found = false;
    for (render::HudElement const& e : s.teamless_spectator_hud_layout.elements) {
        if (e.name == "moved") {
            found = true;
            EXPECT_TRUE(e.enabled);
            EXPECT_EQ(e.team, 0);
        }
    }
    EXPECT_TRUE(found);
}

TEST(UpdateHotReload, UnchangedSpectatorLinesLeaveTheTeamlessLayoutUntouched) {
    std::string const dir = freshDir();
    GameConfig cfg;
    HotReloadState s = makeHotReloadState(cfg, dir, k_t0);
    // A sentinel only a re-derivation would overwrite.
    s.teamless_spectator_hud_layout.errors.push_back(render::HudParseError{99, "sentinel"});
    cfg.hud_element_64 = k_extra_text;
    ASSERT_FALSE(updateHotReload(s, k_t0 + 1, cfg, dir).spectator_layout_changed);
    ASSERT_FALSE(s.teamless_spectator_hud_layout.errors.empty());
    EXPECT_EQ(s.teamless_spectator_hud_layout.errors.back().message, "sentinel");
}

// --- layouts_generation ---

TEST(LayoutsGeneration, StartsAtOneAfterMake) {
    EXPECT_EQ(makeHotReloadState(GameConfig{}, freshDir(), k_t0).layouts_generation, 1U);
}

TEST(LayoutsGeneration, RisesByOnePerCallThatParsesALayoutAndNotOtherwise) {
    std::string const dir = freshDir();
    GameConfig cfg;
    HotReloadState s = makeHotReloadState(cfg, dir, k_t0);
    std::uint64_t generation = s.layouts_generation;

    (void)updateHotReload(s, k_t0, cfg, dir);
    (void)updateHotReload(s, k_t0 + k_hud_poll_interval_ns, cfg, dir);
    EXPECT_EQ(s.layouts_generation, generation) << "nothing changed";

    cfg.spectator_element_64 = k_extra_text;
    (void)updateHotReload(s, k_t0 + k_hud_poll_interval_ns, cfg, dir);
    EXPECT_EQ(s.layouts_generation, ++generation) << "spectator lines";

    cfg.hud_element_64 = k_extra_text;
    (void)updateHotReload(s, k_t0 + k_hud_poll_interval_ns, cfg, dir);
    EXPECT_EQ(s.layouts_generation, ++generation) << "player lines";

    cfg.spectator_element_64.clear();
    cfg.hud_element_64.clear();
    (void)updateHotReload(s, k_t0 + k_hud_poll_interval_ns, cfg, dir);
    EXPECT_EQ(s.layouts_generation, ++generation) << "both in one call";

    (void)updateHotReload(s, k_t0 + k_hud_poll_interval_ns, cfg, dir);
    EXPECT_EQ(s.layouts_generation, generation) << "unchanged again";
}

TEST(LayoutsGeneration, RisesByOneOnADiskEdit) {
    std::string const dir = freshDir();
    GameConfig cfg;
    writeHudDomain(defaultHudPath(dir), cfg, 0);
    HotReloadState s = makeHotReloadState(cfg, dir, k_t0);
    std::uint64_t const generation = s.layouts_generation;
    GameConfig edited;
    edited.hud_element_64 = k_extra_text;
    writeHudDomain(defaultHudPath(dir), edited, 10);
    (void)updateHotReload(s, k_t0 + k_hud_poll_interval_ns, cfg, dir);
    EXPECT_EQ(s.layouts_generation, generation + 1);
}

// --- updateHotReload: crosshair set ---

constexpr char const* k_one_line_crosshair =
    "type=line anchor=center offset=0,0 group=default from=-3,0 to=3,0 thickness=1\n";
constexpr char const* k_two_line_crosshair =
    "type=line anchor=center offset=0,0 group=default from=-3,0 to=3,0 thickness=1\n"
    "type=line anchor=center offset=0,0 group=default from=0,-3 to=0,3 thickness=1\n";

TEST(UpdateHotReload, LayoutNamingAnotherCrosshairLoadsThatSet) {
    std::string const dir = freshDir();
    GameConfig cfg;
    HotReloadState s = makeHotReloadState(cfg, dir, k_t0);
    std::string const path = (fs::path(dir) / crosshairFileName("other")).string();
    writeFile(path, k_two_line_crosshair, 0);

    // hud_element_1 is the first line, so this is the first enabled crosshair element.
    cfg.hud_element_1 = "type=crosshair anchor=center offset=0,0 file=other";
    (void)updateHotReload(s, k_t0, cfg, dir);
    EXPECT_EQ(s.crosshair_name, "other");
    EXPECT_EQ(fs::path(s.crosshair_path), fs::path(path));
    EXPECT_EQ(s.crosshair_set.elements.size(),
              render::parseCrosshairFile(k_two_line_crosshair).elements.size());
}

TEST(UpdateHotReload, EditedCrosshairFileReloadsOnThePoll) {
    std::string const dir = freshDir();
    GameConfig cfg;
    cfg.hud_element_1 = "type=crosshair anchor=center offset=0,0 file=other";
    std::string const path = (fs::path(dir) / crosshairFileName("other")).string();
    writeFile(path, k_one_line_crosshair, 0);
    std::size_t const one_line_count =
        render::parseCrosshairFile(k_one_line_crosshair).elements.size();
    std::size_t const two_line_count =
        render::parseCrosshairFile(k_two_line_crosshair).elements.size();
    ASSERT_NE(one_line_count, two_line_count);
    HotReloadState s = makeHotReloadState(cfg, dir, k_t0);
    ASSERT_EQ(s.crosshair_set.elements.size(), one_line_count);

    writeFile(path, k_two_line_crosshair, 10);
    (void)updateHotReload(s, k_t0 + k_hud_poll_interval_ns - 1, cfg, dir);
    EXPECT_EQ(s.crosshair_set.elements.size(), one_line_count);
    (void)updateHotReload(s, k_t0 + k_hud_poll_interval_ns, cfg, dir);
    EXPECT_EQ(s.crosshair_set.elements.size(), two_line_count);
}

TEST(UpdateHotReload, MissingNamedCrosshairFileLeavesTheSetEmpty) {
    std::string const dir = freshDir();
    GameConfig cfg;
    cfg.hud_element_1 = "type=crosshair anchor=center offset=0,0 file=other";
    std::string const path = (fs::path(dir) / crosshairFileName("other")).string();
    writeFile(path, k_one_line_crosshair, 0);
    HotReloadState s = makeHotReloadState(cfg, dir, k_t0);
    ASSERT_FALSE(s.crosshair_set.elements.empty());

    cfg.hud_element_1 = "type=crosshair anchor=center offset=0,0 file=absent";
    (void)updateHotReload(s, k_t0, cfg, dir);
    EXPECT_EQ(s.crosshair_name, "absent");
    EXPECT_TRUE(s.crosshair_set.elements.empty());
}

}  // namespace
}  // namespace unbound::shell
