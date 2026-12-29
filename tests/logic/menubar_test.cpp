// SPDX-FileCopyrightText: 2026 Reion Wong <reionwong@gmail.com>
// SPDX-License-Identifier: BSD-3-Clause

#include <gtest/gtest.h>

#include <array>
#include <cstring>
#include <set>
#include <string>
#include <vector>

#include "pages/menubar/menubarmetrics.h"

using namespace settings::menubar;

namespace {

// What mori-compositor's menu bar gives for each control: the name org.cutefish.MenuBar's
// setControlShown takes, the key shell.conf remembers it under, and what the bar shows when
// nobody has said otherwise. Generated from src/shell/menubar/menu_bar.cpp (kControls), in
// the order the bar lays its cells out. If the shell's table moves without this one, these
// tests say so out loud rather than letting the page offer a control the bar ignores, hide a
// row for a mark the user cannot turn off, or show a switch on for a cell the bar does not
// draw.
struct Expected
{
    const char* name;
    const char* key;
    bool fallback;
};

const std::array<Expected, 10> kTable = {{
        {"status", "MenuBar/ShowStatus", true},
        {"sound", "MenuBar/ShowSound", true},
        {"brightness", "MenuBar/ShowBrightness", false},
        {"bluetooth", "MenuBar/ShowBluetooth", false},
        {"network", "MenuBar/ShowWiFi", true},
        {"network-speed", "MenuBar/ShowNetworkSpeed", false},
        {"battery", "MenuBar/ShowBattery", true},
        {"notifications", "MenuBar/ShowNotifications", true},
        {"theme", "MenuBar/ShowTheme", false},
        {"clock", "MenuBar/ShowClock", true},
}};

} // namespace

TEST(MenuBarControls, FollowTheShellNameForKeyAndDefault)
{
    ASSERT_EQ(kControls.size(), kTable.size());
    for (size_t i = 0; i < kTable.size(); ++i) {
        EXPECT_STREQ(kTable[i].name, kControls[i].name) << i;
        EXPECT_STREQ(kTable[i].key, kControls[i].key) << kTable[i].name;
        EXPECT_EQ(kTable[i].fallback, kControls[i].fallback) << kTable[i].name;
    }
}

// Two controls would be one control twice: the page would show two rows that turn the same
// cell off.
TEST(MenuBarControls, NamesAndKeysAreEachUsedOnce)
{
    std::vector<std::string> names;
    std::vector<std::string> keys;
    for (const Control& control : kControls) {
        names.emplace_back(control.name);
        keys.emplace_back(control.key);
    }
    EXPECT_EQ(std::set(names.begin(), names.end()).size(), names.size());
    EXPECT_EQ(std::set(keys.begin(), keys.end()).size(), keys.size());
}

// 1.2 and 1.3 sent "wifi" for the control this release calls "network", and the shell still
// answers that name. Nothing here may send it, because a Settings that asks for "wifi" while
// the page's own row is keyed "network" is a name kept for other programs, not one this page
// needs.
TEST(MenuBarControls, SendsCurrentNames)
{
    for (const Control& control : kControls)
        EXPECT_STRNE("wifi", control.name) << control.name;
}

TEST(MenuBarMetrics, RadiusRangeIsTheShell)
{
    EXPECT_EQ(0, kMinCornerRadius);
    EXPECT_EQ(20, kMaxCornerRadius);
    // Clamped, not wrapped or dropped: the shell pulls an out-of-range number from another
    // program to the nearest end it can draw, and the page has to show that.
    EXPECT_EQ(kMinCornerRadius, clampCornerRadius(-5));
    EXPECT_EQ(kMinCornerRadius, clampCornerRadius(0));
    EXPECT_EQ(8, clampCornerRadius(8));
    EXPECT_EQ(kMaxCornerRadius, clampCornerRadius(kMaxCornerRadius));
    EXPECT_EQ(kMaxCornerRadius, clampCornerRadius(60));
}

// 1.4's bar is a strip of glass across the top of the screen, so a config nobody wrote shows
// its band. The shell's own fallback is kDefaultBackgroundShown in menubar_metrics.h.
TEST(MenuBarMetrics, BandDefaultsOn)
{
    EXPECT_TRUE(kDefaultBackgroundShown);
    EXPECT_STREQ("MenuBar/ShowBackground", kBackgroundKey);
    EXPECT_STREQ("MenuBar/CornerRadius", kRadiusKey);
}
