/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/shell/map_load_notice.hpp"

#include <gtest/gtest.h>

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "unbound/common/file_kinds.hpp"

namespace unbound::shell {
namespace {

constexpr std::int64_t k_t0 = 5'000'000'000;
constexpr std::int64_t k_frame = 16'000'000;

TEST(MapStemOf, StripsDirectoryAndExtension) {
    EXPECT_EQ(mapStemOf("maps/ubd_drop.map.ubd"), "ubd_drop");
}

TEST(MapStemOf, BareNameIsUnchanged) { EXPECT_EQ(mapStemOf("ubd_drop"), "ubd_drop"); }

TEST(MapStemOf, ExtensionWithoutDirectory) { EXPECT_EQ(mapStemOf("ubd_drop.map.ubd"), "ubd_drop"); }

TEST(MapStemOf, DirectoryWithoutExtension) { EXPECT_EQ(mapStemOf("maps/ubd_drop"), "ubd_drop"); }

TEST(MapStemOf, SeveralSlashesKeepTextAfterTheLast) {
    EXPECT_EQ(mapStemOf("a/b/maps/ubd_skatepark.map.ubd"), "ubd_skatepark");
}

TEST(MapStemOf, EmptyGivesEmpty) { EXPECT_EQ(mapStemOf(""), ""); }

TEST(MapStemOf, OnlyExtensionGivesEmpty) {
    EXPECT_EQ(mapStemOf(".map.ubd"), "");
    EXPECT_EQ(mapStemOf("maps/.map.ubd"), "");
}

TEST(MapStemOf, CutsAtABackslash) {
    EXPECT_EQ(mapStemOf("maps\\ubd_drop" + std::string(k_map_file_suffix)), "ubd_drop");
    EXPECT_EQ(mapStemOf("a/b\\ubd_drop"), "ubd_drop");
}

// The mapStemOfPath class list (unbound/common/file_kinds_test.cc), built from the suffix.
std::vector<std::string> mapPathClasses() {
    std::string const sfx(k_map_file_suffix);
    return {"maps/ubd_cave" + sfx,
            "maps\\ubd_drop" + sfx,
            "/abs/dir/x" + sfx,
            "ubd_drop",
            "",
            sfx,
            "a" + sfx + "x",
            "x.ubdmap",
            "maps/x.ubdmap",
            "x" + sfx + sfx};
}

TEST(MapStemOf, AgreesWithMapStemOfPath) {
    for (std::string const& p : mapPathClasses()) EXPECT_EQ(mapStemOf(p), mapStemOfPath(p)) << p;
}

TEST(MapLoadText, WithModeAppendsParenthesizedMode) {
    EXPECT_EQ(mapLoadText("maps/ubd_drop.map.ubd", "duel"), "loading ubd_drop (duel)");
}

TEST(MapLoadText, EmptyModeIsLoadingStemOnly) {
    EXPECT_EQ(mapLoadText("maps/ubd_drop.map.ubd", ""), "loading ubd_drop");
}

TEST(MapLoadText, NamesTheStemOfMapStemOf) {
    for (char const* name : {"a/b/ubd_skatepark.map.ubd", "ubd_drop", "maps/x"}) {
        EXPECT_EQ(mapLoadText(name, ""), "loading " + mapStemOf(name)) << name;
        EXPECT_EQ(mapLoadText(name, "ctf"), "loading " + mapStemOf(name) + " (ctf)") << name;
    }
}

TEST(StepMapLoad, DefaultStateIsEmpty) {
    MapLoadState const s;
    EXPECT_TRUE(s.pending.empty());
    EXPECT_FALSE(s.box_presented);
    EXPECT_FALSE(s.loaded_at_ns.has_value());
    EXPECT_TRUE(s.failed.empty());
}

TEST(StepMapLoad, NoChangeDrawsAndLoadsNothing) {
    MapLoadState s;
    for (int i = 0; i < 5; ++i) {
        MapLoadFrame const f =
            stepMapLoad(s, "maps/ubd_drop.map.ubd", "maps/ubd_drop.map.ubd", k_t0 + i);
        EXPECT_FALSE(f.load_now);
        EXPECT_FALSE(f.draw_box);
        markMapLoadBoxPresented(s);
        EXPECT_FALSE(s.box_presented);
    }
}

TEST(StepMapLoad, ChangePresentedLoadHoldGone) {
    MapLoadState s;
    MapLoadFrame f = stepMapLoad(s, "maps/b.map.ubd", "maps/a.map.ubd", k_t0);
    EXPECT_TRUE(f.draw_box);
    EXPECT_FALSE(f.load_now);
    EXPECT_EQ(s.shown, "maps/b.map.ubd");
    markMapLoadBoxPresented(s);
    EXPECT_TRUE(s.box_presented);

    f = stepMapLoad(s, "maps/b.map.ubd", "maps/a.map.ubd", k_t0 + k_frame);
    EXPECT_TRUE(f.draw_box);
    EXPECT_TRUE(f.load_now);
    std::int64_t const t = k_t0 + 2 * k_frame;
    noteMapLoaded(s, t);
    EXPECT_TRUE(s.pending.empty());
    EXPECT_FALSE(s.box_presented);
    ASSERT_TRUE(s.loaded_at_ns.has_value());
    EXPECT_EQ(*s.loaded_at_ns, t);
    EXPECT_EQ(s.shown, "maps/b.map.ubd");

    f = stepMapLoad(s, "maps/b.map.ubd", "maps/b.map.ubd", t);
    EXPECT_TRUE(f.draw_box);
    EXPECT_FALSE(f.load_now);
    EXPECT_EQ(s.shown, "maps/b.map.ubd");

    f = stepMapLoad(s, "maps/b.map.ubd", "maps/b.map.ubd", t + k_map_load_box_hold_ns);
    EXPECT_FALSE(f.draw_box);
    EXPECT_FALSE(f.load_now);
    EXPECT_FALSE(s.loaded_at_ns.has_value());
}

TEST(StepMapLoad, HoldBoundaryOneNanosecondBeforeAndAtTheEnd) {
    MapLoadState s;
    noteMapLoaded(s, k_t0);
    MapLoadFrame f = stepMapLoad(s, "m", "m", k_t0 + k_map_load_box_hold_ns - 1);
    EXPECT_TRUE(f.draw_box);
    EXPECT_FALSE(f.load_now);
    EXPECT_TRUE(s.loaded_at_ns.has_value());
    f = stepMapLoad(s, "m", "m", k_t0 + k_map_load_box_hold_ns);
    EXPECT_FALSE(f.draw_box);
    EXPECT_FALSE(f.load_now);
    EXPECT_FALSE(s.loaded_at_ns.has_value());
    f = stepMapLoad(s, "m", "m", k_t0 + k_map_load_box_hold_ns - 1);
    EXPECT_FALSE(f.draw_box) << "a cleared hold does not come back";
}

TEST(StepMapLoad, ChangeNeverPresentedNeverLoads) {
    MapLoadState s;
    for (int i = 0; i < 50; ++i) {
        MapLoadFrame const f = stepMapLoad(s, "b", "a", k_t0 + i * k_frame);
        EXPECT_TRUE(f.draw_box);
        EXPECT_FALSE(f.load_now);
    }
}

TEST(StepMapLoad, ChangeReplacedBeforeTheLoadRestartsForTheNewName) {
    MapLoadState s;
    (void)stepMapLoad(s, "b", "a", k_t0);
    markMapLoadBoxPresented(s);
    MapLoadFrame f = stepMapLoad(s, "c", "a", k_t0 + k_frame);
    EXPECT_TRUE(f.draw_box);
    EXPECT_FALSE(f.load_now);
    EXPECT_EQ(s.pending, "c");
    EXPECT_EQ(s.shown, "c");
    EXPECT_FALSE(s.box_presented);
    markMapLoadBoxPresented(s);
    f = stepMapLoad(s, "c", "a", k_t0 + 2 * k_frame);
    EXPECT_TRUE(f.draw_box);
    EXPECT_TRUE(f.load_now);
}

TEST(StepMapLoad, ChangeDuringHoldRestartsWithBoxFirst) {
    MapLoadState s;
    noteMapLoaded(s, k_t0);
    s.shown = "b";
    MapLoadFrame f = stepMapLoad(s, "c", "b", k_t0 + k_frame);
    EXPECT_TRUE(f.draw_box);
    EXPECT_FALSE(f.load_now);
    EXPECT_EQ(s.shown, "c");
    EXPECT_FALSE(s.loaded_at_ns.has_value());
    markMapLoadBoxPresented(s);
    f = stepMapLoad(s, "c", "b", k_t0 + 2 * k_frame);
    EXPECT_TRUE(f.load_now);
}

TEST(StepMapLoad, ReplayEmptyAnnouncedClearsPendingAndNeverLoads) {
    MapLoadState s;
    (void)stepMapLoad(s, "b", "a", k_t0);
    markMapLoadBoxPresented(s);
    MapLoadFrame f = stepMapLoad(s, "", "a", k_t0 + k_frame);
    EXPECT_FALSE(f.load_now);
    EXPECT_FALSE(f.draw_box);
    EXPECT_TRUE(s.pending.empty());
    EXPECT_FALSE(s.box_presented);
    for (int i = 2; i < 10; ++i) {
        f = stepMapLoad(s, "", "a", k_t0 + i * k_frame);
        markMapLoadBoxPresented(s);
        EXPECT_FALSE(f.load_now);
        EXPECT_FALSE(f.draw_box);
    }
}

TEST(StepMapLoad, ReplayEmptyAnnouncedKeepsARunningHold) {
    MapLoadState s;
    noteMapLoaded(s, k_t0);
    EXPECT_TRUE(stepMapLoad(s, "", "a", k_t0 + 1).draw_box);
    EXPECT_FALSE(stepMapLoad(s, "", "a", k_t0 + k_map_load_box_hold_ns).draw_box);
}

TEST(MarkMapLoadBoxPresented, WithoutPendingDoesNothing) {
    MapLoadState s;
    markMapLoadBoxPresented(s);
    EXPECT_FALSE(s.box_presented);
}

// Smoke: the app's frame loop over the three functions. `current` is what is loaded; a load
// happens only when load_now says so. Criterion 1: every load follows an earlier frame that
// presented the box for the same pending name.
struct FrameLog {
    bool drew = false;
    bool loaded = false;
};

std::vector<FrameLog> runFrames(MapLoadState& s, std::string& current, std::string const& announced,
                                int frames, std::int64_t& now) {
    std::vector<FrameLog> log;
    std::string presented_for;
    for (int i = 0; i < frames; ++i, now += k_frame) {
        std::string const pending_before = s.pending;
        MapLoadFrame const f = stepMapLoad(s, announced, current, now);
        FrameLog entry;
        if (f.load_now) {
            EXPECT_FALSE(presented_for.empty()) << "load without a presented box, frame " << i;
            EXPECT_EQ(presented_for, s.pending) << "frame " << i;
            current = announced;
            noteMapLoaded(s, now);
            entry.loaded = true;
        }
        if (f.draw_box) {
            entry.drew = true;
            if (!s.pending.empty()) presented_for = s.pending;
            markMapLoadBoxPresented(s);
        }
        log.push_back(entry);
    }
    return log;
}

void expectLoadOnceThenHoldThenGone(std::vector<FrameLog> const& log) {
    int loads = 0;
    std::size_t load_frame = log.size();
    for (std::size_t i = 0; i < log.size(); ++i) {
        if (log[i].loaded) {
            ++loads;
            load_frame = i;
        }
    }
    ASSERT_EQ(loads, 1);
    EXPECT_GE(load_frame, 1U);
    for (std::size_t i = 0; i <= load_frame; ++i) EXPECT_TRUE(log[i].drew) << i;
    EXPECT_TRUE(log[load_frame + 1].drew) << "hold after the load";
    EXPECT_FALSE(log.back().drew) << "box gone after the hold";
}

TEST(MapLoadSmoke, JoinToAHostOnAnotherMapThanTheConfigMap) {
    MapLoadState s;
    std::string current = "maps/ubd_drop.map.ubd";  // the config map
    std::int64_t now = k_t0;
    int const frames = static_cast<int>(2 * k_map_load_box_hold_ns / k_frame);
    auto const log = runFrames(s, current, "maps/ubd_skatepark.map.ubd", frames, now);
    expectLoadOnceThenHoldThenGone(log);
    EXPECT_EQ(current, "maps/ubd_skatepark.map.ubd");
    EXPECT_EQ(mapLoadText(s.shown, "ctf"), "loading ubd_skatepark (ctf)");
}

TEST(MapLoadSmoke, MapChangeDuringPlay) {
    MapLoadState s;
    std::string current = "maps/ubd_drop.map.ubd";
    std::int64_t now = k_t0;
    int const frames = static_cast<int>(2 * k_map_load_box_hold_ns / k_frame);
    auto const quiet = runFrames(s, current, "maps/ubd_drop.map.ubd", 10, now);
    for (auto const& e : quiet) {
        EXPECT_FALSE(e.drew);
        EXPECT_FALSE(e.loaded);
    }
    auto const log = runFrames(s, current, "maps/ubd_skatepark.map.ubd", frames, now);
    expectLoadOnceThenHoldThenGone(log);
    EXPECT_EQ(current, "maps/ubd_skatepark.map.ubd");
}

// stepSessionMapLoad: the session thread's own load drives the box.

constexpr char k_x[] = "maps/ubd_skatepark.map.ubd";
constexpr char k_y[] = "maps/ubd_rabbit_hole.map.ubd";
constexpr char k_cur[] = "maps/ubd_drop.map.ubd";

void expectMatchesStepMapLoad(MapLoadState const& start, std::string_view loading,
                              std::string_view announced, std::string_view current,
                              std::int64_t now) {
    MapLoadState a = start;
    MapLoadState b = start;
    MapLoadFrame const fa = stepSessionMapLoad(a, loading, announced, current, now);
    MapLoadFrame const fb = stepMapLoad(b, announced, current, now);
    EXPECT_EQ(fa.load_now, fb.load_now);
    EXPECT_EQ(fa.draw_box, fb.draw_box);
    EXPECT_EQ(a.pending, b.pending);
    EXPECT_EQ(a.box_presented, b.box_presented);
    EXPECT_EQ(a.loaded_at_ns, b.loaded_at_ns);
    EXPECT_EQ(a.shown, b.shown);
    EXPECT_EQ(a.failed, b.failed);
}

// Idle, pending unpresented, pending presented, holding, failed: the states stepMapLoad branches
// on.
std::vector<MapLoadState> branchStates() {
    MapLoadState idle;
    MapLoadState pending_unpresented;
    pending_unpresented.pending = k_x;
    pending_unpresented.shown = k_x;
    MapLoadState pending_presented = pending_unpresented;
    pending_presented.box_presented = true;
    MapLoadState holding;
    holding.shown = k_x;
    holding.loaded_at_ns = k_t0;
    MapLoadState failed;
    failed.shown = k_x;
    failed.failed = k_x;
    return {idle, pending_unpresented, pending_presented, holding, failed};
}

TEST(StepSessionMapLoad, EmptyLoadingMatchesStepMapLoadInEveryBranch) {
    for (MapLoadState const& st : branchStates()) {
        expectMatchesStepMapLoad(st, "", k_cur, k_cur, k_t0 + k_frame);
        expectMatchesStepMapLoad(st, "", "", k_cur, k_t0 + k_frame);
        expectMatchesStepMapLoad(st, "", k_cur, k_cur, k_t0 + k_map_load_box_hold_ns);
        expectMatchesStepMapLoad(st, "", k_x, k_cur, k_t0 + k_frame);
        expectMatchesStepMapLoad(st, "", k_y, k_cur, k_t0 + k_frame);
    }
}

TEST(StepSessionMapLoad, LoadingEqualToCurrentMatchesStepMapLoad) {
    for (MapLoadState const& st : branchStates()) {
        expectMatchesStepMapLoad(st, k_cur, k_cur, k_cur, k_t0 + k_frame);
        expectMatchesStepMapLoad(st, k_cur, k_x, k_cur, k_t0 + k_frame);
        expectMatchesStepMapLoad(st, k_cur, k_y, k_cur, k_t0 + k_frame);
    }
}

TEST(StepSessionMapLoad, LoadingDrawsTheBoxAndNeverLoadsOverManyFrames) {
    MapLoadState s;
    std::int64_t now = k_t0;
    for (int i = 0; i < 100; ++i, now += k_frame) {
        MapLoadFrame const f = stepSessionMapLoad(s, k_x, k_cur, k_cur, now);
        EXPECT_TRUE(f.draw_box) << i;
        EXPECT_FALSE(f.load_now) << i;
        EXPECT_EQ(s.shown, k_x);
        markMapLoadBoxPresented(s);
        EXPECT_TRUE(s.box_presented) << i;
    }
}

TEST(StepSessionMapLoad, AnnouncedEqualToLoadingStillDoesNotLoad) {
    MapLoadState s;
    std::int64_t now = k_t0;
    for (int i = 0; i < 5; ++i, now += k_frame) {
        MapLoadFrame const f = stepSessionMapLoad(s, k_x, k_x, k_cur, now);
        EXPECT_TRUE(f.draw_box) << i;
        EXPECT_FALSE(f.load_now) << i;
        markMapLoadBoxPresented(s);
    }
}

TEST(StepSessionMapLoad, HandOverLoadsInTheFirstFrameAfterLoadingClearsThenHolds) {
    MapLoadState s;
    std::int64_t now = k_t0;
    for (int i = 0; i < 3; ++i, now += k_frame) {
        (void)stepSessionMapLoad(s, k_x, k_cur, k_cur, now);
        markMapLoadBoxPresented(s);
    }
    MapLoadFrame const f = stepSessionMapLoad(s, "", k_x, k_cur, now);
    EXPECT_TRUE(f.load_now);
    EXPECT_TRUE(f.draw_box);
    markMapLoadBoxPresented(s);
    std::int64_t const loaded_at = now;
    noteMapLoaded(s, loaded_at);

    MapLoadFrame const during = stepSessionMapLoad(s, "", k_x, k_x, loaded_at + k_frame);
    EXPECT_TRUE(during.draw_box);
    EXPECT_FALSE(during.load_now);
    EXPECT_EQ(s.shown, k_x);
    EXPECT_TRUE(
        stepSessionMapLoad(s, "", k_x, k_x, loaded_at + k_map_load_box_hold_ns - 1).draw_box);
    MapLoadFrame const gone =
        stepSessionMapLoad(s, "", k_x, k_x, loaded_at + k_map_load_box_hold_ns);
    EXPECT_FALSE(gone.draw_box);
    EXPECT_FALSE(gone.load_now);
}

TEST(StepSessionMapLoad, FailedSessionLoadDropsTheBoxWithoutAHold) {
    MapLoadState s;
    std::int64_t now = k_t0;
    for (int i = 0; i < 3; ++i, now += k_frame) {
        (void)stepSessionMapLoad(s, k_x, k_cur, k_cur, now);
        markMapLoadBoxPresented(s);
    }
    MapLoadFrame const f = stepSessionMapLoad(s, "", k_cur, k_cur, now);
    EXPECT_FALSE(f.draw_box);
    EXPECT_FALSE(f.load_now);
    EXPECT_TRUE(s.pending.empty());
    EXPECT_FALSE(stepSessionMapLoad(s, "", k_cur, k_cur, now + k_frame).draw_box);
}

TEST(StepSessionMapLoad, NewLoadingReplacesTheOldOne) {
    MapLoadState s;
    (void)stepSessionMapLoad(s, k_x, k_cur, k_cur, k_t0);
    markMapLoadBoxPresented(s);
    ASSERT_TRUE(s.box_presented);
    MapLoadFrame const f = stepSessionMapLoad(s, k_y, k_cur, k_cur, k_t0 + k_frame);
    EXPECT_TRUE(f.draw_box);
    EXPECT_FALSE(f.load_now);
    EXPECT_EQ(s.pending, k_y);
    EXPECT_EQ(s.shown, k_y);
    EXPECT_FALSE(s.box_presented);
}

TEST(StepSessionMapLoad, LoadingDuringAHoldClearsTheHold) {
    MapLoadState s;
    s.shown = k_x;
    s.loaded_at_ns = k_t0;
    MapLoadFrame const f = stepSessionMapLoad(s, k_y, k_x, k_x, k_t0 + k_frame);
    EXPECT_TRUE(f.draw_box);
    EXPECT_FALSE(f.load_now);
    EXPECT_FALSE(s.loaded_at_ns.has_value());
    EXPECT_EQ(s.shown, k_y);
}

// --- a load that fails ---

// `name` is announced, its box presented and its load run, which fails.
void failTheLoadOf(MapLoadState& s, std::string_view name, std::int64_t now) {
    EXPECT_FALSE(stepMapLoad(s, name, k_cur, now).load_now);
    markMapLoadBoxPresented(s);
    ASSERT_TRUE(stepMapLoad(s, name, k_cur, now + k_frame).load_now);
    noteMapLoadFailed(s);
}

// How many of `frames` frames load `announced` when every load fails and the box is presented
// whenever it is drawn.
int loadsOver(MapLoadState& s, std::string_view announced, int frames, std::int64_t now) {
    int loads = 0;
    for (int i = 0; i < frames; ++i, now += k_frame) {
        MapLoadFrame const f = stepSessionMapLoad(s, "", announced, k_cur, now);
        if (f.draw_box) markMapLoadBoxPresented(s);
        if (!f.load_now) continue;
        ++loads;
        noteMapLoadFailed(s);
    }
    return loads;
}

TEST(NoteMapLoadFailed, KeepsTheNameAndDropsTheBoxAndTheHold) {
    MapLoadState s;
    s.pending = k_x;
    s.box_presented = true;
    s.loaded_at_ns = k_t0;
    noteMapLoadFailed(s);
    EXPECT_EQ(s.failed, k_x);
    EXPECT_TRUE(s.pending.empty());
    EXPECT_FALSE(s.box_presented);
    EXPECT_FALSE(s.loaded_at_ns.has_value());
}

TEST(NoteMapLoadFailed, WithoutAPendingNameNothingHappens) {
    MapLoadState s;
    s.shown = k_x;
    s.failed = k_y;
    s.loaded_at_ns = k_t0;
    noteMapLoadFailed(s);
    EXPECT_TRUE(s.pending.empty());
    EXPECT_FALSE(s.box_presented);
    EXPECT_EQ(s.shown, k_x);
    EXPECT_EQ(s.failed, k_y);
    EXPECT_EQ(s.loaded_at_ns, std::optional<std::int64_t>(k_t0));
}

TEST(StepMapLoad, AFailedNameIsNeitherLoadedNorDrawnWhileItStaysAnnounced) {
    MapLoadState s;
    ASSERT_NO_FATAL_FAILURE(failTheLoadOf(s, k_x, k_t0));
    for (int i = 2; i < 200; ++i) {
        MapLoadFrame const f = stepMapLoad(s, k_x, k_cur, k_t0 + i * k_frame);
        markMapLoadBoxPresented(s);
        ASSERT_FALSE(f.load_now) << i;
        ASSERT_FALSE(f.draw_box) << i;
        ASSERT_TRUE(s.pending.empty()) << i;
    }
}

// An empty name, the loaded map or another one in between makes the failed name a new announcement:
// its box first, then one load.
TEST(StepMapLoad, AFailedNameIsTriedAgainOnceAfterAnythingElseWasAnnounced) {
    for (std::string_view const between :
         {std::string_view{}, std::string_view{k_cur}, std::string_view{k_y}}) {
        SCOPED_TRACE(between);
        MapLoadState s;
        ASSERT_NO_FATAL_FAILURE(failTheLoadOf(s, k_x, k_t0));
        (void)stepMapLoad(s, between, k_cur, k_t0 + 2 * k_frame);
        EXPECT_TRUE(s.failed.empty());
        MapLoadFrame const again = stepMapLoad(s, k_x, k_cur, k_t0 + 3 * k_frame);
        EXPECT_TRUE(again.draw_box);
        EXPECT_FALSE(again.load_now);
        markMapLoadBoxPresented(s);
        EXPECT_EQ(loadsOver(s, k_x, 50, k_t0 + 4 * k_frame), 1);
    }
}

TEST(StepSessionMapLoad, ASessionLoadOfTheFailedNameLetsItsAnnouncementLoadOnce) {
    MapLoadState s;
    ASSERT_NO_FATAL_FAILURE(failTheLoadOf(s, k_x, k_t0));
    MapLoadFrame const loading = stepSessionMapLoad(s, k_x, k_cur, k_cur, k_t0 + 2 * k_frame);
    EXPECT_TRUE(loading.draw_box);
    EXPECT_FALSE(loading.load_now);
    EXPECT_TRUE(s.failed.empty());
    markMapLoadBoxPresented(s);
    EXPECT_EQ(loadsOver(s, k_x, 50, k_t0 + 3 * k_frame), 1);
}

// `loading` equal to the loaded map is no load either.
TEST(StepSessionMapLoad, WithoutASessionLoadAFailedNameStaysFailed) {
    MapLoadState s;
    ASSERT_NO_FATAL_FAILURE(failTheLoadOf(s, k_x, k_t0));
    for (std::string_view const loading : {std::string_view{}, std::string_view{k_cur}}) {
        MapLoadFrame const f = stepSessionMapLoad(s, loading, k_x, k_cur, k_t0 + 2 * k_frame);
        EXPECT_FALSE(f.load_now);
        EXPECT_FALSE(f.draw_box);
        EXPECT_EQ(s.failed, k_x);
    }
}

}  // namespace
}  // namespace unbound::shell
