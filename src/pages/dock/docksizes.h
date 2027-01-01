// SPDX-FileCopyrightText: 2026 Reion Wong <reionwong@gmail.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include <algorithm>
#include <cmath>

namespace settings::docksizes {

// What the shell's dock measures, mirrored here so this page can show and offer the
// numbers the dock actually draws. These are the constants and the derivation of
// DockMetrics in mori-compositor's src/shell/dock/dock_metrics.h; the shell owns them and
// applies them, and nothing here sends a size the shell would not accept. A change to the
// shell's dock metrics has to be made here too, which the dock's tests compare number for
// number so the two cannot drift apart quietly.

// The icon sizes the dock's own control offers, and the design baseline they scale from.
inline constexpr int kBaseIconSize = 54;
inline constexpr int kSmallestIconSize = 32;
inline constexpr int kLargestIconSize = 128;

// The container's range of its own. The shell clamps a stored value to it as well, so a
// hand-edited file cannot ask for a dock a screen cannot hold. The floor is below the
// thinnest container any icon row can ask for: a control whose smallest number was thicker
// than the row it holds could never be closed up to its icons, and the small sizes are
// exactly where a person asks it to.
inline constexpr int kSmallestBackgroundSize = 32;
inline constexpr int kLargestBackgroundSize = 240;
// The container the baseline icons drew before the background had a setting of its own.
inline constexpr int kBaseBackgroundSize = 86;

// The room the shell keeps between the icon row and each edge of the container. Below the
// size an icon row needs, the shell draws itself at that floor rather than clipping an icon
// or its running dot; the stored number stays what the control was set to.
inline constexpr int kMinimumBackgroundPadding = 1;

// The room between two icons, once its own control. Pixels rather than a share of the icon
// size, so that moving one slider does not move the other; 0 is a dock with its icons
// touching. The shell clamps to this range as well.
inline constexpr int kBaseIconSpacing = 16;
inline constexpr int kSmallestIconSpacing = 0;
inline constexpr int kLargestIconSpacing = 48;
// What the shell stores when the icons still space themselves: no number of its own, so the
// gap keeps following the icon size the way it did before the control existed.
inline constexpr int kInheritedIconSpacing = -1;

// How far a floating dock sits from the edge of the screen. The default is the gap the
// shell's old unread Dock/EdgeMargins of 10 drew, which was half of it.
inline constexpr int kBaseEdgeSpacing = 5;
inline constexpr int kSmallestEdgeSpacing = 0;
inline constexpr int kLargestEdgeSpacing = 64;

// The shell scales a part of the dock by this, rounding halves away from zero, and keeps at
// least a pixel of it.
inline int scaled(int value, int iconSize)
{
    const double scale = std::max(1, iconSize) / double(kBaseIconSize);
    return std::max(1, int(std::floor(value * scale + 0.5)));
}

// The gap the icon size drew before spacing had a setting of its own, which is what a
// config written before this control existed has to keep showing.
inline int inheritedIconSpacing(int iconSize)
{
    return scaled(kBaseIconSpacing, iconSize);
}

// The number the row shows for a stored Dock/IconSpacing. Absent or negative means the shell
// has not been given a spacing of its own, so the row shows the gap the icons are drawn with
// rather than a number that would move the dock the moment the control is released.
inline int displayedIconSpacing(int iconSize, int64_t stored)
{
    if (stored < 0)
        return inheritedIconSpacing(iconSize);
    return int(std::clamp<int64_t>(stored, int64_t(kSmallestIconSpacing), int64_t(kLargestIconSpacing)));
}

// What the container measured for these icons when it had no setting of its own, which is
// what a config written before this control existed drew. Showing this for a missing key
// means the page describes the dock the user is looking at rather than a number of its own.
inline int inheritedBackgroundSize(int iconSize)
{
    const int icons = std::max(1, iconSize);
    // edgePadding + dotSize + dotGap + the icons + outerPadding.
    return scaled(4, icons) + scaled(4, icons) + scaled(8, icons) + icons + scaled(16, icons);
}

// The thinnest container the shell will draw around these icons; anything smaller it raises
// to this. The row's own floor is below the container the icons drew for themselves, because
// a person who drags the control down to it is asking for a dock that touches its icons: the
// dot's gap goes first and the ground closes on the row, leaving a pixel at either side.
inline int minimumBackgroundSize(int iconSize)
{
    const int icons = std::max(1, iconSize);
    return icons + scaled(4, icons) + 2 * kMinimumBackgroundPadding;
}

} // namespace settings::docksizes
