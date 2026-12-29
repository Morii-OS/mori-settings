// SPDX-FileCopyrightText: 2026 Reion Wong <reionwong@gmail.com>
// SPDX-License-Identifier: BSD-3-Clause

#include <gtest/gtest.h>

#include <string>

#include "scenario.h"
#include "ui/application.h"
#include "ui/keys.h"

using namespace cutefish::ui;

static bool canGoBack(TestDriver& driver)
{
    const View* back = driver.find("window:back");
    return back && back->isEnabled();
}

static bool canGoForward(TestDriver& driver)
{
    const View* forward = driver.find("window:forward");
    return forward && forward->isEnabled();
}

// The entry scrolled to in the sidebar, then clicked.
static void open(TestDriver& driver, const std::string& entry)
{
    scrollTo(driver, "sidebar:list", entry);
    driver.click(entry);
}

TEST(Foundation, HistoryGoesBackAndForward)
{
    Scenario scenario;
    TestDriver& driver = scenario.driver;
    EXPECT_FALSE(canGoBack(driver));
    open(driver, "sidebar:display");
    open(driver, "sidebar:dock");
    // The two dock sizes are two rows now, so the step into Hot Corners is no longer in the
    // first screenful of the page; a user scrolls the page to it, and so does this.
    ASSERT_TRUE(scrollTo(driver, "page:dock", "dock:hotcorners"));
    driver.click("dock:hotcorners");
    EXPECT_TRUE(driver.shows("page:hotcorners"));
    driver.click("window:back");
    EXPECT_TRUE(driver.shows("page:dock"));
    driver.click("window:back");
    driver.click("window:back");
    EXPECT_TRUE(driver.shows("page:wlan"));
    EXPECT_FALSE(canGoBack(driver));
    EXPECT_TRUE(canGoForward(driver));
    // Going somewhere new drops the steps ahead.
    open(driver, "sidebar:sound");
    EXPECT_FALSE(canGoForward(driver));
}

TEST(Foundation, LanguageChangeMakesThePageAgain)
{
    Scenario scenario("dock");
    TestDriver& driver = scenario.driver;
    ASSERT_TRUE(scrollTo(driver, "page:dock", "dock:hotcorners"));
    driver.click("dock:hotcorners");
    const View* before = driver.find("page:hotcorners");
    Application::instance()->languageChanged.emit();
    driver.layout();
    EXPECT_TRUE(driver.shows("page:hotcorners"));
    EXPECT_NE(driver.find("page:hotcorners"), before);
    EXPECT_TRUE(canGoBack(driver));
    EXPECT_FALSE(canGoForward(driver));
}

TEST(Foundation, BackAndForwardKeys)
{
    Scenario scenario;
    TestDriver& driver = scenario.driver;
    open(driver, "sidebar:display");
    driver.setKeyboardFocus(true);
    driver.typeKey(key::Left, AltModifier);
    EXPECT_TRUE(driver.shows("page:wlan"));
    driver.typeKey(key::Right, AltModifier);
    EXPECT_TRUE(driver.shows("page:display"));
}

TEST(Foundation, SubPagesOpenUnderTheirSidebarPage)
{
    Scenario scenario("hotcorners");
    TestDriver& driver = scenario.driver;
    EXPECT_TRUE(driver.shows("page:hotcorners"));
    // The sidebar keeps Dock current.
    EXPECT_TRUE(driver.shows("sidebar:dock"));
}

TEST(Foundation, SearchMatchesWordStarts)
{
    Scenario scenario;
    TestDriver& driver = scenario.driver;
    driver.setKeyboardFocus(true);
    driver.typeKey(key::letter('f'), ControlModifier);
    driver.typeText("fo");
    // "fo" finds Fonts, a sub page of Appearance, but not Power's "performance".
    EXPECT_TRUE(driver.shows("result:fonts"));
    EXPECT_TRUE(driver.findAll("result:power").empty());
    // Return opens the first result, which is the one whose section comes first:
    // 1.4 runs Personalization ahead of System, so Fonts - Appearance's sub page -
    // is above Language & Region and its "formats".
    ASSERT_TRUE(driver.shows("result:language"));
    EXPECT_LT(driver.frame("result:fonts").y, driver.frame("result:language").y);
    driver.typeKey(key::Return);
    EXPECT_TRUE(driver.shows("page:fonts"));
    // Escape clears the search and shows the sidebar again.
    driver.typeKey(key::Escape);
    EXPECT_TRUE(driver.shows("sidebar:appearance"));
}

TEST(Foundation, SearchFoldsCaseBeyondAscii)
{
    Scenario scenario;
    TestDriver& driver = scenario.driver;
    driver.setKeyboardFocus(true);
    driver.typeKey(key::letter('f'), ControlModifier);
    // The Kelvin sign folds to "k", as "Ü" folds to "ü" in a translated title.
    driver.typeText("Keyb");
    EXPECT_TRUE(driver.shows("result:keyboard"));
}

// A search gives a flat list of what matched. The section names belong to the
// sidebar's own ordering, and a result list is that ordering thrown away, so the
// names are not repeated there over matches from four sections at once.
TEST(Foundation, SearchResultsCarryNoSectionNames)
{
    Scenario scenario;
    TestDriver& driver = scenario.driver;
    EXPECT_TRUE(driver.shows("sidebar:group-1"));
    EXPECT_TRUE(driver.shows("sidebar:group-5"));
    driver.setKeyboardFocus(true);
    driver.typeKey(key::letter('f'), ControlModifier);
    driver.typeText("password");
    // Users (section 4) and Wi-Fi (section 1), so the list really is a mix.
    ASSERT_TRUE(driver.shows("result:accounts"));
    ASSERT_TRUE(driver.shows("result:wlan"));
    // findAll sees a hidden view too, so a header built into the result list would
    // be caught here rather than pass by being off screen.
    EXPECT_TRUE(driver.findAll("result:group-1").empty());
    driver.typeKey(key::Escape);
    EXPECT_TRUE(driver.shows("sidebar:group-1"));
}

// A result that is a sub page says which sidebar page it opens from, in the same
// line's grey: the list has thrown the sidebar's ordering away, and "Proxy" on its
// own does not say where it lives. A sidebar page's own result needs no such note.
TEST(Foundation, SearchResultNamesThePageItOpensFrom)
{
    Scenario scenario;
    TestDriver& driver = scenario.driver;
    driver.setKeyboardFocus(true);
    driver.typeKey(key::letter('f'), ControlModifier);
    driver.typeText("proxy");
    ASSERT_TRUE(driver.shows("result:proxy"));
    const std::string proxy = driver.text("result:proxyTitle");
    EXPECT_NE(proxy.find("Proxy"), std::string::npos) << proxy;
    EXPECT_NE(proxy.find("Network"), std::string::npos) << proxy;

    replaceText(driver, "sidebar:search", "battery");
    ASSERT_TRUE(driver.shows("result:battery"));
    const std::string battery = driver.text("result:batteryTitle");
    EXPECT_NE(battery.find("Battery"), std::string::npos) << battery;
    EXPECT_EQ(battery.find(" in "), std::string::npos) << battery;
}
