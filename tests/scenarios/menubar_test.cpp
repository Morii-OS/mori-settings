// SPDX-FileCopyrightText: 2026 Reion Wong <reionwong@gmail.com>
// SPDX-License-Identifier: BSD-3-Clause

#include <gtest/gtest.h>

#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <string>
#include <utility>
#include <vector>

#include "pages/menubar/menubarsettings.h"
#include "scenario.h"
#include "service_thread.h"
#include "ui/switch.h"
#include "ui/theme.h"
#include "widgets/card.h"
#include "widgets/listrow.h"
#include "widgets/sliderrow.h"

using namespace cutefish::base;
using namespace cutefish::ui;
using settings::Card;
using settings::ListRow;
using settings::SliderRow;
using settings::testing::ServiceThread;

namespace {

struct FakeMenuBar
{
    std::mutex mutex;
    std::vector<std::pair<std::string, bool>> controls;
    std::vector<int> radii;
    std::vector<int> heights;
    std::vector<int> gaps;
    std::vector<bool> backgrounds;
};

// Starts a menu bar for a test that needs one, answering the six methods the page sends.
std::unique_ptr<ServiceThread> serveMenuBar(FakeMenuBar& fake)
{
    auto service = std::make_unique<ServiceThread>(
            "org.cutefish.MenuBar", [&fake](dbus::Connection& bus) {
                auto object = std::make_shared<dbus::Object>(&bus, "/MenuBar", "org.cutefish.MenuBar");
                object->addMethod("setControlShown", [&fake](const std::string& control, bool shown) {
                    std::lock_guard guard(fake.mutex);
                    fake.controls.emplace_back(control, shown);
                });
                object->addMethod("setBackgroundShown", [&fake](bool shown) {
                    std::lock_guard guard(fake.mutex);
                    fake.backgrounds.push_back(shown);
                });
                object->addMethod("setCornerRadius", [&fake](int32_t radius) {
                    std::lock_guard guard(fake.mutex);
                    fake.radii.push_back(int(radius));
                });
                object->addMethod("setHeight", [&fake](int32_t height) {
                    std::lock_guard guard(fake.mutex);
                    fake.heights.push_back(int(height));
                });
                object->addMethod("setIconGap", [&fake](int32_t gap) {
                    std::lock_guard guard(fake.mutex);
                    fake.gaps.push_back(int(gap));
                });
                object->publish();
                return object;
            });
    if (!service->start())
        return nullptr;
    return service;
}

// The shell's own file, written before the page reads it, and put back afterwards. The page
// reads the bar's config when it is built - and it is built on every visit - so this is how
// a page is shown a bar the user, or another program, already configured.
//
// The file is named through settings::shellconfig::setPath rather than XDG_CONFIG_HOME: the
// toolkit does not read the XDG variables - paths.h says so, and home() is a cached getpwuid
// answer - so an environment this test set would have left the page reading the session's real
// shell.conf, and every expectation below would depend on how the build machine's desktop was
// configured.
class ShellConfigTest : public testing::Test
{
protected:
    static void SetUpTestSuite()
    {
        char directory[] = "/tmp/settings-menubar-config-XXXXXX";
        s_directory = ::mkdtemp(directory);
        ASSERT_FALSE(s_directory.empty());
        settings::shellconfig::setPath(path());
        clear();
    }

    static void TearDownTestSuite()
    {
        settings::shellconfig::setPath({});
        std::error_code error;
        std::filesystem::remove_all(s_directory, error);
    }

    static void write(const std::string& contents)
    {
        std::ofstream file(path());
        file << contents;
    }

    static void clear() { std::filesystem::remove(path()); }

    void reveal(TestDriver& driver, const std::string& name)
    {
        ASSERT_TRUE(scrollTo(driver, "page:menubar", name)) << name;
    }

private:
    static std::string path() { return s_directory + "/shell.conf"; }

    inline static std::string s_directory;
};

// A row's switch, named after its row, as every switch on the page is.
const Switch* switchOf(TestDriver& driver, const std::string& control)
{
    return driver.find<Switch>("menubar:" + control + "Switch");
}

bool isOn(TestDriver& driver, const std::string& control)
{
    const Switch* controlSwitch = switchOf(driver, control);
    EXPECT_NE(controlSwitch, nullptr) << control;
    return controlSwitch && controlSwitch->isChecked();
}

// The controls, in the order the bar lays them out.
const char* const kControls[] = {"status",       "sound",  "brightness", "bluetooth", "network",
                                 "network-speed", "battery", "notifications", "theme", "clock"};

} // namespace

TEST_F(ShellConfigTest, ListsEveryControlTheBarHas)
{
    Scenario scenario("menubar");
    TestDriver& driver = scenario.driver;
    for (const char* control : kControls) {
        const std::string name = std::string("menubar:") + control;
        reveal(driver, name);
        EXPECT_TRUE(driver.shows(name)) << control;
        EXPECT_NE(switchOf(driver, control), nullptr) << control;
    }
    EXPECT_TRUE(driver.shows("menubar:cornerRadius"));
    EXPECT_TRUE(driver.shows("menubar:background"));
    reveal(driver, "menubar:height");
    EXPECT_TRUE(driver.shows("menubar:height"));
    reveal(driver, "menubar:iconGap");
    EXPECT_TRUE(driver.shows("menubar:iconGap"));
    reveal(driver, "menubar:note");
    EXPECT_TRUE(driver.shows("menubar:note"));
}

// The rows are the bar's cells, so they are the bar's order: someone reading the list finds
// the marks going by in the same order they see them across the top of the screen.
TEST_F(ShellConfigTest, RowsAreInTheBarsOwnOrder)
{
    Scenario scenario("menubar");
    const Card* card = scenario.driver.find<Card>("menubar:items");
    ASSERT_NE(card, nullptr);
    std::vector<std::string> names;
    for (const auto& child : card->children()) {
        if (const ListRow* row = dynamic_cast<const ListRow*>(child.get()))
            names.push_back(row->name());
    }
    std::vector<std::string> wanted;
    for (const char* control : kControls)
        wanted.emplace_back(std::string("menubar:") + control);
    EXPECT_EQ(names, wanted);
}

// A bar nobody configured is the bar 1.4 draws: the marks every machine has are on, and the
// four that need a device, an interface or a choice are off. These are the shell's own
// fallbacks, so the page describes the desktop the user is looking at rather than its own
// opinion.
TEST_F(ShellConfigTest, ShowsTheBarsOwnDefaults)
{
    Scenario scenario("menubar");
    TestDriver& driver = scenario.driver;
    for (const char* control : {"status", "sound", "network", "battery", "notifications", "clock"}) {
        reveal(driver, std::string("menubar:") + control);
        EXPECT_TRUE(isOn(driver, control)) << control;
    }
    for (const char* control : {"brightness", "bluetooth", "network-speed", "theme"}) {
        reveal(driver, std::string("menubar:") + control);
        EXPECT_FALSE(isOn(driver, control)) << control;
    }
    // The band is on, because 1.4's bar is a strip of glass across the top.
    EXPECT_TRUE(isOn(driver, "background"));
}

// What the bar was told is what the page offers, including what this page never set.
TEST_F(ShellConfigTest, ShowsWhatTheBarWasTold)
{
    write("[MenuBar]\nShowBluetooth=true\nShowSound=false\nCornerRadius=14\n");
    Scenario scenario("menubar");
    TestDriver& driver = scenario.driver;
    reveal(driver, "menubar:bluetooth");
    EXPECT_TRUE(isOn(driver, "bluetooth"));
    EXPECT_FALSE(isOn(driver, "sound"));
    const SliderRow* radius = driver.find<SliderRow>("menubar:cornerRadius");
    ASSERT_NE(radius, nullptr);
    EXPECT_DOUBLE_EQ(14, radius->value());
}

// A number past what the bar can draw is shown as the nearest thing it can draw, which is
// what the bar itself draws, so the page and the desktop agree about the corners on screen.
TEST_F(ShellConfigTest, AFittedValueIsShownRatherThanTheOneWritten)
{
    write("[MenuBar]\nCornerRadius=60\n");
    Scenario scenario("menubar");
    const SliderRow* radius = scenario.driver.find<SliderRow>("menubar:cornerRadius");
    ASSERT_NE(radius, nullptr);
    EXPECT_DOUBLE_EQ(20, radius->value());
}

TEST_F(ShellConfigTest, AnUnsetRadiusIsTheThemesOwn)
{
    clear();
    Scenario scenario("menubar");
    const SliderRow* radius = scenario.driver.find<SliderRow>("menubar:cornerRadius");
    ASSERT_NE(radius, nullptr);
    // Not zero: an unset key is the bar falling back to the theme, and a page showing 0 would
    // say the corners are square about a band whose corners are not.
    EXPECT_GT(radius->value(), 0);
    EXPECT_DOUBLE_EQ(Theme::current().smallRadius, radius->value());
}

TEST_F(ShellConfigTest, AClickOnAnAvailableRowTellsTheMenuBar)
{
    if (!settings::testing::hasSessionBus())
        GTEST_SKIP() << "no session bus";
    clear();
    FakeMenuBar fake;
    std::unique_ptr<ServiceThread> service = serveMenuBar(fake);
    ASSERT_NE(service, nullptr);

    Scenario scenario("menubar");
    TestDriver& driver = scenario.driver;
    // The private bus has no BlueZ and no brightness service, so those rows are greyed out and
    // take no clicks; the clock, which needs no hardware, does.
    for (const char* control : {"bluetooth", "brightness"}) {
        const std::string name = std::string("menubar:") + control;
        reveal(driver, name);
        const View* row = driver.find(name);
        ASSERT_NE(row, nullptr) << control;
        ASSERT_TRUE(TestDriver::waitFor([&] { return !row->isEnabled(); })) << control;
        driver.click(name);
    }
    reveal(driver, "menubar:clock");
    driver.click("menubar:clock");
    ASSERT_TRUE(TestDriver::waitFor([&] {
        std::lock_guard guard(fake.mutex);
        return !fake.controls.empty();
    }));
    TestDriver::waitFor([] { return false; }, std::chrono::milliseconds(100));
    std::lock_guard guard(fake.mutex);
    ASSERT_EQ(fake.controls.size(), 1u);
    // The name the shell's table takes - not the 1.2 spelling - and the state the row now
    // shows: off, because the bar carries the clock before anyone says otherwise.
    EXPECT_EQ(fake.controls[0].first, "clock");
    EXPECT_FALSE(fake.controls[0].second);
}

TEST_F(ShellConfigTest, TheBackgroundSwitchTellsTheMenuBar)
{
    if (!settings::testing::hasSessionBus())
        GTEST_SKIP() << "no session bus";
    clear();
    FakeMenuBar fake;
    std::unique_ptr<ServiceThread> service = serveMenuBar(fake);
    ASSERT_NE(service, nullptr);

    Scenario scenario("menubar");
    TestDriver& driver = scenario.driver;
    ASSERT_TRUE(driver.shows("menubar:background"));
    driver.click("menubar:backgroundSwitch");
    ASSERT_TRUE(TestDriver::waitFor([&] {
        std::lock_guard guard(fake.mutex);
        return !fake.backgrounds.empty();
    }));
    std::lock_guard guard(fake.mutex);
    ASSERT_EQ(fake.backgrounds.size(), 1u);
    EXPECT_FALSE(fake.backgrounds[0]);
}

// The slider is the bar's corners: its plates, and the menus and panels that hang from it.
// It sends the number it shows, and nothing the bar cannot draw.
TEST_F(ShellConfigTest, TheCornerRadiusSliderTellsTheMenuBar)
{
    if (!settings::testing::hasSessionBus())
        GTEST_SKIP() << "no session bus";
    clear();
    FakeMenuBar fake;
    std::unique_ptr<ServiceThread> service = serveMenuBar(fake);
    ASSERT_NE(service, nullptr);

    Scenario scenario("menubar");
    TestDriver& driver = scenario.driver;
    ASSERT_NE(driver.find<SliderRow>("menubar:cornerRadius"), nullptr);
    // All the way to the right end, which is the roundest corner a 32 px band holds.
    ASSERT_TRUE(driver.dragSlider("menubar:cornerRadius", 0.9, 1.0));
    ASSERT_TRUE(TestDriver::waitFor([&] {
        std::lock_guard guard(fake.mutex);
        return !fake.radii.empty();
    }));
    TestDriver::waitFor([] { return false; }, std::chrono::milliseconds(600));
    {
        std::lock_guard guard(fake.mutex);
        ASSERT_FALSE(fake.radii.empty());
        // A drag sends every move the handle makes, since the bar has to follow the pointer,
        // and every one of them is a corner the bar can actually draw.
        for (int radius : fake.radii) {
            EXPECT_GE(radius, 0) << radius;
            EXPECT_LE(radius, 20) << radius;
        }
        EXPECT_EQ(fake.radii.back(), 20);
    }
    EXPECT_DOUBLE_EQ(20, driver.find<SliderRow>("menubar:cornerRadius")->value());
}

// Dragging back to the left end is a decision rather than an unset: the bar goes
// square-cornered, and the number the user chose stays after the page is opened again.
TEST_F(ShellConfigTest, TheRadiusCanGoBackToSquare)
{
    if (!settings::testing::hasSessionBus())
        GTEST_SKIP() << "no session bus";
    write("[MenuBar]\nCornerRadius=20\n");
    FakeMenuBar fake;
    std::unique_ptr<ServiceThread> service = serveMenuBar(fake);
    ASSERT_NE(service, nullptr);

    Scenario scenario("menubar");
    TestDriver& driver = scenario.driver;
    ASSERT_TRUE(driver.dragSlider("menubar:cornerRadius", 0.1, 0.0));
    ASSERT_TRUE(TestDriver::waitFor([&] {
        std::lock_guard guard(fake.mutex);
        return !fake.radii.empty();
    }));
    TestDriver::waitFor([] { return false; }, std::chrono::milliseconds(600));
    {
        std::lock_guard guard(fake.mutex);
        ASSERT_FALSE(fake.radii.empty());
        EXPECT_EQ(fake.radii.back(), 0);
    }
    EXPECT_DOUBLE_EQ(0, driver.find<SliderRow>("menubar:cornerRadius")->value());
}

// A bar nobody configured is the bar the release drew: the shipped band and the shipped gap,
// which is what the two sliders start at. Unlike the corners these have no unset to work out
// from the theme - the bar's fallback is a number of its own.
TEST_F(ShellConfigTest, TheGeometrySlidersStartAtTheBarsOwnNumbers)
{
    clear();
    Scenario scenario("menubar");
    TestDriver& driver = scenario.driver;
    ASSERT_NE(driver.find<SliderRow>("menubar:height"), nullptr);
    ASSERT_NE(driver.find<SliderRow>("menubar:iconGap"), nullptr);
    EXPECT_DOUBLE_EQ(32, driver.find<SliderRow>("menubar:height")->value());
    EXPECT_DOUBLE_EQ(12, driver.find<SliderRow>("menubar:iconGap")->value());
}

// What the bar was told is what the sliders offer, including what this page never set.
TEST_F(ShellConfigTest, TheGeometrySlidersShowWhatTheBarWasTold)
{
    write("[MenuBar]\nHeight=40\nIconGap=18\n");
    Scenario scenario("menubar");
    EXPECT_DOUBLE_EQ(40, scenario.driver.find<SliderRow>("menubar:height")->value());
    EXPECT_DOUBLE_EQ(18, scenario.driver.find<SliderRow>("menubar:iconGap")->value());
}

// A number past what the bar can draw is shown as the nearest thing it can draw, exactly as
// the bar draws it, so the page never shows a band the desktop is not showing.
TEST_F(ShellConfigTest, TheGeometrySlidersFitWhatWasWritten)
{
    write("[MenuBar]\nHeight=400\nIconGap=0\n");
    Scenario scenario("menubar");
    EXPECT_DOUBLE_EQ(48, scenario.driver.find<SliderRow>("menubar:height")->value());
    EXPECT_DOUBLE_EQ(6, scenario.driver.find<SliderRow>("menubar:iconGap")->value());
}

// The height is the band's own: the row sends the number it shows, and only numbers the bar
// can draw.
TEST_F(ShellConfigTest, TheHeightSliderTellsTheMenuBar)
{
    if (!settings::testing::hasSessionBus())
        GTEST_SKIP() << "no session bus";
    clear();
    FakeMenuBar fake;
    std::unique_ptr<ServiceThread> service = serveMenuBar(fake);
    ASSERT_NE(service, nullptr);

    Scenario scenario("menubar");
    TestDriver& driver = scenario.driver;
    reveal(driver, "menubar:height");
    ASSERT_TRUE(driver.dragSlider("menubar:height", 0.4, 1.0));
    ASSERT_TRUE(TestDriver::waitFor([&] {
        std::lock_guard guard(fake.mutex);
        return !fake.heights.empty();
    }));
    TestDriver::waitFor([] { return false; }, std::chrono::milliseconds(600));
    {
        std::lock_guard guard(fake.mutex);
        // A drag sends every move the handle makes, since the bar has to follow the pointer,
        // and every one of them is a band the bar can actually draw.
        for (int height : fake.heights) {
            EXPECT_GE(height, 24) << height;
            EXPECT_LE(height, 48) << height;
        }
        EXPECT_EQ(fake.heights.back(), 48);
    }
    EXPECT_DOUBLE_EQ(48, driver.find<SliderRow>("menubar:height")->value());
}

// The gap is one number for the whole row, and the row follows it while the handle moves.
TEST_F(ShellConfigTest, TheIconSpacingSliderTellsTheMenuBar)
{
    if (!settings::testing::hasSessionBus())
        GTEST_SKIP() << "no session bus";
    clear();
    FakeMenuBar fake;
    std::unique_ptr<ServiceThread> service = serveMenuBar(fake);
    ASSERT_NE(service, nullptr);

    Scenario scenario("menubar");
    TestDriver& driver = scenario.driver;
    reveal(driver, "menubar:iconGap");
    ASSERT_TRUE(driver.dragSlider("menubar:iconGap", 0.4, 0.0));
    ASSERT_TRUE(TestDriver::waitFor([&] {
        std::lock_guard guard(fake.mutex);
        return !fake.gaps.empty();
    }));
    TestDriver::waitFor([] { return false; }, std::chrono::milliseconds(600));
    {
        std::lock_guard guard(fake.mutex);
        for (int gap : fake.gaps) {
            EXPECT_GE(gap, 6) << gap;
            EXPECT_LE(gap, 24) << gap;
        }
        // The left end is the tightest row the bar can draw, and it is a decision rather than
        // an unset: the number stays chosen.
        EXPECT_EQ(fake.gaps.back(), 6);
    }
    EXPECT_DOUBLE_EQ(6, driver.find<SliderRow>("menubar:iconGap")->value());
}
