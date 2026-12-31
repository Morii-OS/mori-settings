// SPDX-FileCopyrightText: 2026 Reion Wong <reionwong@gmail.com>
// SPDX-License-Identifier: BSD-3-Clause

#include <gtest/gtest.h>

#include <array>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <set>
#include <string>
#include <vector>

#include "pages/menubar/menubarsettings.h"
#include "pages/menubar/menubarmetrics.h"

using namespace settings::menubar;
using settings::MenuBarSettings;
using settings::shellconfig::setPath;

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

// The band's height and the gap between its marks are the shell's numbers too, with the
// shell's own range and the shell's own shipped defaults. A change there has to be made here
// as well, which is what these say when it is not.
TEST(MenuBarMetrics, HeightAndGapRangesAndDefaultsAreTheShell)
{
    EXPECT_STREQ("MenuBar/Height", kHeightKey);
    EXPECT_STREQ("MenuBar/IconGap", kIconGapKey);
    EXPECT_EQ(24, kMinHeight);
    EXPECT_EQ(48, kMaxHeight);
    EXPECT_EQ(32, kDefaultHeight);
    EXPECT_EQ(6, kMinIconGap);
    EXPECT_EQ(24, kMaxIconGap);
    EXPECT_EQ(12, kDefaultIconGap);
    // Clamped the same way the bar clamps it, so the page shows the band the desktop has.
    EXPECT_EQ(kMinHeight, clampHeight(-100));
    EXPECT_EQ(kMinHeight, clampHeight(kMinHeight));
    EXPECT_EQ(30, clampHeight(30));
    EXPECT_EQ(kMaxHeight, clampHeight(kMaxHeight));
    EXPECT_EQ(kMaxHeight, clampHeight(300));
    EXPECT_EQ(kMinIconGap, clampIconGap(0));
    EXPECT_EQ(kMinIconGap, clampIconGap(kMinIconGap));
    EXPECT_EQ(15, clampIconGap(15));
    EXPECT_EQ(kMaxIconGap, clampIconGap(kMaxIconGap));
    EXPECT_EQ(kMaxIconGap, clampIconGap(99));
    // The shipped defaults are inside the range they belong to, which is what lets the slider
    // start where the bar is.
    EXPECT_EQ(kDefaultHeight, clampHeight(kDefaultHeight));
    EXPECT_EQ(kDefaultIconGap, clampIconGap(kDefaultIconGap));
}

// shell.conf is [MenuBar] groups with the prefix taken off - the toolkit splits a dotted key
// into a group and a key - so the model is read against a file of that shape, written by the
// bar itself or by anyone else who knows it.
class MenuBarSettingsTest : public testing::Test
{
protected:
    void SetUp() override
    {
        char directory[] = "/tmp/settings-menubar-model-XXXXXX";
        m_directory = ::mkdtemp(directory);
        m_file = m_directory + "/shell.conf";
        setPath(m_file);
    }

    void TearDown() override
    {
        setPath({});
        std::error_code error;
        std::filesystem::remove_all(m_directory, error);
    }

    void write(const std::string& contents)
    {
        std::ofstream out(m_file);
        out << contents;
    }

    std::string m_directory;
    std::string m_file;
};

// A bar nobody configured: the model reports the shell's own fallbacks rather than its opinion,
// which is the only way the page can describe the desktop the user is looking at.
TEST_F(MenuBarSettingsTest, AnUnconfiguredBarIsTheShells)
{
    write("");
    const MenuBarSettings settings;
    for (std::size_t i = 0; i < kControls.size(); ++i)
        EXPECT_EQ(kControls[i].fallback, settings.isControlShown(i)) << kControls[i].name;
    EXPECT_TRUE(settings.isBackgroundShown());
    // Unset is not zero: only the page, which has a theme, can say what corners the bar draws.
    EXPECT_EQ(MenuBarSettings::kUnsetCornerRadius, settings.cornerRadius());
}

TEST_F(MenuBarSettingsTest, AStatedFileIsWhatTheModelReports)
{
    write("[MenuBar]\nShowBluetooth=true\nShowSound=false\nShowStatus=false\nCornerRadius=14\n"
                   "ShowBackground=false\n");
    const MenuBarSettings settings;
    EXPECT_TRUE(settings.isControlShown(3));  // bluetooth
    EXPECT_FALSE(settings.isControlShown(1));  // sound
    EXPECT_FALSE(settings.isControlShown(0));  // status
    EXPECT_EQ(14, settings.cornerRadius());
    EXPECT_FALSE(settings.isBackgroundShown());
}

// A number from another program is fitted to what the bar can draw, exactly as the bar fits it,
// so the page cannot show one corner while the shell draws another.
TEST_F(MenuBarSettingsTest, AValuePastTheRangeIsFitted)
{
    write("[MenuBar]\nCornerRadius=60\n");
    EXPECT_EQ(kMaxCornerRadius, MenuBarSettings().cornerRadius());
    write("[MenuBar]\nCornerRadius=-5\n");
    EXPECT_EQ(kMinCornerRadius, MenuBarSettings().cornerRadius());
}

// A file that talks about other groups is not the bar's business.
TEST_F(MenuBarSettingsTest, OtherGroupsDoNotBecomeControls)
{
    write("[General]\nShowBluetooth=true\nCornerRadius=2\n");
    const MenuBarSettings settings;
    EXPECT_FALSE(settings.isControlShown(3));
    EXPECT_EQ(MenuBarSettings::kUnsetCornerRadius, settings.cornerRadius());
}

// The height and the gap have no unset to report: the bar's fallback is a number of its own,
// so an unconfigured model says that number and the sliders can start where the bar is.
TEST_F(MenuBarSettingsTest, TheGeometryHasTheBarsOwnFallbacks)
{
    write("");
    const MenuBarSettings settings;
    EXPECT_EQ(kDefaultHeight, settings.height());
    EXPECT_EQ(kDefaultIconGap, settings.iconGap());
}

TEST_F(MenuBarSettingsTest, AStatedGeometryIsWhatTheModelReports)
{
    write("[MenuBar]\nHeight=44\nIconGap=20\n");
    const MenuBarSettings settings;
    EXPECT_EQ(44, settings.height());
    EXPECT_EQ(20, settings.iconGap());
}

// A number from another program is fitted exactly as the bar fits it, so the page cannot show
// one band and one row of marks while the shell draws another.
TEST_F(MenuBarSettingsTest, AGeometryValuePastTheRangeIsFitted)
{
    write("[MenuBar]\nHeight=400\nIconGap=0\n");
    const MenuBarSettings high;
    EXPECT_EQ(kMaxHeight, high.height());
    EXPECT_EQ(kMinIconGap, high.iconGap());
    write("[MenuBar]\nHeight=10\nIconGap=999\n");
    const MenuBarSettings low;
    EXPECT_EQ(kMinHeight, low.height());
    EXPECT_EQ(kMaxIconGap, low.iconGap());
}
