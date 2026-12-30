// SPDX-FileCopyrightText: 2026 Reion Wong <reionwong@gmail.com>
// SPDX-License-Identifier: BSD-3-Clause

#include <gtest/gtest.h>

#include <optional>

#include "appearance_fake.h"
#include "scenario.h"
#include "service_thread.h"
#include "widgets/listrow.h"

using namespace cutefish::base;
using namespace cutefish::ui;
using settings::testing::FakeAppearance;
using settings::testing::ServiceThread;

namespace {

struct CursorThemeTest : ::testing::Test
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

    settings::SwitchRow* follows()
    {
        return scenario->driver.find<settings::SwitchRow>("cursortheme:follows");
    }

    bool held()
    {
        std::lock_guard guard(fake.mutex);
        return fake.cursorFollowsTheme;
    }

    void hold(bool value)
    {
        std::lock_guard guard(fake.mutex);
        fake.cursorFollowsTheme = value;
    }

    FakeAppearance fake;
    std::optional<ServiceThread> service;
    std::optional<Scenario> scenario;
};

} // namespace

// The switch says what the service does, not what the page last clicked.
TEST_F(CursorThemeTest, ReportsTheChoiceTheServiceHolds)
{
    hold(false);
    ASSERT_TRUE(service->start());
    scenario.emplace("appearance", "cursortheme");
    settings::SwitchRow* row = follows();
    ASSERT_NE(row, nullptr);
    EXPECT_FALSE(row->isChecked());

    hold(true);
    {
        std::lock_guard guard(fake.mutex);
        fake.object->emitSignal("cursorFollowsThemeChanged");
    }
    ASSERT_TRUE(TestDriver::waitFor([&] { return row->isChecked(); }));
}

// Flipping it is a call to the appearance service, which is the only thing that
// decides what pointer the session draws.
TEST_F(CursorThemeTest, FlippingTheSwitchAsksTheService)
{
    hold(true);
    ASSERT_TRUE(service->start());
    scenario.emplace("appearance", "cursortheme");
    TestDriver& driver = scenario->driver;
    settings::SwitchRow* row = follows();
    ASSERT_NE(row, nullptr);
    ASSERT_TRUE(scrollTo(driver, "page:cursortheme", "cursortheme:follows"));
    EXPECT_TRUE(row->isChecked());

    driver.click("cursortheme:followsSwitch");
    ASSERT_TRUE(TestDriver::waitFor([&] { return !held(); }));
    EXPECT_EQ(fake.count("setCursorFollowsTheme"), 1);
    // Nothing else about the pointer was touched on the way.
    EXPECT_EQ(fake.count("setCursorTheme"), 0);
    EXPECT_EQ(fake.count("setCursorSize"), 0);
}
