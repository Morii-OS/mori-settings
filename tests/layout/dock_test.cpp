// SPDX-FileCopyrightText: 2026 Reion Wong <reionwong@gmail.com>
// SPDX-License-Identifier: BSD-3-Clause

#include <gtest/gtest.h>

#include <cmath>

#include "pagetest.h"
#include "ui/segmented_control.h"
#include "widgets/metrics.h"
#include "widgets/sliderrow.h"

using namespace cutefish::ui;
using settings::SliderRow;
using settings::testing::findView;

TEST(DockPage, DisplayModeGoesUnderItsLabelInANarrowWindow)
{
    PageFixture page("dock");
    Window& window = page.window->window();
    window.resize({640, 820});
    window.grab();
    auto* control = findView<SegmentedControl>(window.contentView(), "dock:displayMode");
    ASSERT_NE(control, nullptr);
    // Across the card inside its padding, below the label's 40 px row.
    EXPECT_EQ(control->geometry().x, 16);
    EXPECT_EQ(control->geometry().y, 40);
    EXPECT_EQ(control->geometry().width, 344);
    const double button = (control->geometry().width - 2 * control->padding()) / double(control->count());
    for (size_t i = 0; i < control->count(); ++i)
        EXPECT_GE(button, control->implicitItemWidth(i)) << i;
    EXPECT_EQ(control->parent()->geometry().height, 40 + control->geometry().height + 12);
}

// 676 wide leaves the card the 380 a 640-wide window has beside a 180 sidebar.
TEST(DockPage, DisplayModeGoesUnderItsLabelWhileHalfTheRowIsTight)
{
    PageFixture page("dock");
    Window& window = page.window->window();
    auto* control = findView<SegmentedControl>(window.contentView(), "dock:displayMode");
    ASSERT_NE(control, nullptr);
    window.resize({676, 820});
    window.grab();
    EXPECT_EQ(control->geometry().x, 16);
    EXPECT_EQ(control->geometry().width, 380);
    // Half the row would leave the labels 2 px a side.
    window.resize({766, 820});
    window.grab();
    EXPECT_EQ(control->geometry().width, 470);
    // Semibold is the weight a session starts on, and it makes each of these three
    // labels wider than Regular did, so the window that gives them room in half the
    // row is wider than the one first measured here. At 856 the row still has no
    // room, which is the rule this test is about; walk up from there until it has,
    // and say that there the control sits beside its label and takes half the row.
    window.resize({856, 820});
    window.grab();
    EXPECT_EQ(control->geometry().width, 560);
    int room = 0;
    for (int width = 866; width <= 1400 && !room; width += 10) {
        window.resize({width, 820});
        window.grab();
        const double content = control->parent()->geometry().width - 2 * settings::metrics::cardHorizontalPadding;
        if (control->geometry().width == std::round(content / 2))
            room = width;
    }
    ASSERT_NE(0, room) << "the row never made room for its labels";
    EXPECT_EQ(control->geometry().y, 14);
}

TEST(DockPage, DisplayModeTakesHalfTheRowWhenItsLabelsFit)
{
    PageFixture page("dock");
    Window& window = page.window->window();
    window.resize({868, 820});
    window.grab();
    auto* control = findView<SegmentedControl>(window.contentView(), "dock:displayMode");
    ASSERT_NE(control, nullptr);
    // The page, the card's padding on both sides, half of the rest.
    EXPECT_EQ(control->geometry().width, 286);
}

// The container's control is a row of its own, not a second knob on the icons': it comes
// after them in the same card, takes the same width, and keeps its own height at every width
// the window can be.
TEST(DockPage, TheTwoSizeRowsAreRowsOfTheirOwn)
{
    PageFixture page("dock");
    Window& window = page.window->window();
    for (const int width : {640, 900, 1440}) {
        window.resize({double(width), 820});
        window.grab();
        auto* icons = findView<SliderRow>(window.contentView(), "dock:size");
        auto* background = findView<SliderRow>(window.contentView(), "dock:backgroundSize");
        ASSERT_NE(icons, nullptr) << width;
        ASSERT_NE(background, nullptr) << width;
        // One card, one below the other, never overlapping. A list card keeps no spacing of
        // its own between rows - each row carries its padding and the hairline that parts it
        // from the next - so the container's row begins exactly where the icons' row ends.
        ASSERT_EQ(icons->parent(), background->parent());
        EXPECT_EQ(icons->geometry().bottom(), background->geometry().y) << width;
        EXPECT_NEAR(icons->geometry().width, background->geometry().width, 0.01) << width;
        EXPECT_GT(icons->geometry().height, 40) << width;
        EXPECT_GT(background->geometry().height, 40) << width;
        EXPECT_EQ(icons->geometry().x, background->geometry().x) << width;
    }
}
