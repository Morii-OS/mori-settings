// SPDX-FileCopyrightText: 2026 Reion Wong <reionwong@gmail.com>
// SPDX-License-Identifier: BSD-3-Clause

#include <gtest/gtest.h>

#include <mutex>
#include <optional>

#include "appearance_fake.h"
#include "scenario.h"
#include "service_thread.h"
#include "widgets/rowcombobox.h"

using namespace cutefish::base;
using namespace cutefish::ui;
using settings::testing::FakeAppearance;
using settings::testing::ServiceThread;

namespace {

struct FontsTest : ::testing::Test
{
    void SetUp() override
    {
        if (!settings::testing::hasSessionBus())
            GTEST_SKIP() << "no session bus";
        service.emplace("org.cutefish.Services",
                        [this](dbus::Connection& bus) { return settings::testing::serveAppearance(bus, fake); });
    }

    void TearDown() override
    {
        if (!service)
            return;
        service->stop();
        settings::testing::waitForNameGone("org.cutefish.Services");
    }

    const settings::RowComboBox* combo(const std::string& name)
    {
        return scenario->driver.find<settings::RowComboBox>(name);
    }

    int weight()
    {
        std::lock_guard guard(fake.mutex);
        return fake.systemFontWeight;
    }

    void setWeight(int value)
    {
        std::lock_guard guard(fake.mutex);
        fake.systemFontWeight = value;
    }

    FakeAppearance fake;
    std::optional<ServiceThread> service;
    std::optional<Scenario> scenario;
};

} // namespace

// The row is the session's weight, not a list invented for the page.
TEST_F(FontsTest, NamesTheWeightTheServiceHolds)
{
    setWeight(600);
    ASSERT_TRUE(service->start());
    scenario.emplace("appearance", "fonts");
    const settings::RowComboBox* weight = combo("fonts:weight");
    ASSERT_NE(weight, nullptr);
    EXPECT_EQ(weight->count(), 4);
    // 600 is both the weight the service holds and the one marked as the default,
    // so the row says both at once.
    EXPECT_EQ(weight->currentText(), "Semibold (Default)");

    setWeight(400);
    scenario.reset();
    service->stop();
    settings::testing::waitForNameGone("org.cutefish.Services");

    // With no service to answer, the default is what the row says.
    scenario.emplace("appearance", "fonts");
    const settings::RowComboBox* without = combo("fonts:weight");
    ASSERT_NE(without, nullptr);
    EXPECT_EQ(without->currentText(), "Semibold (Default)");
}

// Picking a weight is a call to the appearance service, which is the only thing
// that decides what the desktop is drawn at.
TEST_F(FontsTest, ChoosingAWeightAsksTheService)
{
    ASSERT_TRUE(service->start());
    scenario.emplace("appearance", "fonts");
    TestDriver& driver = scenario->driver;
    ASSERT_TRUE(scrollTo(driver, "page:fonts", "fonts:weight"));

    EXPECT_EQ(weight(), 600);
    driver.click("fonts:weight");
    ASSERT_TRUE(driver.choosePopupItem("Bold"));
    ASSERT_TRUE(TestDriver::waitFor([&] { return weight() == 700; }));
    // The row repeats what the service now holds, rather than what was clicked.
    EXPECT_TRUE(TestDriver::waitFor([&] {
        const settings::RowComboBox* box = combo("fonts:weight");
        return box && box->currentText() == "Bold";
    }));
}

// The page shows the text the choice made: the sample lines are drawn by the theme
// the service changed, so the page is the preview rather than a picture of one.
TEST_F(FontsTest, PreviewsTheTextItIsShowing)
{
    ASSERT_TRUE(service->start());
    scenario.emplace("appearance", "fonts");
    TestDriver& driver = scenario->driver;
    ASSERT_TRUE(scrollTo(driver, "page:fonts", "fonts:previewSentence"));
    EXPECT_TRUE(driver.shows("fonts:preview"));
    EXPECT_EQ(driver.text("fonts:previewSentence"), "Pack my box with five dozen liquor jugs, 0123456789.");
}

TEST_F(FontsTest, LeavesTheOtherChoicesAlone)
{
    ASSERT_TRUE(service->start());
    scenario.emplace("appearance", "fonts");
    TestDriver& driver = scenario->driver;
    ASSERT_TRUE(scrollTo(driver, "page:fonts", "fonts:weight"));

    driver.click("fonts:weight");
    ASSERT_TRUE(driver.choosePopupItem("Medium"));
    ASSERT_TRUE(TestDriver::waitFor([&] { return weight() == 500; }));
    // The other rows have their own calls to make, and none of them happened.
    EXPECT_EQ(fake.count("setSystemFontPointSize"), 0);
    EXPECT_EQ(fake.count("setSystemFont"), 0);
    EXPECT_EQ(fake.values("setSystemFontWeight"), std::vector<int32_t>{500});
}
