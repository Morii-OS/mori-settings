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

// The gap the shell's DockMetrics scales 16 units to at each of those icon sizes - the
// spacing a config written before the spacing control existed has to keep showing.
struct ExpectedGap
{
    int iconSize;
    int inheritedGap;
};

const std::array<ExpectedGap, 16> kGapTable = {{
        // icon size, the gap its icons were spaced by
        {32, 9},
        {36, 11},
        {40, 12},
        {44, 13},
        {48, 14},
        {54, 16},
        {60, 18},
        {64, 19},
        {70, 21},
        {80, 24},
        {90, 27},
        {96, 28},
        {104, 31},
        {110, 33},
        {120, 36},
        {128, 38},
}};

const std::array<Expected, 16> kTable = {{
        // icon size, the container that size drew before it had a setting, the floor the shell keeps now
        {32, 50, 36},
        {36, 58, 41},
        {40, 64, 45},
        {44, 70, 49},
        {48, 77, 54},
        {54, 86, 60},
        {60, 95, 66},
        {64, 102, 71},
        {70, 111, 77},
        {80, 128, 88},
        {90, 144, 99},
        {96, 152, 105},
        {104, 166, 114},
        {110, 175, 120},
        {120, 192, 131},
        {128, 203, 139},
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

// The spacing control mirrors the shell the same way the container does: a config with no
// Dock/IconSpacing shows the gap that config's icons were already spaced by, so opening the
// page moves no pixel, and every number the shell can migrate is inside the range the row
// offers.
TEST(DockSizes, TheSpacingFollowsTheShellForEveryIconSize)
{
    for (const ExpectedGap &row : kGapTable) {
        EXPECT_EQ(row.inheritedGap, inheritedIconSpacing(row.iconSize)) << "icons " << row.iconSize;
        EXPECT_LE(row.inheritedGap, kLargestIconSpacing) << "icons " << row.iconSize;
        EXPECT_GE(row.inheritedGap, kSmallestIconSpacing) << "icons " << row.iconSize;
    }
    EXPECT_EQ(16, inheritedIconSpacing(kBaseIconSize));
    EXPECT_EQ(kBaseIconSpacing, inheritedIconSpacing(kBaseIconSize));

    EXPECT_EQ(0, kSmallestIconSpacing);
    EXPECT_EQ(48, kLargestIconSpacing);
    // The shell never scales a part of the dock down to nothing, so the gap an icon size of
    // one draws is a pixel rather than the tightest number the control offers.
    EXPECT_EQ(1, inheritedIconSpacing(1));

    // What the row shows for a stored Dock/IconSpacing. Absent or negative is the shell
    // saying the icons space themselves: the row shows the gap they are drawn with, not a
    // number that would move the dock the moment the slider is released. Anything else is
    // the chosen spacing, clamped to what the shell accepts.
    EXPECT_EQ(16, displayedIconSpacing(kBaseIconSize, int64_t(kInheritedIconSpacing)));
    EXPECT_EQ(16, displayedIconSpacing(kBaseIconSize, -4));
    EXPECT_EQ(9, displayedIconSpacing(32, int64_t(kInheritedIconSpacing)));
    EXPECT_EQ(9, inheritedIconSpacing(32));
    EXPECT_EQ(38, displayedIconSpacing(128, int64_t(kInheritedIconSpacing)));
    EXPECT_EQ(0, displayedIconSpacing(kBaseIconSize, 0));
    EXPECT_EQ(24, displayedIconSpacing(kBaseIconSize, 24));
    EXPECT_EQ(kLargestIconSpacing, displayedIconSpacing(kBaseIconSize, 999));
    // A chosen gap is a chosen gap at every icon size, which is the whole point of it being
    // a second control.
    for (const ExpectedGap &row : kGapTable)
        EXPECT_EQ(24, displayedIconSpacing(row.iconSize, 24)) << "icons " << row.iconSize;

    // The edge spacing is its own range, and the default is the gap the old unread
    // Dock/EdgeMargins of 10 drew, which was half of it.
    EXPECT_EQ(0, kSmallestEdgeSpacing);
    EXPECT_EQ(64, kLargestEdgeSpacing);
    EXPECT_EQ(5, kBaseEdgeSpacing);
    EXPECT_EQ(kBaseEdgeSpacing, 10 / 2);
}

// Every value the icon control can name has to be inside the range the container control
// offers, or a migrated config would show a number the slider cannot reach.
TEST(DockSizes, TheOfferedRangesHoldWhatTheShellCanAskFor)
{
    EXPECT_EQ(32, kSmallestIconSize);
    EXPECT_EQ(128, kLargestIconSize);
    EXPECT_EQ(32, kSmallestBackgroundSize);
    EXPECT_EQ(240, kLargestBackgroundSize);
    for (const Expected &row : kTable) {
        EXPECT_GE(row.iconSize, kSmallestIconSize);
        EXPECT_LE(row.iconSize, kLargestIconSize);
        // A migrated container is a number the slider can show and reach.
        EXPECT_LE(kSmallestBackgroundSize, row.inheritedBackground) << "icons " << row.iconSize;
        EXPECT_GE(kLargestBackgroundSize, row.inheritedBackground) << "icons " << row.iconSize;
        // And so is a row's own floor: the control can always be loosened enough to hold the
        // icons, and closed far enough to touch them. Below a row's floor the shell draws the
        // floor rather than clipping an icon, which is what lets the smallest number on the
        // slider be a dock that hugs its icons at every icon size.
        EXPECT_GE(kLargestBackgroundSize, row.minimumBackground) << "icons " << row.iconSize;
        EXPECT_LE(kSmallestBackgroundSize, row.minimumBackground) << "icons " << row.iconSize;
    }
}

// The container control goes below the thinnest row it can be asked to hold, so the tightest
// number on the slider is a dock closed up to its icons rather than a number the shell has to
// refuse. The floor the shell answers with is the row's own, and it is always a bit more than
// the smallest setting - never less, which is what keeps an icon whole.
TEST(DockSizes, TheSmallestContainerClosesUpToAnyRow)
{
    EXPECT_LT(kSmallestBackgroundSize, minimumBackgroundSize(kSmallestIconSize));
    EXPECT_LT(kSmallestBackgroundSize, minimumBackgroundSize(kLargestIconSize));
    // The row's floor is below the container its icons drew, which is the whole point of it:
    // the space between the two is the dot's gap and the ground, and a person who wants a
    // tight dock is entitled to ask for it.
    for (const Expected &row : kTable)
        EXPECT_LT(row.minimumBackground, row.inheritedBackground) << "icons " << row.iconSize;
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
        // The floor is the icons, their dots against them and a pixel to spare on each side:
        // room for the row, never more than the row needs by itself.
        EXPECT_EQ(minimum, iconSize + scaled(4, iconSize) + 2 * kMinimumBackgroundPadding)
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
    EXPECT_EQ(1 + 1 + 2, minimumBackgroundSize(0));
    EXPECT_GT(inheritedBackgroundSize(kLargestBackgroundSize), inheritedBackgroundSize(kLargestIconSize));
    // A negative or absent value is treated as the smallest the shell will draw with.
    EXPECT_EQ(inheritedBackgroundSize(0), inheritedBackgroundSize(-40));
    EXPECT_EQ(minimumBackgroundSize(0), minimumBackgroundSize(-40));
}
