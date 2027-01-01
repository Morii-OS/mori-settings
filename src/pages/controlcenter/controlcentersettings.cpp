// SPDX-FileCopyrightText: 2026 Reion Wong <reionwong@gmail.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "pages/controlcenter/controlcentersettings.h"

#include <string>
#include <utility>

#include "base/settings.h"
#include "pages/menubar/menubarsettings.h"

using namespace cutefish::base;

namespace settings {

ControlCenterSettings::ControlCenterSettings()
    : m_center(dbus::Connection::session(), "org.cutefish.ControlCenter", "/ControlCenter",
               "org.cutefish.ControlCenter")
{
    // The same file the menu bar's page reads: shell.conf is one file that several
    // of the shell's components own pieces of, and shellconfig::path() is the one
    // place its location is decided - a test that moves it moves both pages.
    const Settings shell(shellconfig::path());
    for (std::size_t i = 0; i < controlcenter::kCount; ++i)
        m_shown[i] = shell.boolValue(controlcenter::kCards[i].key, true);
}

bool ControlCenterSettings::isCardShown(std::size_t index) const
{
    return m_shown[index];
}

void ControlCenterSettings::setCardShown(std::size_t index, bool shown)
{
    if (m_shown[index] == shown)
        return;
    // The panel writes shell.conf and decides whether the module is drawn: a page
    // that wrote the file behind its back would leave the desktop disagreeing with
    // the panel that is on the screen.
    m_center.send("setCardShown", std::string(controlcenter::kCards[index].name), shown);
    m_shown[index] = shown;
}

} // namespace settings
