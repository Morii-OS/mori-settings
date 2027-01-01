// SPDX-FileCopyrightText: 2026 Reion Wong <reionwong@gmail.com>
// SPDX-License-Identifier: BSD-3-Clause

#include <gtest/gtest.h>

#include <array>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <set>
#include <string>
#include <vector>

#include "pages/controlcenter/controlcentersettings.h"
#include "pages/controlcenter/controlcentermetrics.h"
#include "pages/menubar/menubarsettings.h"

using namespace settings::controlcenter;
using settings::ControlCenterSettings;
using settings::shellconfig::setPath;

namespace {

// What mori-compositor's Control Center gives for each card: the name its
// org.cutefish.ControlCenter's setCardShown takes and the key shell.conf remembers it under.
// Generated from src/shell/controlcenter/cards.h (kInfo), in the order the panel lays its
// modules out. If the shell's table moves without this one, these tests say so out loud rather
// than letting the page offer a card the panel does not have, or leave a card the panel has
// with no way back onto it.
struct Expected
{
    const char* name;
    const char* key;
};

const std::array<Expected, 17> kTable = {{
        {"wifi", "ControlCenter/ShowWiFi"},
        {"ethernet", "ControlCenter/ShowEthernet"},
        {"bluetooth", "ControlCenter/ShowBluetooth"},
        {"media", "ControlCenter/ShowMedia"},
        {"dark-mode", "ControlCenter/ShowDarkMode"},
        {"do-not-disturb", "ControlCenter/ShowDoNotDisturb"},
        {"camera", "ControlCenter/ShowCamera"},
        {"microphone", "ControlCenter/ShowMicrophone"},
        {"battery", "ControlCenter/ShowBattery"},
        {"night-shift", "ControlCenter/ShowNightShift"},
        {"screenshot", "ControlCenter/ShowScreenshot"},
        {"record", "ControlCenter/ShowRecord"},
        {"caffeine", "ControlCenter/ShowCaffeine"},
        {"brightness", "ControlCenter/ShowBrightness"},
        {"sound", "ControlCenter/ShowSound"},
        {"power", "ControlCenter/ShowPower"},
        {"device-users", "ControlCenter/ShowDeviceUsers"},
}};

} // namespace

TEST(ControlCenterCards, FollowTheShellNameForKey)
{
    ASSERT_EQ(kCards.size(), kTable.size());
    for (size_t i = 0; i < kTable.size(); ++i) {
        EXPECT_STREQ(kTable[i].name, kCards[i].name) << i;
        EXPECT_STREQ(kTable[i].key, kCards[i].key) << kTable[i].name;
    }
}

// Two cards would be one card twice: the page would show two rows that take the same module
// out of the panel.
TEST(ControlCenterCards, NamesAndKeysAreEachUsedOnce)
{
    std::vector<std::string> names;
    std::vector<std::string> keys;
    for (const Card& card : kCards) {
        names.emplace_back(card.name);
        keys.emplace_back(card.key);
    }
    EXPECT_EQ(std::set(names.begin(), names.end()).size(), names.size());
    EXPECT_EQ(std::set(keys.begin(), keys.end()).size(), keys.size());
}

// shell.conf holds [ControlCenter] groups with the prefix taken off - the toolkit splits a
// dotted key into a group and a key - so the model is read against a file of that shape,
// written by the panel itself or by anyone else who knows it.
class ControlCenterSettingsTest : public testing::Test
{
protected:
    void SetUp() override
    {
        char directory[] = "/tmp/settings-controlcenter-model-XXXXXX";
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

// A panel nobody configured holds every card, which is the only way the page can describe the
// desktop the user is looking at: the shipped Control Center is the whole set, and it is the
// system - not this page - that then leaves out what the machine cannot answer for.
TEST_F(ControlCenterSettingsTest, AnUnconfiguredPanelShowsEverything)
{
    write("");
    const ControlCenterSettings settings;
    for (size_t i = 0; i < kCards.size(); ++i)
        EXPECT_TRUE(settings.isCardShown(i)) << kCards[i].name;
}

TEST_F(ControlCenterSettingsTest, AStatedFileIsWhatTheModelReports)
{
    write("[ControlCenter]\nShowCamera=false\nShowPower=false\nShowMedia=true\n");
    const ControlCenterSettings settings;
    EXPECT_FALSE(settings.isCardShown(6));  // camera
    EXPECT_FALSE(settings.isCardShown(15));  // power
    EXPECT_TRUE(settings.isCardShown(3));  // media
    EXPECT_TRUE(settings.isCardShown(0));  // wifi, nobody spoke about it
}

// A file that talks about other groups is not the panel's business: the menu bar's own keys
// must not be read as cards, or a user who turned the battery off in the bar would find its
// card gone from the Control Center too.
TEST_F(ControlCenterSettingsTest, OtherGroupsDoNotBecomeCards)
{
    write("[MenuBar]\nShowCamera=false\nShowPower=false\n[General]\nShowMedia=false\n");
    const ControlCenterSettings settings;
    for (size_t i = 0; i < kCards.size(); ++i)
        EXPECT_TRUE(settings.isCardShown(i)) << kCards[i].name;
}
