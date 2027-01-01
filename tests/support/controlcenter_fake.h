// SPDX-FileCopyrightText: 2026 Mori OS
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include <algorithm>
#include <mutex>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "base/dbus.h"

namespace settings::testing {

// mori-compositor's org.cutefish.ControlCenter as a stand-in, recording which card each
// request named and what it asked for that card. The page sends every change through that
// service rather than writing shell.conf itself, so what lands here is what a click on a
// row actually asked the shell to do.
struct FakeControlCenter
{
    std::mutex mutex;
    std::vector<std::pair<std::string, bool>> calls;

    void send(const std::string &card, bool shown)
    {
        std::lock_guard guard(mutex);
        calls.emplace_back(card, shown);
    }

    int count(const std::string &card)
    {
        std::lock_guard guard(mutex);
        return int(std::count_if(calls.begin(), calls.end(),
                                 [&](const auto &call) { return call.first == card; }));
    }

    // What the named card was last asked for, if it was asked for at all.
    std::optional<bool> lastFor(const std::string &card)
    {
        std::lock_guard guard(mutex);
        for (auto it = calls.rbegin(); it != calls.rend(); ++it)
            if (it->first == card)
                return it->second;
        return std::nullopt;
    }

    void forget()
    {
        std::lock_guard guard(mutex);
        calls.clear();
    }
};

inline std::shared_ptr<void> serveControlCenter(cutefish::base::dbus::Connection &bus, FakeControlCenter &fake)
{
    auto object = std::make_shared<cutefish::base::dbus::Object>(&bus, "/ControlCenter",
                                                                "org.cutefish.ControlCenter");
    object->addMethod("setCardShown",
                      [&fake](const std::string &card, bool shown) { fake.send(card, shown); });
    object->publish();
    return object;
}

} // namespace settings::testing
