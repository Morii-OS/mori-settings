// SPDX-FileCopyrightText: 2026 Reion Wong <reionwong@gmail.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include <array>
#include <cstddef>

#include "base/dbus.h"
#include "pages/controlcenter/controlcentermetrics.h"

namespace settings {

// Which cards the Control Center holds. Read from shell.conf, changed through the
// panel - which owns those keys, so a write goes to the panel rather than to the
// file, and the panel's answer is what is remembered. Nothing here uses the
// toolkit's ui, so the page's state is testable without a window.
class ControlCenterSettings
{
public:
    ControlCenterSettings();

    // The index into controlcenter::kCards.
    bool isCardShown(std::size_t index) const;
    void setCardShown(std::size_t index, bool shown);

private:
    cutefish::base::dbus::Proxy m_center;
    std::array<bool, controlcenter::kCount> m_shown {};
};

} // namespace settings
