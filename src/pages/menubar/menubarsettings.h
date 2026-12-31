// SPDX-FileCopyrightText: 2026 Reion Wong <reionwong@gmail.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include <array>
#include <cstddef>
#include <string>

#include "base/dbus.h"
#include "pages/menubar/menubarmetrics.h"

namespace settings {

// shell.conf, the file the menu bar owns and writes. Nothing here uses the toolkit's ui, so
// the page's state is testable without a window, as the other pages' models are.
namespace shellconfig {

// ~/.config/cutefish/shell.conf, or what a test pointed it at.
std::string path();
// Points path() at another file; tests keep the session's own untouched.
void setPath(std::string path);

} // namespace shellconfig

// Which controls the menu bar shows, whether it shows its band, and the three numbers that
// say what the bar looks like: the corners of it and of everything hanging off it, the height
// of its band, and the space its marks keep between themselves. Read from the shell's own
// file, changed through the menu bar - which owns that file, so a write goes to the bar rather
// than to the file, and the bar's answer is what is remembered.
class MenuBarSettings
{
public:
    MenuBarSettings();

    // The index into menubar::kControls.
    bool isControlShown(std::size_t index) const;
    void setControlShown(std::size_t index, bool shown);

    bool isBackgroundShown() const;
    void setBackgroundShown(bool shown);

    // The corner radius the bar was told to use, clamped to what it can draw, or
    // kUnsetCornerRadius when nobody chose one. Unset is not zero: it is the bar falling back
    // to the theme's own corners, and only the page - which has a theme - can say what that is.
    static constexpr int kUnsetCornerRadius = -1;
    int cornerRadius() const;
    void setCornerRadius(int radius);

    // The band's height and the gap between its marks. Both are whole logical pixels the bar
    // clamps to its own range, and neither has an unset: what the bar falls back to is a
    // number of its own, so that is what the model reports and what the sliders start at.
    int height() const;
    void setHeight(int height);
    int iconGap() const;
    void setIconGap(int gap);

private:
    cutefish::base::dbus::Proxy m_menuBar;
    std::array<bool, menubar::kControls.size()> m_shown {};
    bool m_background = menubar::kDefaultBackgroundShown;
    int m_cornerRadius = kUnsetCornerRadius;
    int m_height = menubar::kDefaultHeight;
    int m_iconGap = menubar::kDefaultIconGap;
};

} // namespace settings
