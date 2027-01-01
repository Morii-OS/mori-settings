// SPDX-FileCopyrightText: 2026 Reion Wong <reionwong@gmail.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include <algorithm>
#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <type_traits>
#include <vector>

#include "base/dbus.h"

namespace settings::testing {

// org.cutefish.Services.Appearance as a stand-in, holding the fonts the Fonts
// page changes and recording every call it was asked to make. A control on that
// page is only real if it reaches here, which is what the tests measure.
struct FakeAppearance
{
    std::mutex mutex;
    std::string systemFont = "Inter";
    std::string systemFixedFont = "Noto Sans Mono";
    double systemFontPointSize = 9;
    // Semibold: what the appearance service starts a session on.
    int32_t systemFontWeight = 600;
    bool antialias = true;
    std::string hintStyle = "hintfull";
    std::string cursorTheme = "Mori";
    bool cursorFollowsTheme = true;
    int32_t cursorSize = 24;
    // On the service thread only.
    cutefish::base::dbus::Object* object = nullptr;

private:
    // method -> times it was called, kept in the order it arrived.
    std::vector<std::pair<std::string, int32_t>> m_calls;

public:
    void record(const std::string& method, int32_t value = 0)
    {
        std::lock_guard guard(mutex);
        m_calls.emplace_back(method, value);
    }

    int count(const std::string& method)
    {
        std::lock_guard guard(mutex);
        return int(std::count_if(m_calls.begin(), m_calls.end(),
                                 [&](const auto& call) { return call.first == method; }));
    }

    // The values the named method was sent, in order.
    std::vector<int32_t> values(const std::string& method)
    {
        std::lock_guard guard(mutex);
        std::vector<int32_t> out;
        for (const auto& [name, value] : m_calls)
            if (name == method)
                out.push_back(value);
        return out;
    }
};

template<typename T>
void addAppearanceSetting(cutefish::base::dbus::Object& object, FakeAppearance& fake, const std::string& name,
                          const std::string& setter, T FakeAppearance::*field)
{
    object.addProperty(name, [&fake, field] {
        std::lock_guard guard(fake.mutex);
        return fake.*field;
    });
    object.addSignal(name + "Changed", "");
    object.addMethod(setter, [&fake, &object, field, name, setter](T value) {
        {
            std::lock_guard guard(fake.mutex);
            fake.*field = value;
        }
        // A weight is a number the page cares about echoing back, so it is kept;
        // the text and point-size setters are only counted.
        if constexpr (std::is_same_v<T, int32_t>)
            fake.record(setter, int32_t(value));
        else
            fake.record(setter);
        object.emitSignal(name + "Changed");
    });
}

inline std::shared_ptr<void> serveAppearance(cutefish::base::dbus::Connection& bus, FakeAppearance& fake)
{
    auto object = std::make_shared<cutefish::base::dbus::Object>(&bus, "/org/cutefish/Services/Appearance",
                                                                "org.cutefish.Services.Appearance");
    object->addProperty("isDarkMode", [] { return false; });
    object->addSignal("isDarkModeChanged", "");
    object->addProperty("continuousCorners", [] { return true; });
    object->addProperty("coloredWindowControls", [] { return false; });
    addAppearanceSetting(*object, fake, "systemFont", "setSystemFont", &FakeAppearance::systemFont);
    addAppearanceSetting(*object, fake, "systemFixedFont", "setSystemFixedFont", &FakeAppearance::systemFixedFont);
    addAppearanceSetting(*object, fake, "systemFontPointSize", "setSystemFontPointSize",
                         &FakeAppearance::systemFontPointSize);
    addAppearanceSetting(*object, fake, "systemFontWeight", "setSystemFontWeight", &FakeAppearance::systemFontWeight);
    addAppearanceSetting(*object, fake, "cursorTheme", "setCursorTheme", &FakeAppearance::cursorTheme);
    addAppearanceSetting(*object, fake, "cursorFollowsTheme", "setCursorFollowsTheme",
                         &FakeAppearance::cursorFollowsTheme);
    addAppearanceSetting(*object, fake, "cursorSize", "setCursorSize", &FakeAppearance::cursorSize);
    object->addMethod("setFontRendering", [&fake, &object](bool value, const std::string& hint) {
        {
            std::lock_guard guard(fake.mutex);
            fake.antialias = value;
            fake.hintStyle = hint;
        }
        fake.record("setFontRendering");
    });
    object->publish();
    fake.object = object.get();
    return object;
}

} // namespace settings::testing
