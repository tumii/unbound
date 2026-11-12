#include "src/unbound/shell/map_load_notice.hpp"

#include <gtest/gtest.h>

#include <cstdint>
#include <string>
#include <vector>

namespace unbound::shell {
namespace {

constexpr std::int64_t k_t0 = 5'000'000'000;
constexpr std::int64_t k_frame = 16'000'000;

TEST(MapStemOf, StripsDirectoryAndExtension) { EXPECT_EQ(mapStemOf("maps/drop.fpsmap"), "drop"); }

TEST(MapStemOf, BareNameIsUnchanged) { EXPECT_EQ(mapStemOf("drop"), "drop"); }

TEST(MapStemOf, ExtensionWithoutDirectory) { EXPECT_EQ(mapStemOf("drop.fpsmap"), "drop"); }

TEST(MapStemOf, DirectoryWithoutExtension) { EXPECT_EQ(mapStemOf("maps/drop"), "drop"); }

TEST(MapStemOf, SeveralSlashesKeepTextAfterTheLast) {
    EXPECT_EQ(mapStemOf("a/b/maps/skatepark.fpsmap"), "skatepark");
}

TEST(MapStemOf, EmptyGivesEmpty) { EXPECT_EQ(mapStemOf(""), ""); }

TEST(MapStemOf, OnlyExtensionGivesEmpty) {
    EXPECT_EQ(mapStemOf(".fpsmap"), "");
    EXPECT_EQ(mapStemOf("maps/.fpsmap"), "");
}

TEST(MapLoadText, WithModeAppendsParenthesizedMode) {
    EXPECT_EQ(mapLoadText("maps/drop.fpsmap", "duel"), "loading drop (duel)");
}

TEST(MapLoadText, EmptyModeIsLoadingStemOnly) {
    EXPECT_EQ(mapLoadText("maps/drop.fpsmap", ""), "loading drop");
}

TEST(MapLoadText, NamesTheStemOfMapStemOf) {
    for (char const* name : {"a/b/skatepark.fpsmap", "drop", "maps/x"}) {
        EXPECT_EQ(mapLoadText(name, ""), "loading " + mapStemOf(name)) << name;
        EXPECT_EQ(mapLoadText(name, "ctf"), "loading " + mapStemOf(name) + " (ctf)") << name;
    }
}

TEST(StepMapLoad, DefaultStateIsEmpty) {
    MapLoadState const s;
    EXPECT_TRUE(s.pending.empty());
    EXPECT_FALSE(s.box_presented);
    EXPECT_FALSE(s.loaded_at_ns.has_value());
}

TEST(StepMapLoad, NoChangeDrawsAndLoadsNothing) {
    MapLoadState s;
    for (int i = 0; i < 5; ++i) {
        MapLoadFrame const f = stepMapLoad(s, "maps/drop.fpsmap", "maps/drop.fpsmap", k_t0 + i);
        EXPECT_FALSE(f.load_now);
        EXPECT_FALSE(f.draw_box);
        markMapLoadBoxPresented(s);
        EXPECT_FALSE(s.box_presented);
    }
}

TEST(StepMapLoad, ChangePresentedLoadHoldGone) {
    MapLoadState s;
    MapLoadFrame f = stepMapLoad(s, "maps/b.fpsmap", "maps/a.fpsmap", k_t0);
    EXPECT_TRUE(f.draw_box);
    EXPECT_FALSE(f.load_now);
    EXPECT_EQ(s.shown, "maps/b.fpsmap");
    markMapLoadBoxPresented(s);
    EXPECT_TRUE(s.box_presented);

    f = stepMapLoad(s, "maps/b.fpsmap", "maps/a.fpsmap", k_t0 + k_frame);
    EXPECT_TRUE(f.draw_box);
    EXPECT_TRUE(f.load_now);
    std::int64_t const t = k_t0 + 2 * k_frame;
    noteMapLoaded(s, t);
    EXPECT_TRUE(s.pending.empty());
    EXPECT_FALSE(s.box_presented);
    ASSERT_TRUE(s.loaded_at_ns.has_value());
    EXPECT_EQ(*s.loaded_at_ns, t);
    EXPECT_EQ(s.shown, "maps/b.fpsmap");

    f = stepMapLoad(s, "maps/b.fpsmap", "maps/b.fpsmap", t);
    EXPECT_TRUE(f.draw_box);
    EXPECT_FALSE(f.load_now);
    EXPECT_EQ(s.shown, "maps/b.fpsmap");

    f = stepMapLoad(s, "maps/b.fpsmap", "maps/b.fpsmap", t + k_map_load_box_hold_ns);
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
    std::string current = "maps/drop.fpsmap";  // the config map
    std::int64_t now = k_t0;
    int const frames = static_cast<int>(2 * k_map_load_box_hold_ns / k_frame);
    auto const log = runFrames(s, current, "maps/skatepark.fpsmap", frames, now);
    expectLoadOnceThenHoldThenGone(log);
    EXPECT_EQ(current, "maps/skatepark.fpsmap");
    EXPECT_EQ(mapLoadText(s.shown, "ctf"), "loading skatepark (ctf)");
}

TEST(MapLoadSmoke, MapChangeDuringPlay) {
    MapLoadState s;
    std::string current = "maps/drop.fpsmap";
    std::int64_t now = k_t0;
    int const frames = static_cast<int>(2 * k_map_load_box_hold_ns / k_frame);
    auto const quiet = runFrames(s, current, "maps/drop.fpsmap", 10, now);
    for (auto const& e : quiet) {
        EXPECT_FALSE(e.drew);
        EXPECT_FALSE(e.loaded);
    }
    auto const log = runFrames(s, current, "maps/skatepark.fpsmap", frames, now);
    expectLoadOnceThenHoldThenGone(log);
    EXPECT_EQ(current, "maps/skatepark.fpsmap");
}

}  // namespace
}  // namespace unbound::shell
