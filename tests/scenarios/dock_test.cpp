// SPDX-FileCopyrightText: 2026 Reion Wong <reionwong@gmail.com>
// SPDX-License-Identifier: BSD-3-Clause

#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <string>

#include "dock_fake.h"
#include "scenario.h"
#include "service_thread.h"
#include "widgets/sliderrow.h"

using namespace cutefish::base;
using namespace cutefish::ui;
using settings::SliderRow;
using settings::testing::FakeDock;
using settings::testing::ServiceThread;
using settings::testing::serveDock;

// The row's value after the release and the settle after the last move,
// when the row puts the handle on the setting's value.
static double settledValue(TestDriver& driver, const std::string& name)
{
    TestDriver::waitFor([] { return false; }, std::chrono::milliseconds(600));
    const auto* row = driver.find<SliderRow>(name);
    return row ? row->value() : -1;
}

static void expectDragHolds(TestDriver& driver, const std::string& name, double fraction)
{
    const auto* row = driver.find<SliderRow>(name);
    ASSERT_NE(row, nullptr);
    const double before = row->value();
    ASSERT_TRUE(driver.dragSlider(name, fraction - 0.1, fraction));
    const double dragged = row->value();
    ASSERT_NE(dragged, before);
    EXPECT_EQ(settledValue(driver, name), dragged);
}

TEST(DockPage, HasEveryControl)
{
    Scenario scenario("dock");
    TestDriver& driver = scenario.driver;
    EXPECT_EQ(driver.countShown("dock:position"), 3u);
    for (const char* slider : {"dock:size", "dock:backgroundSize", "dock:iconSpacing", "dock:edgeSpacing",
                               "dock:magnification", "dock:glass"})
        EXPECT_TRUE(driver.shows(slider)) << slider;
    EXPECT_TRUE(driver.shows("dock:style"));
    EXPECT_TRUE(driver.shows("dock:displayMode"));
    EXPECT_TRUE(driver.shows("dock:hotcorners"));
    EXPECT_TRUE(driver.shows("dock:minimizedArea"));
}

TEST(DockPage, MagnificationIsOneSliderThatIsOffAtItsLeftEnd)
{
    Scenario scenario("dock");
    TestDriver& driver = scenario.driver;
    // 56 is off, then 64 to 128.
    const auto dragTo = [&](double fraction) {
        driver.dragSlider("dock:magnification", std::min(1.0, fraction + 0.2), fraction);
        return settledValue(driver, "dock:magnification");
    };
    EXPECT_EQ(56, dragTo(0));
    // Just past off it stays off; a little farther it is the smallest size.
    EXPECT_EQ(56, dragTo(2.0 / 72));
    EXPECT_EQ(64, dragTo(6.0 / 72));
    EXPECT_NEAR(92, dragTo(36.0 / 72), 1);
}

TEST(DockPage, SizeStaysWhereItIsDragged)
{
    Scenario scenario("dock");
    expectDragHolds(scenario.driver, "dock:size", 0.8);
}

TEST(DockPage, GlassEffectStaysWhereItIsDragged)
{
    Scenario scenario("dock");
    expectDragHolds(scenario.driver, "dock:glass", 0.3);
}

// The two sizes are two controls with two numbers. Each row's drag sends its own method and
// nothing else, and leaves the other row on the value it holds - which is what makes the icon
// size stop resizing the dock's container, and the container stop rescaling the icons.
TEST(DockPage, TheTwoSizeRowsChangeNothingButThemselves)
{
    if (!settings::testing::hasSessionBus())
        GTEST_SKIP() << "no session bus";
    FakeDock dock;
    ServiceThread service("org.cutefish.Dock", [&dock](dbus::Connection& bus) { return serveDock(bus, dock); });
    ASSERT_TRUE(service.start());

    Scenario scenario("dock");
    TestDriver& driver = scenario.driver;
    ASSERT_TRUE(driver.shows("dock:size"));
    ASSERT_TRUE(driver.shows("dock:backgroundSize"));

    const auto value = [&](const char* name) {
        const auto* row = driver.find<SliderRow>(name);
        return row ? int(std::round(row->value())) : -1;
    };
    // The last value the page asked the shell for, or -1 when it asked for none.
    const auto asked = [&](const char* method) {
        const std::vector<int> values = dock.values(method);
        return values.empty() ? -1 : values.back();
    };
    // A drag across the row, and the wait for the change to go out and settle.
    const auto drag = [&](const char* name, double from, double to) {
        dock.forget();
        EXPECT_TRUE(driver.dragSlider(name, from, to));
        TestDriver::waitFor([] { return false; }, std::chrono::milliseconds(600));
    };

    // A and 1. The icons raised to three quarters of their row: 32 + 0.75 * 96 = 104. The
    // container row keeps its number and the shell is never asked to change it.
    const int background = value("dock:backgroundSize");
    ASSERT_GT(background, 0);
    drag("dock:size", 0.3, 0.75);
    EXPECT_EQ(104, value("dock:size"));
    EXPECT_EQ(104, asked("setIconSize"));
    EXPECT_EQ(-1, asked("setBackgroundSize"));
    EXPECT_EQ(background, value("dock:backgroundSize"));

    // 2. The icons lowered to their row's own end. Still nothing for the container.
    drag("dock:size", 1.0, 0.0);
    EXPECT_EQ(32, value("dock:size"));
    EXPECT_EQ(32, asked("setIconSize"));
    EXPECT_EQ(-1, asked("setBackgroundSize"));
    EXPECT_EQ(background, value("dock:backgroundSize"));

    // B and 3. The container raised to half of its row - 48 + 0.5 * 192 = 144 - with the
    // icons left where their own row had them.
    const int icons = value("dock:size");
    drag("dock:backgroundSize", 0.1, 0.5);
    EXPECT_EQ(144, value("dock:backgroundSize"));
    EXPECT_EQ(144, asked("setBackgroundSize"));
    EXPECT_EQ(-1, asked("setIconSize"));
    EXPECT_EQ(icons, value("dock:size"));

    // 4. The container lowered to the end of its row. Its range is the container's own: it
    // does not stop at the icon row's numbers, and it cannot ask for nothing.
    drag("dock:backgroundSize", 1.0, 0.0);
    EXPECT_EQ(48, value("dock:backgroundSize"));
    EXPECT_EQ(48, asked("setBackgroundSize"));
    EXPECT_EQ(-1, asked("setIconSize"));
    EXPECT_EQ(icons, value("dock:size"));

    // 5. Both to their largest, one after the other, each keeping its own number.
    drag("dock:backgroundSize", 0.0, 1.0);
    EXPECT_EQ(240, value("dock:backgroundSize"));
    EXPECT_EQ(240, asked("setBackgroundSize"));
    EXPECT_EQ(-1, asked("setIconSize"));
    drag("dock:size", 0.0, 1.0);
    EXPECT_EQ(128, value("dock:size"));
    EXPECT_EQ(128, asked("setIconSize"));
    // The container's own drag is over: this row asks for icons and for nothing else, and
    // the container still reads 240.
    EXPECT_EQ(-1, asked("setBackgroundSize"));
    EXPECT_EQ(240, value("dock:backgroundSize"));
    // Neither row follows the other: 128 icons in a 240 container is two separate numbers.
    EXPECT_NE(value("dock:size"), value("dock:backgroundSize"));
}

// Four controls, four numbers, four methods. Each row's drag sends its own method and leaves
// the other three rows where they are, at both ends of every range - which is the claim that
// the dock's geometry is four settings rather than one setting described four ways.
TEST(DockPage, TheFourGeometryRowsChangeNothingButThemselves)
{
    if (!settings::testing::hasSessionBus())
        GTEST_SKIP() << "no session bus";
    FakeDock dock;
    ServiceThread service("org.cutefish.Dock", [&dock](dbus::Connection& bus) { return serveDock(bus, dock); });
    ASSERT_TRUE(service.start());

    Scenario scenario("dock");
    TestDriver& driver = scenario.driver;
    for (const char* name : {"dock:size", "dock:backgroundSize", "dock:iconSpacing", "dock:edgeSpacing"})
        ASSERT_TRUE(driver.shows(name)) << name;

    const auto value = [&](const char* name) {
        const auto* row = driver.find<SliderRow>(name);
        return row ? int(std::round(row->value())) : -1;
    };
    const auto asked = [&](const char* method) {
        const std::vector<int> values = dock.values(method);
        return values.empty() ? -1 : values.back();
    };
    const auto drag = [&](const char* name, double from, double to) {
        dock.forget();
        EXPECT_TRUE(driver.dragSlider(name, from, to));
        TestDriver::waitFor([] { return false; }, std::chrono::milliseconds(600));
    };

    // The four rows, the four methods, and the number each end of each range is worth.
    struct Row {
        const char* name;
        const char* method;
        int low;
        int high;
    };
    const Row rows[] = {{"dock:size", "setIconSize", 32, 128},
                        {"dock:backgroundSize", "setBackgroundSize", 48, 240},
                        {"dock:iconSpacing", "setIconSpacing", 0, 48},
                        {"dock:edgeSpacing", "setEdgeSpacing", 0, 64}};

    for (const Row& row : rows) {
        for (const auto& [fraction, expected] : {std::pair<double, int>{0.0, row.low},
                                                 {0.5, row.low + (row.high - row.low) / 2},
                                                 {1.0, row.high}}) {
            // The other three rows keep their numbers, and their methods are never called.
            std::vector<std::pair<const Row*, int>> others;
            for (const Row& other : rows)
                if (std::string(other.name) != std::string(row.name))
                    others.emplace_back(&other, value(other.name));

            drag(row.name, fraction > 0.1 ? fraction - 0.1 : 0.1, fraction);
            EXPECT_EQ(expected, value(row.name)) << row.name << " at " << fraction;
            EXPECT_EQ(expected, asked(row.method)) << row.name << " at " << fraction;
            for (const auto& [other, held] : others) {
                EXPECT_EQ(held, value(other->name)) << row.name << " moved " << other->name;
                EXPECT_EQ(-1, asked(other->method)) << row.name << " asked for " << other->method;
            }
        }
    }
}

// No other control on the page moves either size, so a size the user set survives using the
// rest of the page - and the magnification row, which is the other one that mentions icons.
TEST(DockPage, TheOtherRowsDoNotSendEitherSize)
{
    if (!settings::testing::hasSessionBus())
        GTEST_SKIP() << "no session bus";
    FakeDock dock;
    ServiceThread service("org.cutefish.Dock", [&dock](dbus::Connection& bus) { return serveDock(bus, dock); });
    ASSERT_TRUE(service.start());

    Scenario scenario("dock");
    TestDriver& driver = scenario.driver;
    ASSERT_NE(driver.find<SliderRow>("dock:size"), nullptr);
    ASSERT_NE(driver.find<SliderRow>("dock:backgroundSize"), nullptr);
    const double sizeBefore = driver.find<SliderRow>("dock:size")->value();
    const double backgroundBefore = driver.find<SliderRow>("dock:backgroundSize")->value();

    driver.click("dock:style");
    TestDriver::waitFor([&] { return false; }, std::chrono::milliseconds(200));
    const auto magnification = driver.find<SliderRow>("dock:magnification");
    ASSERT_NE(magnification, nullptr);
    EXPECT_TRUE(driver.dragSlider("dock:magnification", 0.4, 0.8));
    TestDriver::waitFor([&] { return false; }, std::chrono::milliseconds(600));

    EXPECT_EQ(0, dock.count("setIconSize"));
    EXPECT_EQ(0, dock.count("setBackgroundSize"));
    EXPECT_DOUBLE_EQ(sizeBefore, driver.find<SliderRow>("dock:size")->value());
    EXPECT_DOUBLE_EQ(backgroundBefore, driver.find<SliderRow>("dock:backgroundSize")->value());
}
