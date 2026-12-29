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

} // namespace settings::menubar
