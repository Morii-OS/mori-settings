// SPDX-FileCopyrightText: 2026 Reion Wong <reionwong@gmail.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "pages/menubar/menubarsettings.h"

#include <utility>

#include "base/paths.h"
#include "base/settings.h"

using namespace cutefish::base;

namespace settings {

namespace shellconfig {

namespace {

// Empty until someone asks, which is when the session's own path is taken; a test that sets it
// first keeps the session's file out of it.
std::string s_path;

} // namespace

std::string path()
{
    if (s_path.empty())
        s_path = paths::cutefishConfig("shell");
    return s_path;
}

void setPath(std::string path) { s_path = std::move(path); }

} // namespace shellconfig

MenuBarSettings::MenuBarSettings()
    : m_menuBar(dbus::Connection::session(), "org.cutefish.MenuBar", "/MenuBar", "org.cutefish.MenuBar")
{
    const Settings shell(shellconfig::path());
    for (std::size_t i = 0; i < menubar::kControls.size(); ++i)
        m_shown[i] = shell.boolValue(menubar::kControls[i].key, menubar::kControls[i].fallback);
    m_background = shell.boolValue(menubar::kBackgroundKey, menubar::kDefaultBackgroundShown);
    m_cornerRadius = shell.contains(menubar::kRadiusKey)
            ? menubar::clampCornerRadius(int(shell.intValue(menubar::kRadiusKey, menubar::kMinCornerRadius)))
            : kUnsetCornerRadius;
    // Both are read whether or not the file says anything: the bar's fallback is a number of
    // its own, so the page has one answer either way and it is the number the bar draws.
    m_height = menubar::clampHeight(int(shell.intValue(menubar::kHeightKey, menubar::kDefaultHeight)));
    m_iconGap = menubar::clampIconGap(int(shell.intValue(menubar::kIconGapKey, menubar::kDefaultIconGap)));
}

bool MenuBarSettings::isControlShown(std::size_t index) const
{
    return m_shown[index];
}

void MenuBarSettings::setControlShown(std::size_t index, bool shown)
{
    if (m_shown[index] == shown)
        return;
    // The bar is what writes shell.conf, and what decides whether the cell is there: a page
    // that wrote the file behind its back would leave the desktop disagreeing with it.
    m_menuBar.send("setControlShown", std::string(menubar::kControls[index].name), shown);
    m_shown[index] = shown;
}

bool MenuBarSettings::isBackgroundShown() const
{
    return m_background;
}

void MenuBarSettings::setBackgroundShown(bool shown)
{
    if (m_background == shown)
        return;
    m_menuBar.send("setBackgroundShown", shown);
    m_background = shown;
}

int MenuBarSettings::cornerRadius() const
{
    return m_cornerRadius;
}

void MenuBarSettings::setCornerRadius(int radius)
{
    const int fitted = menubar::clampCornerRadius(radius);
    if (m_cornerRadius == fitted)
        return;
    m_menuBar.send("setCornerRadius", int32_t(fitted));
    m_cornerRadius = fitted;
}

int MenuBarSettings::height() const
{
    return m_height;
}

void MenuBarSettings::setHeight(int height)
{
    const int fitted = menubar::clampHeight(height);
    if (m_height == fitted)
        return;
    m_menuBar.send("setHeight", int32_t(fitted));
    m_height = fitted;
}

int MenuBarSettings::iconGap() const
{
    return m_iconGap;
}

void MenuBarSettings::setIconGap(int gap)
{
    const int fitted = menubar::clampIconGap(gap);
    if (m_iconGap == fitted)
        return;
    m_menuBar.send("setIconGap", int32_t(fitted));
    m_iconGap = fitted;
}

} // namespace settings
