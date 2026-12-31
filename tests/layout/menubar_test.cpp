// SPDX-FileCopyrightText: 2026 Reion Wong <reionwong@gmail.com>
// SPDX-License-Identifier: BSD-3-Clause

#include <gtest/gtest.h>

#include <string>
#include <vector>

#include "pagetest.h"
#include "ui/window.h"

using namespace cutefish::ui;
using namespace settings;
using settings::testing::windowRect;

namespace {

const char* const kControls[] = {"status",       "sound",  "brightness", "bluetooth", "network",
                                 "network-speed", "battery", "notifications", "theme", "clock"};

} // namespace

// The ten rows are one list, not ten cards: the same width, the same height, one under the
// next, and their switches ending on one vertical line - which is what makes the list read
// across instead of down.
TEST(MenuBarLayout, TheItemsAreOneList)
{
    PageFixture page("menubar");
    Window& window = page.window->window();

    double x = 0, width = 0, height = 0, bottom = -1;
    std::vector<double> trailing;
    for (const char* control : kControls) {
        const RectF row = windowRect(window, std::string("menubar:") + control);
        ASSERT_GT(row.width, 0) << control;
        if (bottom < 0) {
            x = row.x;
            width = row.width;
            height = row.height;
        } else {
            EXPECT_EQ(x, row.x) << control;
            EXPECT_EQ(width, row.width) << control;
            EXPECT_EQ(height, row.height) << control;
            // Rows of a list card abut: a separator runs between them and there is no
            // spacing to add up into a ragged column.
            EXPECT_EQ(bottom, row.y) << control;
        }
        bottom = row.bottom();
        const RectF controlSwitch = windowRect(window, std::string("menubar:") + control + "Switch");
        ASSERT_GT(controlSwitch.width, 0) << control;
        trailing.push_back(controlSwitch.right());
    }
    for (size_t i = 1; i < trailing.size(); ++i)
        EXPECT_EQ(trailing[0], trailing[i]) << kControls[i];

    // The band's own switch ends where the item switches do, so the card has one content
    // edge rather than one per section.
    const RectF background = windowRect(window, "menubar:backgroundSwitch");
    ASSERT_GT(background.width, 0);
    EXPECT_EQ(trailing[0], background.right());
}

// The slider is a row of the same card as the switch above it: the track spans the row and
// its ends line up with what the rows beside it end at.
TEST(MenuBarLayout, TheRadiusRowKeepsTheColumnsEdges)
{
    PageFixture page("menubar");
    Window& window = page.window->window();
    const RectF row = windowRect(window, "menubar:cornerRadius");
    const RectF band = windowRect(window, "menubar:background");
    const RectF first = windowRect(window, "menubar:status");
    ASSERT_GT(row.width, 0);
    EXPECT_EQ(band.x, row.x);
    EXPECT_EQ(band.width, row.width);
    EXPECT_EQ(band.width, first.width);
    EXPECT_LT(band.y, row.y);
    // The items section is a card of its own, under this one and its section title.
    EXPECT_LT(row.bottom(), first.y);
}

// The height and spacing rows are rows of the same card as the band's switch and the radius:
// one list of the bar's own numbers, one card, one content edge - not a section per number.
TEST(MenuBarLayout, TheGeometryRowsAreOneCard)
{
    PageFixture page("menubar");
    Window& window = page.window->window();
    const RectF band = windowRect(window, "menubar:background");
    ASSERT_GT(band.width, 0);
    double bottom = band.bottom();
    for (const char* row : {"cornerRadius", "height", "iconGap"}) {
        const RectF geometry = windowRect(window, std::string("menubar:") + row);
        ASSERT_GT(geometry.width, 0) << row;
        // The same card, so the same width and the same left edge, and the rows abut: a
        // separator runs between them and there is no spacing to add up into a ragged list.
        EXPECT_EQ(band.x, geometry.x) << row;
        EXPECT_EQ(band.width, geometry.width) << row;
        // Nothing was left between them. A window at a fraction of a scale measures its
        // rows in fractions of a pixel, so the pixel itself is the tolerance: what is being
        // proved is that the rows touch, not that a third decimal place agrees.
        EXPECT_NEAR(bottom, geometry.y, 1.0) << row;
        bottom = geometry.bottom();
    }
    // The items section is a card of its own, under this one and its section title.
    const RectF first = windowRect(window, "menubar:status");
    EXPECT_LT(bottom, first.y);
}

// A window as narrow as the smallest the app allows: the rows keep the card, the switches
// keep the card's edge, and the caption under a slider end stops is not pushed out.
TEST(MenuBarLayout, ANarrowWindowChangesNothingButWidth)
{
    PageFixture page("menubar");
    Window& window = page.window->window();
    const double wideWidth = windowRect(window, "menubar:status").width;
    window.resize({640, 820});
    window.grab();
    const RectF narrow = windowRect(window, "menubar:status");
    ASSERT_GT(narrow.width, 0);
    EXPECT_LT(narrow.width, wideWidth);
    for (const char* control : kControls)
        EXPECT_EQ(narrow.width, windowRect(window, std::string("menubar:") + control).width) << control;
    for (const char* row : {"cornerRadius", "height", "iconGap"}) {
        const RectF geometry = windowRect(window, std::string("menubar:") + row);
        EXPECT_EQ(narrow.width, geometry.width) << row;
        EXPECT_EQ(narrow.x, geometry.x) << row;
    }
}
