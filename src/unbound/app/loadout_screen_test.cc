#include "src/unbound/app/loadout_screen.hpp"

#include <cstddef>

#include "gtest/gtest.h"
#include "src/unbound/app/loadout_config.hpp"
#include "src/unbound/config/game_config.hpp"
#include "src/unbound/physics/loadout.hpp"
#include "src/unbound/physics/suit.hpp"

// LoadoutScreen/openLoadoutScreen only -- drawLoadoutScreen is an ImGui window and is exercised by
// playtest instead (see the plan's Test contract).
namespace unbound::app {
namespace {

TEST(OpenLoadoutScreenTest, SeedsAllNineRowsFromConfigAndOpensClean) {
    GameConfig config;
    config.loadout_5_name = "Ambusher";
    config.loadout_5_suit = "heavy";
    config.loadout_5_sidearm = "shotgun";
    config.loadout_5_large = "mortar";

    LoadoutScreen screen;
    screen.dirty = true;  // leftover state from a previous open -- must be cleared
    openLoadoutScreen(&screen, config);

    EXPECT_TRUE(screen.open);
    EXPECT_FALSE(screen.dirty);
    for (int i = 1; i <= 9; ++i) {
        LoadoutScreenRow const& row = screen.rows[static_cast<std::size_t>(i - 1)];
        EXPECT_EQ(row.name, loadoutName(config, i)) << "index " << i;
        Loadout const expected = loadoutFromConfig(config, i);
        EXPECT_EQ(row.loadout.suit, expected.suit) << "index " << i;
        for (std::size_t s = 0; s < k_inventory_slot_count; ++s) {
            EXPECT_EQ(row.loadout.weapons[s], expected.weapons[s])
                << "index " << i << " slot " << s;
        }
    }

    LoadoutScreenRow const& ambusher = screen.rows[4];
    EXPECT_EQ(ambusher.name, "Ambusher");
    EXPECT_EQ(ambusher.loadout.suit, SuitType::k_heavy);
    EXPECT_EQ(ambusher.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_large)],
              WeaponType::k_mortar);
}

}  // namespace
}  // namespace unbound::app
