// SPDX-FileCopyrightText: 2026 Reion Wong <reionwong@gmail.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include <array>
#include <cstddef>

namespace settings::controlcenter {

// One row per card mori-compositor's Control Center can hold, in the order the panel
// lays them out. `name` is what org.cutefish.ControlCenter's setCardShown takes and
// `key` the entry shell.conf remembers it under; both belong to the shell, and the
// logic test compares this table against its own so the page cannot offer a card the
// panel does not have or write a key nobody reads.
struct Card
{
    const char* name;
    const char* key;
};

inline constexpr std::array<Card, 17> kCards = {{
        {"wifi", "ControlCenter/ShowWiFi"},
        {"ethernet", "ControlCenter/ShowEthernet"},
        {"bluetooth", "ControlCenter/ShowBluetooth"},
        {"media", "ControlCenter/ShowMedia"},
        {"dark-mode", "ControlCenter/ShowDarkMode"},
        {"do-not-disturb", "ControlCenter/ShowDoNotDisturb"},
        {"camera", "ControlCenter/ShowCamera"},
        {"microphone", "ControlCenter/ShowMicrophone"},
        {"battery", "ControlCenter/ShowBattery"},
        {"night-shift", "ControlCenter/ShowNightShift"},
        {"screenshot", "ControlCenter/ShowScreenshot"},
        {"record", "ControlCenter/ShowRecord"},
        {"caffeine", "ControlCenter/ShowCaffeine"},
        {"brightness", "ControlCenter/ShowBrightness"},
        {"sound", "ControlCenter/ShowSound"},
        {"power", "ControlCenter/ShowPower"},
        {"device-users", "ControlCenter/ShowDeviceUsers"},
}};

inline constexpr std::size_t kCount = kCards.size();

} // namespace settings::controlcenter
