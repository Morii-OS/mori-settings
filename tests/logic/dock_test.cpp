// SPDX-FileCopyrightText: 2026 Reion Wong <reionwong@gmail.com>
// SPDX-License-Identifier: BSD-3-Clause

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <vector>

#include "pages/dock/docksizes.h"

using namespace settings::docksizes;

namespace {

// What the shell's DockMetrics gives for the icon sizes this page offers. Generated from
// mori-compositor's src/shell/dock/dock_metrics.h - defaultBackgroundSize() and
// minimumBackgroundSize() - and the numbers docksizes.h has to agree with. If the shell's
// dock metrics move without this table, these tests say so out loud rather than letting the
// page quietly offer a container the dock will not draw.
struct Expected
{
    int iconSize;
    int inheritedBackground;
    int minimumBackground;
};

const std::array<Expected, 16> kTable = {{
        // icon size, the container that size drew before it had a setting, the floor the shell keeps now
        {32, 50, 41},
        {36, 58, 46},
        {40, 64, 51},
        {44, 70, 56},
        {48, 77, 61},
        {54, 86, 68},
        {60, 95, 75},
        {64, 102, 80},
        {70, 111, 87},
        {80, 128, 100},
        {90, 144, 112},
        {96, 152, 119},
        {104, 166, 129},
        {110, 175, 136},
        {120, 192, 149},
        {128, 203, 158},
}};

} // namespace

// The page mirrors the shell rather than inventing its own numbers: the container it shows
// for a config that has no background key is the one that config already drew, so opening
// the page changes nothing about the dock the user is looking at.
TEST(DockSizes, FollowTheShellForEveryIconSize)
{
    for (const Expected &row : kTable) {
        EXPECT_EQ(row.inheritedBackground, inheritedBackgroundSize(row.iconSize)) << "icons " << row.iconSize;
        EXPECT_EQ(row.minimumBackground, minimumBackgroundSize(row.iconSize)) << "icons " << row.iconSize;
        // A floor is a floor, and the container the icons drew is never below it.
        EXPECT_LE(row.minimumBackground, row.inheritedBackground) << "icons " << row.iconSize;
    }
    // The baseline the whole dock scales from, both ways.
    EXPECT_EQ(86, inheritedBackgroundSize(kBaseIconSize));
    EXPECT_EQ(kBaseBackgroundSize, inheritedBackgroundSize(kBaseIconSize));
}

// Every value the icon control can name has to be inside the range the container control
// offers, or a migrated config would show a number the slider cannot reach.
TEST(DockSizes, TheOfferedRangesHoldWhatTheShellCanAskFor)
{
    EXPECT_EQ(32, kSmallestIconSize);
    EXPECT_EQ(128, kLargestIconSize);
    EXPECT_EQ(48, kSmallestBackgroundSize);
    EXPECT_EQ(240, kLargestBackgroundSize);
    for (const Expected &row : kTable) {
        EXPECT_GE(row.iconSize, kSmallestIconSize);
        EXPECT_LE(row.iconSize, kLargestIconSize);
        // A migrated container is a number the slider can show and reach.
        EXPECT_LE(kSmallestBackgroundSize, row.inheritedBackground) << "icons " << row.iconSize;
        EXPECT_GE(kLargestBackgroundSize, row.inheritedBackground) << "icons " << row.iconSize;
        // And so is a row's own floor: the control can always be loosened enough to hold the
        // icons. Below its smallest value the floor is what the shell draws at instead -
        // which is why the smallest icon size, whose floor the whole range clears, is the one
        // a person can take all the way down and see exactly what they set.
        EXPECT_GE(kLargestBackgroundSize, row.minimumBackground) << "icons " << row.iconSize;
    }
}

// The container control's own end of things: at the smallest icons the row asks for less room
// than the control offers, so every value on the slider is drawn as set.
TEST(DockSizes, TheSmallestIconsClearTheSmallestContainer)
{
    EXPECT_LT(minimumBackgroundSize(kSmallestIconSize), kSmallestBackgroundSize);
    EXPECT_GT(minimumBackgroundSize(kLargestIconSize), kSmallestBackgroundSize);
}

// Both numbers rise with the icons they describe, and nothing else moves them: the container
// a size drew is the same however the container control is set, since the two are separate.
TEST(DockSizes, GrowWithTheirOwnControl)
{
    int previousInherited = 0;
    int previousMinimum = 0;
    for (int iconSize = kSmallestIconSize; iconSize <= kLargestIconSize; ++iconSize) {
        const int inherited = inheritedBackgroundSize(iconSize);
        const int minimum = minimumBackgroundSize(iconSize);
        EXPECT_GE(inherited, previousInherited) << "icons " << iconSize;
        EXPECT_GE(minimum, previousMinimum) << "icons " << iconSize;
        EXPECT_LE(iconSize, minimum) << "icons " << iconSize;
        // The floor is the icons, their dot gap and their dots, with a pixel to spare on
        // each side: room for the row, never more than the row needs by itself.
        EXPECT_EQ(minimum, iconSize + scaled(8, iconSize) + scaled(4, iconSize) + 2 * kMinimumBackgroundPadding)
                << "icons " << iconSize;
        previousInherited = inherited;
        previousMinimum = minimum;
    }
}

// Sizes outside what the controls offer still answer, so a hand-edited file is described by
// the same rule rather than by a special case.
TEST(DockSizes, HoldForAnythingAFileMightSay)
{
    EXPECT_EQ(1 + 1 + 1 + 1 + 1, inheritedBackgroundSize(0));
    EXPECT_EQ(1 + 1 + 1 + 2, minimumBackgroundSize(0));
    EXPECT_GT(inheritedBackgroundSize(kLargestBackgroundSize), inheritedBackgroundSize(kLargestIconSize));
    // A negative or absent value is treated as the smallest the shell will draw with.
    EXPECT_EQ(inheritedBackgroundSize(0), inheritedBackgroundSize(-40));
    EXPECT_EQ(minimumBackgroundSize(0), minimumBackgroundSize(-40));
}
