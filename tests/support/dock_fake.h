// SPDX-FileCopyrightText: 2026 Reion Wong <reionwong@gmail.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include <algorithm>
#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <utility>
#include <vector>

#include "base/dbus.h"

namespace settings::testing {

// The compositor's org.cutefish.Dock as a stand-in, recording what it was asked for. The
// dock page sends every change through that service, so what lands here is what an action
// on the page actually asked the shell to do - which is how the two size controls are shown
// to touch nothing but their own setting.
struct FakeDock
{
    std::mutex mutex;
    std::vector<std::pair<std::string, int>> calls;

    void send(const std::string &method, int32_t value)
    {
        std::lock_guard guard(mutex);
        calls.emplace_back(method, int(value));
    }

    // Every value the named method was asked for, in the order it was asked.
    std::vector<int> values(const std::string &method)
    {
        std::lock_guard guard(mutex);
        std::vector<int> out;
        for (const auto &[name, value] : calls)
            if (name == method)
                out.push_back(value);
        return out;
    }

    int count(const std::string &method)
    {
        std::lock_guard guard(mutex);
        return int(std::count_if(calls.begin(), calls.end(),
                                 [&](const auto &call) { return call.first == method; }));
    }

    void forget()
    {
        std::lock_guard guard(mutex);
        calls.clear();
    }
};

inline std::shared_ptr<void> serveDock(cutefish::base::dbus::Connection &bus, FakeDock &fake)
{
    auto object = std::make_shared<cutefish::base::dbus::Object>(&bus, "/Dock", "org.cutefish.Dock");
    // The four geometry controls, and the rest of the service the page's other rows reach
    // for, so a
    // test's own action is the only thing that can put a call in the log.
    object->addMethod("setIconSize", [&fake](int32_t size) { fake.send("setIconSize", size); });
    object->addMethod("setBackgroundSize", [&fake](int32_t size) { fake.send("setBackgroundSize", size); });
    object->addMethod("setIconSpacing", [&fake](int32_t size) { fake.send("setIconSpacing", size); });
    object->addMethod("setEdgeSpacing", [&fake](int32_t size) { fake.send("setEdgeSpacing", size); });
    object->addMethod("setDirection", [&fake](int32_t value) { fake.send("setDirection", value); });
    object->addMethod("setVisibility", [&fake](int32_t value) { fake.send("setVisibility", value); });
    object->addMethod("setStyle", [&fake](int32_t value) { fake.send("setStyle", value); });
    object->addMethod("setGlassTint", [](double) {});
    object->addMethod("setMinimizedArea", [](bool) {});
    object->addMethod("setMinimizeEffect", [&fake](int32_t value) { fake.send("setMinimizeEffect", value); });
    object->addMethod("setMagnifiedIconSize", [&fake](int32_t value) { fake.send("setMagnifiedIconSize", value); });
    object->publish();
    return object;
}

} // namespace settings::testing
