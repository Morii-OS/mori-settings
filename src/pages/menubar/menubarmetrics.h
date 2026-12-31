// SPDX-FileCopyrightText: 2026 Reion Wong <reionwong@gmail.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include <algorithm>
#include <array>

namespace settings::menubar {

// What the shell's menu bar offers and remembers, mirrored here so this page can show and
// send the numbers the bar actually draws. These are the constants and the table at the top
// of mori-compositor's src/shell/menubar/menu_bar.cpp, and the corner radius and default
// ground in src/shell/menubar/menubar_metrics.h. The shell owns them and applies them, and
// nothing here sends a control or a value the shell would not accept. A change there has to
// be made here too, which this page's tests compare entry for entry so the two lists cannot
// drift apart quietly.

// One row per control the bar can hold.
struct Control
{
    // What org.cutefish.MenuBar's setControlShown takes.
    const char* name;
    // The key shell.conf remembers it under. These are the 1.2 spellings, kept on purpose:
    // someone who turned the battery off three releases ago is not asked again.
    const char* key;
    // What the bar shows before anyone says otherwise.
    bool fallback;
};

// The bar's own order, left to right, as menu_bar_window.cpp lays the cells out. The Mori
// Bloom and the running application's menus come before all of these and are not controls:
// the Bloom is the identity, and the menus belong to whichever application has focus. The
// Control Center's own mark is always on the bar too, for the same reason.
inline constexpr std::array<Control, 10> kControls {{
        {"status", "MenuBar/ShowStatus", true},
        {"sound", "MenuBar/ShowSound", true},
        {"brightness", "MenuBar/ShowBrightness", false},
        {"bluetooth", "MenuBar/ShowBluetooth", false},
        {"network", "MenuBar/ShowWiFi", true},
        {"network-speed", "MenuBar/ShowNetworkSpeed", false},
        {"battery", "MenuBar/ShowBattery", true},
        {"notifications", "MenuBar/ShowNotifications", true},
        {"theme", "MenuBar/ShowTheme", false},
        {"clock", "MenuBar/ShowClock", true},
}};

// The band behind the cells. Unset is on: 1.4's bar is a strip of glass across the top of
// the screen rather than a row of marks over the bare wallpaper, so a config nobody wrote
// shows it. A shell.conf that says off keeps the plates it always had.
inline constexpr const char* kBackgroundKey = "MenuBar/ShowBackground";
inline constexpr bool kDefaultBackgroundShown = true;

// The corners of the bar's plates and of everything that hangs from it - its menus, its
// panels, the Control Center. Unset is the theme's own corner radius, which is what the bar
// falls back to, so the page shows that number rather than zero until the slider is moved.
// The shell clamps what it is given to this range, so the slider cannot ask for a corner a
// 32 px band cannot hold.
inline constexpr const char* kRadiusKey = "MenuBar/CornerRadius";
inline constexpr int kMinCornerRadius = 0;
inline constexpr int kMaxCornerRadius = 20;

inline int clampCornerRadius(int radius)
{
    return std::clamp(radius, kMinCornerRadius, kMaxCornerRadius);
}

// The band's height, in logical pixels, and the clear space one cell keeps beside its ink -
// so two marks end up twice it apart. Both are geometry alone: neither changes the size of
// the marks, the text or the plates, only the ground they sit on.
//
// Unlike the corner radius these have no unset. The bar's fallback is a number of its own
// rather than the theme's, so a config nobody wrote is the shipped band and the shipped gap,
// which is what the page shows and what the slider starts at.
//
// The height's floor is the narrowest band whose plate can still hold the 16 px mark, and
// its ceiling is where the bar takes ground off the desktop for nothing. The gap's floor is
// the plate's own overhang past its ink, below which a plate would be narrower than the mark
// it lights; its ceiling is where two marks are further apart than the bar is tall.
inline constexpr const char* kHeightKey = "MenuBar/Height";
inline constexpr int kMinHeight = 24;
inline constexpr int kMaxHeight = 48;
inline constexpr int kDefaultHeight = 32;

inline constexpr const char* kIconGapKey = "MenuBar/IconGap";
inline constexpr int kMinIconGap = 6;
inline constexpr int kMaxIconGap = 24;
inline constexpr int kDefaultIconGap = 12;

inline int clampHeight(int height)
{
    return std::clamp(height, kMinHeight, kMaxHeight);
}

inline int clampIconGap(int gap)
{
    return std::clamp(gap, kMinIconGap, kMaxIconGap);
}

} // namespace settings::menubar
