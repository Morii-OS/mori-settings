// SPDX-FileCopyrightText: 2026 Mori OS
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

#include "controlcenter_fake.h"
#include "pages/controlcenter/controlcentermetrics.h"
#include "pages/menubar/menubarsettings.h"
#include "scenario.h"
#include "service_thread.h"
#include "ui/switch.h"
#include "widgets/card.h"
#include "widgets/listrow.h"

using namespace cutefish::base;
using namespace cutefish::ui;
using settings::Card;
using settings::ListRow;
using settings::testing::FakeControlCenter;
using settings::testing::ServiceThread;
using settings::testing::serveControlCenter;

namespace {

// shell.conf, written before the page reads it and put back afterwards, exactly as the menu
// bar's page test does it: the two pages read one file, and the one place its path is decided
// (settings::shellconfig::setPath) is what a test moves. An XDG variable would not do - the
// toolkit does not read them - and the page would then answer with the build machine's own
// desktop.
class ShellCardsTest : public testing::Test
{
protected:
    static void SetUpTestSuite()
    {
        char directory[] = "/tmp/settings-controlcenter-config-XXXXXX";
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
        ASSERT_TRUE(scrollTo(driver, "page:controlcenter", name)) << name;
    }

private:
    static std::string path() { return s_directory + "/shell.conf"; }

    inline static std::string s_directory;
};

// The row's switch, named after its row as every switch on the page is.
const Switch* switchOf(TestDriver& driver, const std::string& card)
{
    return driver.find<Switch>("controlcenter:" + card + "Switch");
}

bool isOn(TestDriver& driver, const std::string& card)
{
    const Switch* cardSwitch = switchOf(driver, card);
    EXPECT_NE(cardSwitch, nullptr) << card;
    return cardSwitch && cardSwitch->isChecked();
}

// The cards, in the order the panel lays them out.
std::vector<std::string> cardNames()
{
    std::vector<std::string> names;
    for (const settings::controlcenter::Card& card : settings::controlcenter::kCards)
        names.emplace_back(card.name);
    return names;
}

} // namespace

// Every card the panel can hold has a row here, each with the switch that puts it in or takes
// it out. The list is the page's promise about the desktop: a card missing from it is a control
// the user can reach from the top bar but cannot turn off.
TEST_F(ShellCardsTest, ListsEveryCardThePanelHas)
{
    clear();
    Scenario scenario("controlcenter");
    TestDriver& driver = scenario.driver;
    for (const std::string& card : cardNames()) {
        const std::string name = std::string("controlcenter:") + card;
        reveal(driver, name);
        EXPECT_TRUE(driver.shows(name)) << card;
        EXPECT_NE(switchOf(driver, card), nullptr) << card;
    }
    EXPECT_TRUE(driver.shows("controlcenter:cards"));
    EXPECT_TRUE(driver.shows("controlcenter:note"));
}

// The rows are the panel's modules, so they are the panel's order: someone reading the list
// finds the controls in the same order they see them going down the panel.
TEST_F(ShellCardsTest, RowsAreInThePanelsOwnOrder)
{
    clear();
    Scenario scenario("controlcenter");
    const Card* list = scenario.driver.find<Card>("controlcenter:cards");
    ASSERT_NE(list, nullptr);
    std::vector<std::string> names;
    for (const auto& child : list->children()) {
        if (const ListRow* row = dynamic_cast<const ListRow*>(child.get()))
            names.push_back(row->name());
    }
    std::vector<std::string> wanted;
    for (const std::string& card : cardNames())
        wanted.emplace_back(std::string("controlcenter:") + card);
    EXPECT_EQ(names, wanted);
}

// A Control Center nobody configured holds every card, because that is what the shell draws -
// the page's fallbacks are the shell's, so an untouched machine sees the page agree with the
// panel already on screen.
TEST_F(ShellCardsTest, AnUnconfiguredPanelShowsEveryCard)
{
    clear();
    Scenario scenario("controlcenter");
    TestDriver& driver = scenario.driver;
    for (const std::string& card : cardNames()) {
        reveal(driver, std::string("controlcenter:") + card);
        EXPECT_TRUE(isOn(driver, card)) << card;
    }
}

// What the shell.conf says is what the page offers, including a card another program, an older
// release, or an edited file turned off.
TEST_F(ShellCardsTest, ShowsWhatTheShellWasTold)
{
    write("[ControlCenter]\nShowWiFi=false\nShowCaffeine=false\nShowSound=true\n");
    Scenario scenario("controlcenter");
    TestDriver& driver = scenario.driver;
    reveal(driver, "controlcenter:wifi");
    EXPECT_FALSE(isOn(driver, "wifi"));
    EXPECT_FALSE(isOn(driver, "caffeine"));
    EXPECT_TRUE(isOn(driver, "sound"));
    // A card the file says nothing about keeps its place in the panel.
    EXPECT_TRUE(isOn(driver, "screenshot"));
}

// Clicking a row tells the panel which card it named and what it now shows, and tells it once.
// The page does not write shell.conf itself - the panel owns those keys and decides whether the
// module is drawn - so what arrives here is the whole of what a click did to the desktop.
TEST_F(ShellCardsTest, AClickOnARowTellsThePanelOnce)
{
    if (!settings::testing::hasSessionBus())
        GTEST_SKIP() << "no session bus";
    clear();
    FakeControlCenter fake;
    ServiceThread service("org.cutefish.ControlCenter",
                          [&](dbus::Connection& bus) { return serveControlCenter(bus, fake); });
    ASSERT_TRUE(service.start());

    Scenario scenario("controlcenter");
    TestDriver& driver = scenario.driver;
    reveal(driver, "controlcenter:wifi");
    const View* row = driver.find("controlcenter:wifi");
    ASSERT_NE(row, nullptr);
    ASSERT_TRUE(TestDriver::waitFor([&] { return row->isEnabled(); }));
    driver.click("controlcenter:wifi");
    ASSERT_TRUE(TestDriver::waitFor([&] { return fake.count("wifi") > 0; }));
    TestDriver::waitFor([] { return false; }, std::chrono::milliseconds(100));
    std::lock_guard guard(fake.mutex);
    ASSERT_EQ(fake.calls.size(), 1u);
    // The name org.cutefish.ControlCenter takes, and the state the row now shows: off, because
    // the panel holds every card before anyone says otherwise.
    EXPECT_EQ(fake.calls[0].first, "wifi");
    EXPECT_FALSE(fake.calls[0].second);
}

// The switch is the same control as the row, not a second one: clicking it sends one request
// for that card. A row that toggled itself as well would send twice, and the panel would be
// told to put the card back in the same moment the page took it out.
TEST_F(ShellCardsTest, TheSwitchOfARowSendsTheSameOnce)
{
    if (!settings::testing::hasSessionBus())
        GTEST_SKIP() << "no session bus";
    clear();
    FakeControlCenter fake;
    ServiceThread service("org.cutefish.ControlCenter",
                          [&](dbus::Connection& bus) { return serveControlCenter(bus, fake); });
    ASSERT_TRUE(service.start());

    Scenario scenario("controlcenter");
    TestDriver& driver = scenario.driver;
    reveal(driver, "controlcenter:sound");
    ASSERT_TRUE(TestDriver::waitFor([&] {
        const View* row = driver.find("controlcenter:sound");
        return row && row->isEnabled();
    }));
    driver.click("controlcenter:soundSwitch");
    ASSERT_TRUE(TestDriver::waitFor([&] { return fake.count("sound") > 0; }));
    TestDriver::waitFor([] { return false; }, std::chrono::milliseconds(100));
    std::lock_guard guard(fake.mutex);
    ASSERT_EQ(fake.calls.size(), 1u);
    EXPECT_EQ(fake.calls[0].first, "sound");
    EXPECT_FALSE(fake.calls[0].second);
}

// A card this machine has nothing for is greyed and takes no click: the brightness row needs a
// backlight, the bluetooth row the bluetooth page's adapter, and the camera and microphone rows
// the privacy service's directory. Sending a request for those would make the desktop hold a
// module that can only ever show an empty tile.
TEST_F(ShellCardsTest, ACardThisMachineHasNothingForTakesNoClick)
{
    if (!settings::testing::hasSessionBus())
        GTEST_SKIP() << "no session bus";
    clear();
    FakeControlCenter fake;
    ServiceThread service("org.cutefish.ControlCenter",
                          [&](dbus::Connection& bus) { return serveControlCenter(bus, fake); });
    ASSERT_TRUE(service.start());

    Scenario scenario("controlcenter");
    TestDriver& driver = scenario.driver;
    // The private bus has no BlueZ, and /var/lib/cutefish-privacy belongs to a service no test
    // starts, so those three rows say "nothing here".
    for (const char* card : {"bluetooth", "camera", "microphone"}) {
        const std::string name = std::string("controlcenter:") + card;
        reveal(driver, name);
        const View* row = driver.find(name);
        ASSERT_NE(row, nullptr) << card;
        ASSERT_TRUE(TestDriver::waitFor([&] { return !row->isEnabled(); })) << card;
        // Greyed rather than gone: the card exists, this machine just has no use for it.
        EXPECT_DOUBLE_EQ(0.55, row->opacity()) << card;
        driver.click(name);
    }
    TestDriver::waitFor([] { return false; }, std::chrono::milliseconds(200));
    std::lock_guard guard(fake.mutex);
    EXPECT_TRUE(fake.calls.empty()) << fake.calls.size();
}

// Every visit reads the shell again. The page is rebuilt on each visit and the model reads
// shell.conf as it is built, so a card the panel took out while the window was open on another
// page shows as taken out the moment the user comes back - the page does not remember its own
// last answer.
TEST_F(ShellCardsTest, EveryVisitReadsTheShellAgain)
{
    clear();
    Scenario scenario("controlcenter");
    TestDriver& driver = scenario.driver;
    reveal(driver, "controlcenter:caffeine");
    ASSERT_TRUE(isOn(driver, "caffeine"));

    write("[ControlCenter]\nShowCaffeine=false\n");
    scenario.settingsWindow().switchToPage("appearance");
    driver.layout();
    scenario.settingsWindow().switchToPage("controlcenter");
    driver.layout();
    reveal(driver, "controlcenter:caffeine");
    EXPECT_FALSE(isOn(driver, "caffeine"));
}
